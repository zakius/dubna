// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#include "chrome/browser/extensions/api/proxy_internal/proxy_internal_api.h"

#include <algorithm>
#include <cmath>
#include <optional>
#include <utility>

#include "base/no_destructor.h"
#include "base/strings/strcat.h"
#include "base/strings/string_number_conversions.h"
#include "base/strings/string_util.h"
#include "base/time/time.h"
#include "base/timer/timer.h"
#include "content/public/browser/browser_context.h"
#include "extensions/browser/api/web_request/firefox_proxy_request.h"
#include "extensions/browser/event_router_factory.h"
#include "extensions/browser/extension_event_histogram_value.h"
#include "extensions/browser/extension_registry.h"
#include "extensions/browser/extension_registry_factory.h"
#include "extensions/browser/extension_util.h"
#include "extensions/browser/extensions_browser_client.h"
#include "extensions/common/event_args.h"
#include "extensions/common/extension.h"
#include "extensions/common/mojom/event_dispatcher.mojom.h"
#include "extensions/common/permissions/permission_set.h"
#include "extensions/common/permissions/permissions_data.h"
#include "extensions/common/url_pattern.h"
#include "net/base/firefox_proxy_authorization.h"
#include "net/base/host_port_pair.h"
#include "net/base/proxy_chain.h"
#include "net/base/proxy_server.h"
#include "net/base/proxy_string_util.h"
#include "net/http/http_util.h"

namespace extensions {

namespace {

constexpr char kOnRequest[] = "proxy.onRequest";
constexpr char kOnError[] = "proxy.onError";

// How long an add-on may take to answer before the next one is asked. Firefox
// waits for ever; here a request whose event never reaches the add-on would
// hang.
constexpr base::TimeDelta kAnswerTimeout = base::Seconds(20);

// Firefox asks the add-ons once for each request, where the browser may
// resolve a request's proxy twice: the first request after an add-on started
// listening was asked twice, 1 ms apart, with one resolution in the NetLog,
// a preconnect looks its proxy up before its connection resolves it, and a
// CORS preflight has its request's key. So an ask for a request whose ask is
// still waiting for the add-ons takes its answer (FirefoxProxyRequests::Ask()),
// and so does one that comes this soon after the ask for it started. Requests
// without a key are the same when their URLs are.
constexpr base::TimeDelta kSameRequest = base::Milliseconds(50);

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
// `type` is the proxy's, in lower case.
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
  if (username && !username->is_string()) {
    return Invalid("proxy server username", username);
  }
  if (username && masque) {
    return "ProxyInfoData: Username not expected for \"masque\" proxy info";
  }

  const base::Value* password = dict.Find("password");
  if (password && !password->is_string()) {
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
        !net::HttpUtil::IsValidHeaderValue(header->GetString())) {
      return Invalid("proxy server authorization header", header);
    }
    if (socks) {
      return "ProxyInfoData: ProxyAuthorizationHeader requires type \"https\" "
             "or \"http\" or \"masque\"";
    }
  }

  const base::Value* isolation_key = dict.Find("connectionIsolationKey");
  if (isolation_key && !isolation_key->is_string()) {
    return Invalid("proxy connection isolation key", isolation_key);
  }
  return std::string();
}

// One of Firefox's ProxyInfo, as its ProxyInfoData checks it, with its
// messages. Of what CheckOptions() reads, only proxyAuthorizationHeader is
// followed: Chromium's SOCKS 5 client can't log in.
std::optional<net::ProxyChain> ReadProxy(const base::Value& value,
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
  const std::string* header = dict->FindString("proxyAuthorizationHeader");
  if (header && !header->empty()) {
    return net::ProxyChainWithFirefoxAuthorization(server, *header);
  }
  return net::ProxyChain(std::move(server));
}

// Applies a listener's answer to `current`, the proxies decided so far, as
// Firefox's createProxyInfoFromData() does: null is a direct connection; else
// the answer's proxies in turn, one ProxyInfo or a list of them, up to a
// null, which ends them. A direct one hands over to what was decided before,
// as the end of the list does; when that is a direct connection (Firefox's
// null defaultProxyInfo), the end of the list hands over to nothing, and a
// direct one is a direct connection, after which the list goes on. False,
// with Firefox's message in `error`, for an answer it refuses, which changes
// nothing.
bool ApplyAnswer(const base::Value& answer,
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
    std::optional<net::ProxyChain> chain = ReadProxy(item, error);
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
  while (!requests_.empty()) {
    Finish(requests_.begin()->first);
  }
}

void FirefoxProxyRequests::OnListenerAdded(const EventListenerInfo& details) {
  listening_changed_.Notify();
}

void FirefoxProxyRequests::OnListenerRemoved(const EventListenerInfo& details) {
  listening_changed_.Notify();
}

bool FirefoxProxyRequests::Listening(content::BrowserContext* context) const {
  return !Listeners(context, GURL()).empty();
}

base::CallbackListSubscription FirefoxProxyRequests::OnListeningChanged(
    base::RepeatingClosure callback) {
  return listening_changed_.Add(std::move(callback));
}

std::vector<ExtensionId> FirefoxProxyRequests::Listeners(
    content::BrowserContext* context,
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
    if (context->IsOffTheRecord() && !util::IsIncognitoEnabled(id, context)) {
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
  request->started = now;
  request->told = GetFirefoxProxyRequest(resolution.key, resolution.url);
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
  request->left = Listeners(context, resolution.url);
  request->resolution = std::move(resolution);
  request->answers.push_back(std::move(answer));
  requests_[request_id] = std::move(request);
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
    if (!ApplyAnswer(answer, request.proxies, &message)) {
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
