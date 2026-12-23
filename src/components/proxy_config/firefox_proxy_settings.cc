// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#include "components/proxy_config/firefox_proxy_settings.h"

namespace proxy_config {

std::optional<bool> GetFirefoxProxyDns(const base::DictValue& pref) {
  const base::DictValue* value = pref.FindDict(kFirefoxProxyValue);
  return value ? value->FindBool(kFirefoxProxyDns) : std::nullopt;
}

bool GetFirefoxProxyAutoLogin(const base::DictValue& pref) {
  const base::DictValue* value = pref.FindDict(kFirefoxProxyValue);
  return value && value->FindBool(kFirefoxProxyAutoLogin).value_or(false);
}

}  // namespace proxy_config
