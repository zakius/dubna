// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#include "net/base/firefox_proxy_request.h"

#include <algorithm>
#include <memory>

namespace net {

namespace {

// The address is the key of the user data.
constexpr char kUserDataKey = 0;

struct KeyData : public base::SupportsUserData::Data {
  explicit KeyData(uint64_t key) : key(key) {}

  const uint64_t key;
};

}  // namespace

uint64_t FirefoxProxyRequestKey(int32_t process_id, int32_t request_id) {
  if (request_id == 0) {
    return kNoFirefoxProxyRequest;
  }
  const uint32_t process = static_cast<uint32_t>(std::max(process_id, 0));
  return (uint64_t{process} << 32) | static_cast<uint32_t>(request_id);
}

void SetFirefoxProxyRequestKey(base::SupportsUserData& url_request,
                               uint64_t key) {
  url_request.SetUserData(&kUserDataKey, std::make_unique<KeyData>(key));
}

uint64_t GetFirefoxProxyRequestKey(const base::SupportsUserData& url_request) {
  const auto* data =
      static_cast<const KeyData*>(url_request.GetUserData(&kUserDataKey));
  return data ? data->key : kNoFirefoxProxyRequest;
}

}  // namespace net
