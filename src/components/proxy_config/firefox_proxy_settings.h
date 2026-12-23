// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#ifndef COMPONENTS_PROXY_CONFIG_FIREFOX_PROXY_SETTINGS_H_
#define COMPONENTS_PROXY_CONFIG_FIREFOX_PROXY_SETTINGS_H_

#include <optional>

#include "base/values.h"
#include "components/proxy_config/proxy_config_export.h"

// Firefox add-ons (dubna's webextensions/README.md): the value of
// proxy.settings that a Firefox add-on set, kept in Chromium's proxy pref
// beside Chromium's own keys (firefox_proxy_transformer.h). Chromium's have no
// place for all of it (autoLogin, or the proxies while the type isn't
// "manual"), and get() gives an add-on what it set.
namespace proxy_config {

inline constexpr char kFirefoxProxyValue[] = "firefox";
inline constexpr char kFirefoxProxyAutoLogin[] = "autoLogin";
inline constexpr char kFirefoxProxyDns[] = "proxyDNS";

// Whether the SOCKS proxy in `pref`, the proxy pref's value, looks up the
// hosts itself. Nothing if no Firefox add-on set it.
PROXY_CONFIG_EXPORT std::optional<bool> GetFirefoxProxyDns(
    const base::DictValue& pref);

// Whether a proxy that asks for a login gets the saved one without a dialog.
PROXY_CONFIG_EXPORT bool GetFirefoxProxyAutoLogin(const base::DictValue& pref);

}  // namespace proxy_config

#endif  // COMPONENTS_PROXY_CONFIG_FIREFOX_PROXY_SETTINGS_H_
