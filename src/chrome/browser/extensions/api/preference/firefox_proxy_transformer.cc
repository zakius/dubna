// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#include "chrome/browser/extensions/api/preference/firefox_proxy_transformer.h"

#include <stdint.h>

#include <string_view>
#include <utility>
#include <vector>

#include "base/json/json_writer.h"
#include "base/no_destructor.h"
#include "base/strings/strcat.h"
#include "base/strings/string_split.h"
#include "base/strings/string_util.h"
#include "build/build_config.h"
#include "chrome/browser/profiles/profile.h"
#include "components/prefs/pref_service.h"
#include "components/proxy_config/proxy_config_dictionary.h"
#include "components/proxy_config/proxy_config_pref_names.h"
#include "components/proxy_config/proxy_prefs.h"
#include "extensions/browser/api/proxy/proxy_api_helpers.h"
#include "extensions/browser/extension_util.h"
#include "extensions/common/extension.h"
#include "extensions/common/firefox_add_on.h"
#include "net/base/host_port_pair.h"
#include "net/base/ip_address.h"
#include "net/base/proxy_chain.h"
#include "net/base/proxy_server.h"
#include "net/base/url_util.h"
#include "net/proxy_resolution/proxy_config.h"
#include "net/proxy_resolution/proxy_list.h"
#include "url/gurl.h"
#include "url/third_party/mozilla/url_parse.h"

namespace extensions {

namespace {

// The keys of Firefox's value.
constexpr char kProxyType[] = "proxyType";
constexpr char kAutoConfigUrl[] = "autoConfigUrl";
constexpr char kAutoLogin[] = "autoLogin";
constexpr char kProxyDns[] = "proxyDNS";
constexpr char kHttpProxyAll[] = "httpProxyAll";
constexpr char kSocksVersion[] = "socksVersion";
constexpr char kPassthrough[] = "passthrough";
constexpr char kHttp[] = "http";
constexpr char kSsl[] = "ssl";
constexpr char kSocks[] = "socks";

// Firefox's value, kept in the pref beside Chromium's keys: Chromium's have no
// place for all of it (autoLogin, or the proxies while the type isn't
// "manual"), and get() gives an add-on what it set. Chromium ignores the key.
constexpr char kFirefoxValue[] = "firefox";

// The PAC script behind a blob: autoConfigUrl, which proxy_custom_bindings.js
// adds to the value.
constexpr char kAutoConfigScript[] = "autoConfigScript";

// Firefox's error for a value it refuses, which shows it as JavaScript would.
std::string InvalidValueError(const base::Value* value, std::string_view name) {
  std::string shown = "undefined";
  if (value) {
    shown = value->is_string() ? value->GetString()
                               : base::WriteJson(*value).value_or("");
  }
  return base::StrCat({shown, " is not a valid value for ", name, "."});
}

// What JavaScript takes for false.
bool IsFalsy(const base::Value* value) {
  return !value || value->is_none() || value->GetIfBool() == false ||
         value->GetIfDouble() == 0 ||
         (value->is_string() && value->GetString().empty());
}

// The proxy that a setting names, as "host", "host:port" or a URL; an empty
// one if it isn't valid.
net::HostPortPair ParseProxy(const base::Value& address,
                             uint16_t default_port) {
  if (!address.is_string()) {
    return net::HostPortPair();
  }
  std::string spec = address.GetString();
  if (!spec.contains("://")) {
    spec = "http://" + spec;
  }
  const GURL url(spec);
  if (!url.is_valid() || !url.has_host()) {
    return net::HostPortPair();
  }
  // Not from the GURL, which drops its scheme's default port: 80 in the
  // "proxy:80" of an ssl proxy, whose own default is 443.
  const int port = url::ParsePort(spec, url::ParseStandardUrl(spec).port);
  return net::HostPortPair(url.HostNoBrackets(),
                           port > 0 ? port : default_port);
}

// Where Chromium loads the PAC script from.
std::string PacUrl(const base::DictValue& value) {
  if (const std::string* script = value.FindString(kAutoConfigScript)) {
    return proxy_api_helpers::CreateDataURLFromPACScript(*script);
  }
  return GURL(*value.FindString(kAutoConfigUrl)).spec();
}

// Adds the proxy for `url_scheme`, if the setting has one, to Chromium's rules.
void AddProxy(const char* url_scheme,
              net::ProxyServer::Scheme scheme,
              const net::HostPortPair& proxy,
              std::string& rules) {
  if (!proxy.IsEmpty()) {
    ProxyConfigDictionary::EncodeAndAppendProxyServer(
        url_scheme, net::ProxyServer(scheme, proxy), &rules);
  }
}

// Chromium's bypass rules for Firefox's list of hosts that need no proxy. They
// differ in a plain host: Firefox's "foo.bar" is its subdomains too.
std::string BypassList(const std::string& passthrough) {
  std::vector<std::string> rules;
  for (std::string_view entry :
       base::SplitStringPiece(passthrough, ", \t\r\n", base::TRIM_WHITESPACE,
                              base::SPLIT_WANT_NONEMPTY)) {
    net::IPAddress ip;
    if (ip.AssignFromIPLiteral(entry)) {
      rules.push_back(ip.IsIPv6() ? base::StrCat({"[", entry, "]"})
                                  : std::string(entry));
      continue;
    }
    std::string host;
    int port;
    if (entry == "<local>" || entry.contains('/') ||
        (net::ParseHostAndPort(entry, &host, &port) &&
         ip.AssignFromIPLiteral(host))) {
      rules.emplace_back(entry);
      continue;
    }
    // "*.foo.bar" is ".foo.bar" to Firefox, and "*" no host at all.
    if (entry.starts_with('*')) {
      entry.remove_prefix(1);
    }
    if (entry.empty()) {
      continue;
    }
    rules.emplace_back(entry);
    if (!entry.starts_with('.')) {
      rules.push_back(base::StrCat({".", entry}));
    }
  }
  return base::JoinString(rules, ",");
}

// Firefox's value with its defaults.
base::DictValue DefaultValue(std::string_view type) {
  return base::DictValue()
      .Set(kProxyType, type)
      .Set(kAutoConfigUrl, "")
      .Set(kAutoLogin, false)
      .Set(kProxyDns, true)
      .Set(kHttpProxyAll, false)
      .Set(kSocksVersion, 5)
      .Set(kPassthrough, "")
      .Set(kHttp, "")
      .Set(kSsl, "")
      .Set(kSocks, "");
}

// The first proxy of a list; none if it is empty or a direct connection.
const net::ProxyServer* FirstProxy(const net::ProxyList& proxies) {
  if (proxies.IsEmpty() || proxies.First().is_direct()) {
    return nullptr;
  }
  return &proxies.First().First();
}

void SetProxy(const char* key,
              const net::ProxyServer* proxy,
              base::DictValue& value) {
  if (!proxy) {
    return;
  }
  value.Set(key, proxy->host_port_pair().ToString());
  if (proxy->is_socks()) {
    const bool socks4 = proxy->scheme() == net::ProxyServer::SCHEME_SOCKS4;
    value.Set(kSocksVersion, socks4 ? 4 : 5);
    value.Set(kProxyDns, !socks4);
  }
}

// Chromium's fixed servers, which a Chrome extension, the command line or a
// policy set, as Firefox's manual proxies.
base::DictValue ManualValue(const ProxyConfigDictionary& config) {
  base::DictValue value = DefaultValue("manual");
  std::string servers;
  config.GetProxyServer(&servers);
  net::ProxyConfig::ProxyRules rules;
  rules.ParseFromString(servers);
  if (rules.type == net::ProxyConfig::ProxyRules::Type::PROXY_LIST) {
    const net::ProxyServer* proxy = FirstProxy(rules.single_proxies);
    if (proxy && proxy->is_socks()) {
      SetProxy(kSocks, proxy, value);
    } else {
      SetProxy(kHttp, proxy, value);
      SetProxy(kSsl, proxy, value);
      value.Set(kHttpProxyAll, true);
    }
  } else {
    SetProxy(kHttp, FirstProxy(rules.proxies_for_http), value);
    SetProxy(kSsl, FirstProxy(rules.proxies_for_https), value);
    SetProxy(kSocks, FirstProxy(rules.fallback_proxies), value);
  }
  std::string bypass_list;
  if (config.GetBypassList(&bypass_list)) {
    value.Set(kPassthrough, bypass_list);
  }
  return value;
}

bool IsFirefoxProxySetting(const Extension& extension,
                           const std::string& browser_pref) {
  return browser_pref == proxy_config::prefs::kProxy &&
         IsFirefoxAddOn(extension);
}

}  // namespace

std::optional<base::Value> FirefoxProxyTransformer::ExtensionToBrowserPref(
    const base::Value& extension_pref,
    std::string& error,
    bool& bad_message) {
  if (!extension_pref.is_dict()) {
    error = "An unexpected error occurred";
    return std::nullopt;
  }
  const base::DictValue& given = extension_pref.GetDict();

  // The checks are Firefox's (its ext-proxy.js), in its order.
  std::string type = "system";
  const base::Value* given_type = given.Find(kProxyType);
  if (given_type && !given_type->is_none()) {
    const std::string* name = given_type->GetIfString();
    if (!name ||
        (*name != "none" && *name != "autoDetect" && *name != "system" &&
         *name != "manual" && *name != "autoConfig")) {
      error = InvalidValueError(given_type, kProxyType);
      return std::nullopt;
    }
    type = *name;
  }
  base::DictValue value = DefaultValue(type);

  const bool http_proxy_all = !IsFalsy(given.Find(kHttpProxyAll));
  value.Set(kHttpProxyAll, http_proxy_all);

  // Puts the proxy that `address` names, if any, into `value`.
  const auto take_proxy = [&](const char* key, const base::Value* address,
                              uint16_t default_port, net::HostPortPair& proxy) {
    if (IsFalsy(address)) {
      return true;
    }
    proxy = ParseProxy(*address, default_port);
    if (proxy.IsEmpty()) {
      error = InvalidValueError(address, key);
      return false;
    }
    value.Set(key, proxy.ToString());
    return true;
  };
  net::HostPortPair http;
  net::HostPortPair ssl;
  net::HostPortPair socks;
  if (!take_proxy(kHttp, given.Find(kHttp), 80, http) ||
      !take_proxy(kSsl, given.Find(http_proxy_all ? kHttp : kSsl), 443, ssl) ||
      !take_proxy(kSocks, given.Find(kSocks), 1080, socks)) {
    return std::nullopt;
  }

  const base::Value* config_url = given.Find(kAutoConfigUrl);
  if (type == "autoConfig" || !IsFalsy(config_url)) {
    if (!config_url || !config_url->is_string() ||
        !GURL(config_url->GetString()).is_valid()) {
      error = InvalidValueError(config_url, kAutoConfigUrl);
      return std::nullopt;
    }
    value.Set(kAutoConfigUrl, config_url->GetString());
  }

  if (const base::Value* version = given.Find(kSocksVersion)) {
    // A whole number from JavaScript is an int here.
    if (version->GetIfInt() != 4 && version->GetIfInt() != 5) {
      error = InvalidValueError(version, kSocksVersion);
      return std::nullopt;
    }
    value.Set(kSocksVersion, version->GetInt());
  }
  const bool socks4 = value.FindInt(kSocksVersion) == 4;

  // Only Firefox's own add-ons change it from its default, true.
  const base::Value* conservative = given.Find("respectBeConservative");
  if (conservative && conservative->GetIfBool() != true) {
    error = "respectBeConservative can be set by privileged extensions only.";
    return std::nullopt;
  }

  value.Set(kAutoLogin, given.FindBool(kAutoLogin).value_or(false));
  // Firefox lets a SOCKS 5 proxy resolve the names by default.
  value.Set(kProxyDns, given.FindBool(kProxyDns).value_or(!socks4));
  std::string passthrough;
  if (const std::string* hosts = given.FindString(kPassthrough)) {
    passthrough = *hosts;
    value.Set(kPassthrough, passthrough);
  }

  base::DictValue config;
  if (type == "none") {
    config = ProxyConfigDictionary::CreateDirect();
  } else if (type == "autoDetect") {
    config = ProxyConfigDictionary::CreateAutoDetect();
  } else if (type == "system") {
    config = ProxyConfigDictionary::CreateSystem();
  } else if (type == "autoConfig") {
    config = ProxyConfigDictionary::CreatePacScript(PacUrl(given),
                                                    /*pac_mandatory=*/false);
  } else {
    std::string rules;
    AddProxy("http", net::ProxyServer::SCHEME_HTTP, http, rules);
    AddProxy("https", net::ProxyServer::SCHEME_HTTP, ssl, rules);
    // The one for every scheme without its own proxy, as in Firefox.
    AddProxy("socks",
             socks4 ? net::ProxyServer::SCHEME_SOCKS4
                    : net::ProxyServer::SCHEME_SOCKS5,
             socks, rules);
    config = ProxyConfigDictionary::CreateFixedServers(rules,
                                                       BypassList(passthrough));
  }
  config.Set(kFirefoxValue, std::move(value));
  return base::Value(std::move(config));
}

std::optional<base::Value> FirefoxProxyTransformer::BrowserToExtensionPref(
    const base::Value& browser_pref,
    bool is_incognito_profile) {
  if (const base::DictValue* value =
          browser_pref.GetDict().FindDict(kFirefoxValue)) {
    return base::Value(value->Clone());
  }
  const ProxyConfigDictionary config(browser_pref.GetDict().Clone());
  ProxyPrefs::ProxyMode mode;
  if (!config.GetMode(&mode)) {
    return std::nullopt;
  }
  switch (mode) {
    case ProxyPrefs::MODE_DIRECT:
      return base::Value(DefaultValue("none"));
    case ProxyPrefs::MODE_AUTO_DETECT:
      return base::Value(DefaultValue("autoDetect"));
    case ProxyPrefs::MODE_PAC_SCRIPT: {
      std::string url;
      config.GetPacUrl(&url);
      return base::Value(DefaultValue("autoConfig").Set(kAutoConfigUrl, url));
    }
    case ProxyPrefs::MODE_FIXED_SERVERS:
      return base::Value(ManualValue(config));
    default:
      return base::Value(DefaultValue("system"));
  }
}

PrefTransformerInterface* FirefoxSettingTransformer(
    const Extension& extension,
    const std::string& browser_pref,
    PrefTransformerInterface* chromium) {
  if (!IsFirefoxProxySetting(extension, browser_pref)) {
    return chromium;
  }
  static base::NoDestructor<FirefoxProxyTransformer> transformer;
  return transformer.get();
}

std::optional<std::string> FirefoxProxySettingsError(
    const Extension& extension,
    const std::string& pref_key,
    content::BrowserContext& context,
    bool is_set) {
  if (pref_key != "proxy" || !IsFirefoxAddOn(extension)) {
    return std::nullopt;
  }
#if BUILDFLAG(IS_ANDROID)
  return "proxy.settings is not supported on android.";
#else
  if (!is_set) {
    return std::nullopt;
  }
  // The settings are the private windows' too.
  if (!util::IsIncognitoEnabled(extension.id(), &context)) {
    return "proxy.settings requires private browsing permission.";
  }
  if (Profile::FromBrowserContext(&context)->GetPrefs()->IsManagedPreference(
          proxy_config::prefs::kProxy)) {
    return "Proxy settings are being managed by the Policies manager.";
  }
  return std::nullopt;
#endif
}

base::DictValue FirefoxSettingChange(const Extension& extension,
                                     const PrefService& prefs,
                                     const std::string& browser_pref,
                                     base::DictValue details) {
  if (IsFirefoxProxySetting(extension, browser_pref)) {
    PrefTransformerInterface* transformer =
        FirefoxSettingTransformer(extension, browser_pref, nullptr);
    if (std::optional<base::Value> value = transformer->BrowserToExtensionPref(
            prefs.GetValue(browser_pref), /*is_incognito_profile=*/false)) {
      details.Set("value", std::move(*value));
    }
  }
  return details;
}

}  // namespace extensions
