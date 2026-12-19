// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#include "net/base/firefox_proxy_authorization.h"

#include <algorithm>
#include <optional>
#include <utility>
#include <vector>

#include "base/check.h"
#include "base/no_destructor.h"
#include "base/synchronization/lock.h"
#include "base/thread_annotations.h"
#include "net/http/http_request_headers.h"

namespace net {

namespace {

// A header's number is its index. Entries stay until the process ends, since a
// connection may use its number at any time. Locked: the browser's UI thread
// and an in-process network service share the table.
struct Table {
  base::Lock lock;
  std::vector<std::string> values GUARDED_BY(lock);
};

Table& GetTable() {
  static base::NoDestructor<Table> table;
  return *table;
}

}  // namespace

ProxyChain ProxyChainWithFirefoxAuthorization(const ProxyServer& proxy,
                                              std::string_view value) {
  CHECK(proxy.is_http() || proxy.is_https());
  CHECK(!value.empty());
  Table& table = GetTable();
  base::AutoLock lock(table.lock);
  auto it = std::ranges::find(table.values, value);
  const int number = static_cast<int>(it - table.values.begin());
  if (it == table.values.end()) {
    table.values.emplace_back(value);
  }
  return ProxyChain::WithOpaqueData({proxy}, number);
}

std::string GetFirefoxProxyAuthorization(const ProxyChain& chain) {
  const std::optional<int> number = chain.opaque_data();
  if (!number || !chain.is_get_to_proxy_allowed()) {
    return std::string();
  }
  Table& table = GetTable();
  base::AutoLock lock(table.lock);
  const size_t index = static_cast<size_t>(*number);
  return index < table.values.size() ? table.values[index] : std::string();
}

void AddFirefoxProxyAuthorization(const ProxyChain& chain,
                                  HttpRequestHeaders* headers) {
  std::string value = GetFirefoxProxyAuthorization(chain);
  if (!value.empty()) {
    headers->SetHeader(HttpRequestHeaders::kProxyAuthorization,
                       std::move(value));
  }
}

}  // namespace net
