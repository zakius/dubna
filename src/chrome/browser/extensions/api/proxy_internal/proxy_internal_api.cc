// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#include "chrome/browser/extensions/api/proxy_internal/proxy_internal_api.h"

#include <algorithm>
#include <cmath>
#include <optional>
#include <utility>

#include "base/functional/bind.h"
#include "base/no_destructor.h"
#include "base/numerics/safe_conversions.h"
#include "base/one_shot_event.h"
#include "base/strings/strcat.h"
#include "base/strings/string_number_conversions.h"
#include "base/strings/string_util.h"
#include "base/time/time.h"
#include "base/timer/timer.h"
#include "content/public/browser/browser_context.h"
#include "extensions/browser/api/web_request/firefox_proxy_request.h"
#include "extensions/browser/event_router_factory.h"
#include "extensions/browser/extension_event_histogram_value.h"
#include "extensions/browser/extension_host.h"
#include "extensions/browser/extension_prefs.h"
#include "extensions/browser/extension_prefs_factory.h"
#include "extensions/browser/extension_registry_factory.h"
#include "extensions/browser/extension_system.h"
#include "extensions/browser/extension_util.h"
#include "extensions/browser/extensions_browser_client.h"
#include "extensions/common/event_args.h"
#include "extensions/common/extension.h"
#include "extensions/common/manifest_handlers/background_info.h"
#include "extensions/common/mojom/event_dispatcher.mojom.h"
#include "extensions/common/mojom/view_type.mojom.h"
#include "extensions/common/permissions/permission_set.h"
#include "extensions/common/permissions/permissions_data.h"
#include "extensions/common/url_pattern.h"
#include "net/base/firefox_proxy_options.h"
#include "net/base/host_port_pair.h"
#include "net/base/proxy_chain.h"
#include "net/base/proxy_server.h"
#include "net/base/proxy_string_util.h"
#include "net/http/http_util.h"

namespace extensions {

namespace {

constexpr char kOnRequest[] = "proxy.onRequest";
constexpr char kOnError[] = "proxy.onError";

// In an add-on's preferences: it listened to proxy.onRequest.
constexpr char kListenedPref[] = "firefox_proxy_on_request";

// How long an add-on may take to answer before the next one is asked. Firefox
// waits for ever; here a request whose event never reaches the add-on would
// hang.
constexpr base::TimeDelta kAnswerTimeout = base::Seconds(20);

// How long requests may wait for the background pages of the add-ons to load
// after the browser starts. A page whose own request holds its load up would
// wait for itself.
constexpr base::TimeDelta kStartTimeout = base::Seconds(20);

// Firefox asks the add-ons once for each request, where the browser may
// resolve a request's proxy twice: the first request after an add-on started
// listening was asked twice, 1 ms apart, with one resolution in the NetLog,
// a preconnect looks its proxy up before its connection resolves it, and a
// CORS preflight has its request's key. So an ask for a request whose ask is
// still waiting for the add-ons takes its answer (FirefoxProxyRequests::Ask()),
// and so does one that comes this soon after the ask for it started. Requests
// without a key are the same when their URLs are.
constexpr base::TimeDelta kSameRequest = base::Milliseconds(50);

// Firefox's failoverTimeout for a proxy without one (PROXY_TIMEOUT_SEC in
// ProxyChannelFilter.sys.mjs).
constexpr uint32_t kFailoverSeconds = 10;

// Firefox's port as parseInt() reads it: a number, or a string's leading
// digits.
std::optional<int> ReadPort(const base::Value* value) {
  if (!value) {
    return std::nullopt;
  }
  if (value->is_int()) {
    return value->GetInt();
  }
  if (value->is_double()) {
    double port = value->GetDouble();
    if (port > -1e6 && port < 1e6) {
      return static_cast<int>(port);
    }
    return std::nullopt;
  }
  if (!value->is_string()) {
    return std::nullopt;
  }
  std::string_view text =
      base::TrimWhitespaceASCII(value->GetString(), base::TRIM_LEADING);
  size_t end = (!text.empty() && (text[0] == '-' || text[0] == '+')) ? 1 : 0;
  while (end < text.size() && end < 8 && base::IsAsciiDigit(text[end])) {
    ++end;
  }
  int port;
  if (!base::StringToInt(text.substr(0, end), &port)) {
    return std::nullopt;
  }
  return port;
}

// `value` as JavaScript writes it into Firefox's messages; null is undefined.
std::string AsText(const base::Value* value) {
  if (!value) {
    return "undefined";
  }
  switch (value->type()) {
    case base::Value::Type::NONE:
      return "null";
    case base::Value::Type::BOOLEAN:
      return value->GetBool() ? "true" : "false";
    case base::Value::Type::INTEGER:
      return base::NumberToString(value->GetInt());
    case base::Value::Type::DOUBLE:
      return base::NumberToString(value->GetDouble());
    case base::Value::Type::STRING:
      return value->GetString();
    default:
      return "[object Object]";
  }
}

// Firefox's message for an invalid `what`.
std::string Invalid(std::string_view what, const base::Value* value) {
  return base::StrCat(
      {"ProxyInfoData: Invalid ", what, ": \"", AsText(value), "\""});
}

// What Firefox's ProxyInfoData checks after a proxy's type, host and port, in
// its order: its message for the first member it refuses, or an empty string.
// `type` is the proxy's, in lower case. Text over our limits
// (firefox_proxy_options.h) gets the message too; with a login that long,
// Firefox's connection to the proxy fails.
std::string CheckOptions(const base::DictValue& dict, std::string_view type) {
  const bool masque = type == "masque";
  const bool socks = type == "socks" || type == "socks4";

  const base::Value* masque_template = dict.Find("masqueTemplate");
  if (!masque && masque_template) {
    return "ProxyInfoData: masqueTemplate can only be used for \"masque\" "
           "proxies";
  }
  if (masque && (!masque_template || !masque_template->is_string() ||
                 masque_template->GetString().empty())) {
    return Invalid("proxy masque template", masque_template);
  }

  const base::Value* username = dict.Find("username");
  if (username &&
      (!username->is_string() ||
       (socks && username->GetString().size() > net::kMaxFirefoxProxyLogin))) {
    return Invalid("proxy server username", username);
  }
  if (username && masque) {
    return "ProxyInfoData: Username not expected for \"masque\" proxy info";
  }

  const base::Value* password = dict.Find("password");
  if (password &&
      (!password->is_string() ||
       (socks && password->GetString().size() > net::kMaxFirefoxProxyLogin))) {
    return Invalid("proxy server password", password);
  }
  if (password && masque) {
    return "ProxyInfoData: Password not expected for \"masque\" proxy info";
  }

  const base::Value* proxy_dns = dict.Find("proxyDNS");
  if (proxy_dns && !proxy_dns->is_bool()) {
    return Invalid("proxyDNS value", proxy_dns);
  }
  if (proxy_dns && proxy_dns->GetBool() && !socks) {
    return "ProxyInfoData: proxyDNS can only be true for SOCKS proxy servers";
  }

  if (const base::Value* timeout = dict.Find("failoverTimeout")) {
    const double seconds = timeout->GetIfDouble().value_or(0);
    if (seconds < 1 || seconds != std::floor(seconds)) {
      return Invalid("failover timeout", timeout);
    }
  }

  if (const base::Value* header = dict.Find("proxyAuthorizationHeader")) {
    // A line break would add headers of the add-on's to the request.
    if (!header->is_string() ||
        header->GetString().size() > net::kMaxFirefoxProxyText ||
        !net::HttpUtil::IsValidHeaderValue(header->GetString())) {
      return Invalid("proxy server authorization header", header);
    }
    if (socks) {
      return "ProxyInfoData: ProxyAuthorizationHeader requires type \"https\" "
             "or \"http\" or \"masque\"";
    }
  }

  const base::Value* isolation_key = dict.Find("connectionIsolationKey");
  if (isolation_key &&
      (!isolation_key->is_string() ||
       isolation_key->GetString().size() > net::kMaxFirefoxProxyText)) {
    return Invalid("proxy connection isolation key", isolation_key);
  }
  return std::string();
}

// The options in `dict`, which CheckOptions() took, for a proxy of `scheme`
// that the add-on `add_on` chose.
// As in Firefox, an HTTP or HTTPS proxy gets no username or password. A SOCKS 5
// proxy looks up the host whatever proxyDNS says, where Firefox's own DNS does
// it unless proxyDNS is true. That is on purpose: the local network then sees
// no DNS query for what goes through the proxy.
net::FirefoxProxyOptions ReadOptions(const base::DictValue& dict,
                                     net::ProxyServer::Scheme scheme,
                                     const ExtensionId& add_on) {
  auto text = [&dict](std::string_view name) {
    const std::string* value = dict.FindString(name);
    return value ? *value : std::string();
  };
  net::FirefoxProxyOptions options;
  options.add_on = add_on;
  options.authorization = text("proxyAuthorizationHeader");
  options.isolation_key = text("connectionIsolationKey");
  if (scheme == net::ProxyServer::SCHEME_SOCKS4 ||
      scheme == net::ProxyServer::SCHEME_SOCKS5) {
    options.username = text("username");
    options.password = text("password");
  }
  options.socks4_remote_dns = scheme == net::ProxyServer::SCHEME_SOCKS4 &&
                              dict.FindBool("proxyDNS").value_or(false);
  options.failover_seconds = base::saturated_cast<uint32_t>(
      dict.FindDouble("failoverTimeout").value_or(kFailoverSeconds));
  return options;
}

// One of Firefox's ProxyInfo in an answer of `add_on`, as its ProxyInfoData
// checks it, with its messages.
std::optional<net::ProxyChain> ReadProxy(const base::Value& value,
                                         const ExtensionId& add_on,
                                         std::string* error) {
  const base::DictValue* dict = value.GetIfDict();
  if (!dict) {
    *error = "ProxyInfoData: proxyData must be an object or array of objects";
    return std::nullopt;
  }
  const base::Value* type = dict->Find("type");
  const std::string lower =
      type && type->is_string() ? base::ToLowerASCII(type->GetString()) : "";
  if (lower == "direct") {
    return net::ProxyChain::Direct();
  }
  net::ProxyServer::Scheme scheme = net::ProxyServer::SCHEME_INVALID;
  if (lower == "http" || lower == "proxy") {
    scheme = net::ProxyServer::SCHEME_HTTP;
  } else if (lower == "https") {
    scheme = net::ProxyServer::SCHEME_HTTPS;
  } else if (lower == "socks") {
    scheme = net::ProxyServer::SCHEME_SOCKS5;
  } else if (lower == "socks4") {
    scheme = net::ProxyServer::SCHEME_SOCKS4;
  } else if (lower != "masque") {
    *error = Invalid("proxy server type", type);
    return std::nullopt;
  }
  const base::Value* host_value = dict->Find("host");
  const std::string* host = host_value ? host_value->GetIfString() : nullptr;
  if (!host || host->find(' ') != std::string::npos) {
    *error = Invalid("proxy server host", host_value);
    return std::nullopt;
  }
  if (host->empty()) {
    *error = "ProxyInfoData: Proxy server host cannot be empty";
    return std::nullopt;
  }
  std::optional<int> port = ReadPort(dict->Find("port"));
  if (!port) {
    *error = "ProxyInfoData: Invalid proxy server port: \"NaN\"";
    return std::nullopt;
  }
  if (*port < 1 || *port > 0xffff) {
    *error = base::StrCat({"ProxyInfoData: Proxy server port ",
                           base::NumberToString(*port),
                           " outside range 1 to 65535"});
    return std::nullopt;
  }
  std::string refused = CheckOptions(*dict, lower);
  if (!refused.empty()) {
    *error = std::move(refused);
    return std::nullopt;
  }
  // Firefox has MASQUE proxies, Chromium none.
  if (scheme == net::ProxyServer::SCHEME_INVALID) {
    *error = Invalid("proxy server type", type);
    return std::nullopt;
  }
  net::ProxyServer server = net::ProxySchemeHostAndPortToProxyServer(
      scheme, net::HostPortPair(*host, *port).ToString());
  if (!server.is_valid()) {
    *error = Invalid("proxy server host", host_value);
    return std::nullopt;
  }
  return net::ProxyChainWithFirefoxOptions(server,
                                           ReadOptions(*dict, scheme, add_on));
}

// Applies the answer of `add_on` to `current`, the proxies decided so far, as
// Firefox's createProxyInfoFromData() does: null is a direct connection; else
// the answer's proxies in turn, one ProxyInfo or a list of them, up to a
// null, which ends them. A direct one hands over to what was decided before,
// as the end of the list does; when that is a direct connection (Firefox's
// null defaultProxyInfo), the end of the list hands over to nothing, and a
// direct one is a direct connection, after which the list goes on. False,
// with Firefox's message in `error`, for an answer it refuses, which changes
// nothing.
bool ApplyAnswer(const base::Value& answer,
                 const ExtensionId& add_on,
                 net::ProxyList& current,
                 std::string* error) {
  net::ProxyList proxies;
  if (answer.is_none()) {
    proxies.AddProxyChain(net::ProxyChain::Direct());
    current = std::move(proxies);
    return true;
  }
  base::ListValue single;
  const base::ListValue* items;
  if (answer.is_list()) {
    items = &answer.GetList();
  } else {
    single.Append(answer.Clone());
    items = &single;
  }
  const bool decided = !current.IsEmpty() &&
                       !(current.size() == 1 && current.First().is_direct());
  bool hand_over = true;
  for (const base::Value& item : *items) {
    if (item.is_none()) {
      hand_over = false;
      break;
    }
    std::optional<net::ProxyChain> chain = ReadProxy(item, add_on, error);
    if (!chain) {
      return false;
    }
    if (chain->is_direct() && decided) {
      break;
    }
    proxies.AddProxyChain(std::move(*chain));
  }
  if (hand_over && decided) {
    for (const net::ProxyChain& chain : current.AllChains()) {
      proxies.AddProxyChain(chain);
    }
  }
  if (proxies.IsEmpty()) {
    proxies.AddProxyChain(net::ProxyChain::Direct());
  }
  current = std::move(proxies);
  return true;
}

// The http: or https: URL of a ws: or wss: one.
GURL AsHttp(const GURL& url) {
  GURL::Replacements replacements;
  replacements.SetSchemeStr(url.SchemeIs("wss") ? "https" : "http");
  return url.ReplaceComponents(replacements);
}

// Whether the add-on has host permission for `url`. In Firefox a pattern's
// scheme * also covers ws: and wss:, which in Chromium it doesn't.
bool MaySee(const Extension& extension, const GURL& url) {
  const PermissionsData* permissions = extension.permissions_data();
  if (permissions->HasHostPermission(url)) {
    return true;
  }
  if (!url.SchemeIsWSOrWSS()) {
    return false;
  }
  GURL http = AsHttp(url);
  for (const URLPattern& pattern :
       permissions->active_permissions().explicit_hosts()) {
    if ((pattern.scheme() == "*" || pattern.match_all_urls()) &&
        pattern.MatchesURL(http)) {
      // Unless policy or the user blocks the host.
      return permissions->HasHostPermission(http);
    }
  }
  return false;
}

}  // namespace

FirefoxProxyRequests::Resolution::Resolution() = default;
FirefoxProxyRequests::Resolution::Resolution(Resolution&&) = default;
FirefoxProxyRequests::Resolution& FirefoxProxyRequests::Resolution::operator=(
    Resolution&&) = default;
FirefoxProxyRequests::Resolution::~Resolution() = default;

struct FirefoxProxyRequests::Request {
  Resolution resolution;
  bool incognito = false;
  base::TimeTicks started;
  // What proxy.onRequest tells of it, read once: the request may be gone when
  // a later add-on is asked.
  FirefoxProxyRequest told;
  // The add-ons still to ask, the one asked now, and the proxies decided so
  // far, at first the browser's own.
  std::vector<ExtensionId> left;
  ExtensionId asked;
  // For an add-on that is starting: none was asked yet.
  bool waiting = false;
  net::ProxyList proxies;
  // Each waits for the proxies decided, kSameRequest's too.
  std::vector<Answer> answers;
  base::OneShotTimer timeout;

  bool Same(const Resolution& other, bool other_incognito) const {
    return resolution.url == other.url && resolution.key == other.key &&
           resolution.cookie_store_id == other.cookie_store_id &&
           resolution.own.Equals(other.own) && incognito == other_incognito;
  }
};

FirefoxProxyRequests::FirefoxProxyRequests(content::BrowserContext* context)
    : context_(context) {
  EventRouter::Get(context)->RegisterObserver(this, kOnRequest);
  ExtensionPrefs* prefs = ExtensionPrefs::Get(context);
  for (const ExtensionId& id : prefs->GetExtensions()) {
    bool listened = false;
    if (prefs->ReadPrefAsBoolean(id, kListenedPref, &listened) && listened &&
        !prefs->IsExtensionDisabled(id)) {
      starting_.insert(id);
    }
  }
  if (starting_.empty()) {
    return;
  }
  registry_observation_.Observe(ExtensionRegistry::Get(context));
  host_observation_.Observe(ExtensionHostRegistry::Get(context));
  ExtensionSystem::Get(context)->ready().Post(
      FROM_HERE, base::BindOnce(&FirefoxProxyRequests::OnExtensionsReady,
                                weak_factory_.GetWeakPtr()));
}

FirefoxProxyRequests::~FirefoxProxyRequests() = default;

// static
BrowserContextKeyedAPIFactory<FirefoxProxyRequests>*
FirefoxProxyRequests::GetFactoryInstance() {
  static base::NoDestructor<BrowserContextKeyedAPIFactory<FirefoxProxyRequests>>
      factory;
  return factory.get();
}

// static
FirefoxProxyRequests* FirefoxProxyRequests::Get(
    content::BrowserContext* context) {
  return GetFactoryInstance()->Get(context);
}

void FirefoxProxyRequests::Shutdown() {
  EventRouter::Get(context_)->UnregisterObserver(this);
  registry_observation_.Reset();
  host_observation_.Reset();
  weak_factory_.InvalidateWeakPtrs();
  starting_timeout_.Stop();
  while (!requests_.empty()) {
    Finish(requests_.begin()->first);
  }
}

void FirefoxProxyRequests::OnListenerAdded(const EventListenerInfo& details) {
  ExtensionPrefs* prefs = ExtensionPrefs::Get(context_);
  bool listened = false;
  if (!prefs->ReadPrefAsBoolean(details.extension_id, kListenedPref,
                                &listened) ||
      !listened) {
    prefs->UpdateExtensionPref(details.extension_id, kListenedPref,
                               base::Value(true));
  }
  listening_changed_.Notify();
}

void FirefoxProxyRequests::OnListenerRemoved(const EventListenerInfo& details) {
  listening_changed_.Notify();
}

void FirefoxProxyRequests::OnExtensionUnloaded(content::BrowserContext* context,
                                               const Extension* extension,
                                               UnloadedExtensionReason reason) {
  if (starting_.contains(extension->id())) {
    Started({extension->id()});
  }
}

void FirefoxProxyRequests::OnExtensionHostCompletedFirstLoad(
    content::BrowserContext* context,
    ExtensionHost* host) {
  const ExtensionId id = host->extension_id();
  if (host->extension_host_type() !=
          mojom::ViewType::kExtensionBackgroundPage ||
      !starting_.contains(id)) {
    return;
  }
  // As in Firefox, a listener that the page doesn't add while it loads is
  // forgotten. One that it adds later is remembered again.
  if (!EventRouter::Get(context_)->ExtensionHasEventListener(id, kOnRequest)) {
    ExtensionPrefs::Get(context_)->UpdateExtensionPref(id, kListenedPref,
                                                       std::nullopt);
  }
  Started({id});
}

void FirefoxProxyRequests::OnExtensionsReady() {
  // An event page's listeners are there already, and an event starts it.
  const ExtensionSet& enabled =
      ExtensionRegistry::Get(context_)->enabled_extensions();
  std::set<ExtensionId> started;
  for (const ExtensionId& id : starting_) {
    const Extension* extension = enabled.GetByID(id);
    if (!extension || !BackgroundInfo::HasPersistentBackgroundPage(extension)) {
      started.insert(id);
    }
  }
  Started(started);
}

void FirefoxProxyRequests::Started(const std::set<ExtensionId>& ids) {
  std::erase_if(starting_,
                [&ids](const ExtensionId& id) { return ids.contains(id); });
  if (starting_.empty()) {
    starting_timeout_.Stop();
  }
  listening_changed_.Notify();
  std::vector<int> waiting;
  for (const auto& [request_id, request] : requests_) {
    if (request->waiting && !MustWait(*request)) {
      waiting.push_back(request_id);
    }
  }
  // An answer may end other requests, or ask for more.
  for (int request_id : waiting) {
    if (requests_.contains(request_id)) {
      AskListeners(request_id);
    }
  }
}

bool FirefoxProxyRequests::MustWait(const Request& request) const {
  const bool ready = ExtensionSystem::Get(context_)->is_ready();
  const ExtensionSet& enabled =
      ExtensionRegistry::Get(context_)->enabled_extensions();
  return std::ranges::any_of(starting_, [&](const ExtensionId& id) {
    if (request.incognito && !util::IsIncognitoEnabled(id, context_)) {
      return false;
    }
    const Extension* extension = enabled.GetByID(id);
    // Until all are loaded, one that isn't there may still come.
    return extension ? MaySee(*extension, request.resolution.url) : !ready;
  });
}

bool FirefoxProxyRequests::Listening(content::BrowserContext* context) const {
  const bool incognito = context->IsOffTheRecord();
  return !Listeners(incognito, GURL()).empty() ||
         std::ranges::any_of(starting_, [&](const ExtensionId& id) {
           return !incognito || util::IsIncognitoEnabled(id, context_);
         });
}

base::CallbackListSubscription FirefoxProxyRequests::OnListeningChanged(
    base::RepeatingClosure callback) {
  return listening_changed_.Add(std::move(callback));
}

std::vector<ExtensionId> FirefoxProxyRequests::Listeners(
    bool incognito,
    const GURL& url) const {
  std::vector<ExtensionId> ids;
  const ExtensionSet& enabled =
      ExtensionRegistry::Get(context_)->enabled_extensions();
  for (const auto& listener :
       EventRouter::Get(context_)->listeners().GetEventListenersByName(
           kOnRequest)) {
    const ExtensionId& id = listener->extension_id();
    const Extension* extension = enabled.GetByID(id);
    if (!extension || std::ranges::find(ids, id) != ids.end()) {
      continue;
    }
    if (incognito && !util::IsIncognitoEnabled(id, context_)) {
      continue;
    }
    // As in Firefox, an add-on sees the requests to its host permissions.
    if (!url.is_empty() && !MaySee(*extension, url)) {
      continue;
    }
    ids.push_back(id);
  }
  return ids;
}

void FirefoxProxyRequests::Ask(content::BrowserContext* context,
                               Resolution resolution,
                               Answer answer) {
  const bool incognito = context->IsOffTheRecord();
  for (auto& [id, request] : requests_) {
    if (request->Same(resolution, incognito)) {
      request->answers.push_back(std::move(answer));
      return;
    }
  }
  const base::TimeTicks now = base::TimeTicks::Now();
  std::erase_if(answered_, [now](const std::unique_ptr<Request>& request) {
    return now - request->started >= kSameRequest;
  });
  for (const std::unique_ptr<Request>& request : answered_) {
    if (request->Same(resolution, incognito)) {
      std::move(answer).Run(request->proxies);
      return;
    }
  }
  int request_id = next_request_id_++;
  auto request = std::make_unique<Request>();
  request->incognito = incognito;
  request->told =
      GetFirefoxProxyRequest(context, resolution.key, resolution.url);
  request->told.details.Set("incognito", incognito);
  request->told.details.Set("cookieStoreId", resolution.cookie_store_id);
  // A known request has webRequest's ID, so that an add-on can tell which
  // events are of one request. Another's must not look like one of those.
  if (!request->told.details.contains("requestId")) {
    request->told.details.Set(
        "requestId",
        base::StrCat({"proxy-", base::NumberToString(request_id)}));
  }
  request->proxies = resolution.own;
  request->resolution = std::move(resolution);
  request->answers.push_back(std::move(answer));
  request->waiting = MustWait(*request);
  const bool waiting = request->waiting;
  requests_[request_id] = std::move(request);
  if (!waiting) {
    AskListeners(request_id);
  } else if (!starting_timeout_.IsRunning()) {
    starting_timeout_.Start(
        FROM_HERE, kStartTimeout,
        base::BindOnce(
            [](FirefoxProxyRequests* self) {
              self->Started(std::set<ExtensionId>(self->starting_));
            },
            base::Unretained(this)));
  }
}

void FirefoxProxyRequests::AskListeners(int request_id) {
  Request& request = *requests_[request_id];
  request.waiting = false;
  request.started = base::TimeTicks::Now();
  request.left = Listeners(request.incognito, request.resolution.url);
  AskNext(request_id);
}

void FirefoxProxyRequests::AskNext(int request_id) {
  Request& request = *requests_[request_id];
  if (request.left.empty()) {
    Finish(request_id);
    return;
  }
  request.asked = request.left.front();
  request.left.erase(request.left.begin());
  request.timeout.Start(FROM_HERE, kAnswerTimeout,
                        base::BindOnce(&FirefoxProxyRequests::AskNext,
                                       base::Unretained(this), request_id));
  base::ListValue args;
  args.Append(request_id);
  args.Append(request.told.details.Clone());
  // A stub histogram value, as theme.onUpdated's: one of our own could clash
  // with the upstreams' additions to that enum, and UNKNOWN fails a DCHECK.
  auto event =
      std::make_unique<Event>(events::FOR_TEST, kOnRequest,
                              base::MakeRefCounted<EventArgs>(std::move(args)));
  event->filter_info->firefox_request_window_id = request.told.window_id;
  EventRouter::Get(context_)->DispatchEventToExtension(request.asked,
                                                       std::move(event));
}

void FirefoxProxyRequests::OnAnswer(const ExtensionId& extension_id,
                                    int request_id,
                                    const base::ListValue& answers,
                                    const std::vector<std::string>& errors) {
  auto it = requests_.find(request_id);
  // Only the add-on asked may answer, once.
  if (it == requests_.end() || it->second->asked != extension_id) {
    return;
  }
  Request& request = *it->second;
  request.asked.clear();
  for (const std::string& error : errors) {
    DispatchError(extension_id, error);
  }
  for (const base::Value& answer : answers) {
    std::string message;
    if (!ApplyAnswer(answer, extension_id, request.proxies, &message)) {
      DispatchError(extension_id, message);
    }
  }
  AskNext(request_id);
}

void FirefoxProxyRequests::Finish(int request_id) {
  auto it = requests_.find(request_id);
  std::unique_ptr<Request> request = std::move(it->second);
  requests_.erase(it);
  std::vector<Answer> answers = std::move(request->answers);
  net::ProxyList proxies = request->proxies;
  request->timeout.Stop();
  answered_.push_back(std::move(request));
  for (Answer& answer : answers) {
    std::move(answer).Run(proxies);
  }
}

void FirefoxProxyRequests::DispatchError(const ExtensionId& extension_id,
                                         const std::string& message) {
  base::ListValue args;
  args.Append(base::DictValue().Set("message", message));
  EventRouter::Get(context_)->DispatchEventToExtension(
      extension_id, std::make_unique<Event>(
                        events::FOR_TEST, kOnError,
                        base::MakeRefCounted<EventArgs>(std::move(args))));
}

template <>
void BrowserContextKeyedAPIFactory<
    FirefoxProxyRequests>::DeclareFactoryDependencies() {
  DependsOn(ExtensionsBrowserClient::Get()->GetExtensionSystemFactory());
  DependsOn(EventRouterFactory::GetInstance());
  DependsOn(ExtensionHostRegistry::GetFactory());
  DependsOn(ExtensionPrefsFactory::GetInstance());
  DependsOn(ExtensionRegistryFactory::GetInstance());
}

ExtensionFunction::ResponseAction ProxyInternalReportResultFunction::Run() {
  EXTENSION_FUNCTION_VALIDATE(args().size() == 3 && args()[0].is_int() &&
                              args()[1].is_list() && args()[2].is_list());
  std::vector<std::string> errors;
  for (const base::Value& error : args()[2].GetList()) {
    EXTENSION_FUNCTION_VALIDATE(error.is_string());
    errors.push_back(error.GetString());
  }
  if (FirefoxProxyRequests* requests =
          FirefoxProxyRequests::Get(browser_context())) {
    requests->OnAnswer(extension_id(), args()[0].GetInt(), args()[1].GetList(),
                       errors);
  }
  return RespondNow(NoArguments());
}

}  // namespace extensions
