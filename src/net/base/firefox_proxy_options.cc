// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#include "net/base/firefox_proxy_options.h"

#include <algorithm>
#include <optional>
#include <vector>

#include "base/check.h"
#include "base/functional/bind.h"
#include "base/location.h"
#include "base/no_destructor.h"
#include "base/synchronization/lock.h"
#include "base/task/task_traits.h"
#include "base/task/thread_pool.h"
#include "base/thread_annotations.h"
#include "net/http/http_util.h"

namespace net {

namespace {

// How long a login stays in memory once nothing uses it, at least; twice as
// long at most. Each request resolves its proxy again, which counts as a use,
// so only a single request that takes longer than this can miss its login: its
// proxy then gets none.
constexpr base::TimeDelta kUnusedTime = base::Hours(1);

struct Entry {
  int number;
  FirefoxProxyOptions options;
  base::TimeTicks used;
};

// Locked: the browser's UI thread and an in-process network service share the
// table.
struct Table {
  base::Lock lock;
  std::vector<Entry> entries GUARDED_BY(lock);
  // Never given twice, so that a chain that outlives its entry can't get
  // another's login or connections.
  int next_number GUARDED_BY(lock) = 0;
  bool drop_posted GUARDED_BY(lock) = false;
};

Table& GetTable() {
  static base::NoDestructor<Table> table;
  return *table;
}

void DropUnused();

void PostDropUnused() {
  base::ThreadPool::PostDelayedTask(
      FROM_HERE,
      {base::TaskPriority::BEST_EFFORT,
       base::TaskShutdownBehavior::SKIP_ON_SHUTDOWN},
      base::BindOnce(&DropUnused), kUnusedTime);
}

void DropUnused() {
  Table& table = GetTable();
  base::AutoLock lock(table.lock);
  const base::TimeTicks now = base::TimeTicks::Now();
  std::erase_if(table.entries, [now](const Entry& entry) {
    return now - entry.used >= kUnusedTime;
  });
  table.drop_posted = !table.entries.empty();
  if (table.drop_posted) {
    PostDropUnused();
  }
}

}  // namespace

FirefoxProxyOptions::FirefoxProxyOptions() = default;
FirefoxProxyOptions::FirefoxProxyOptions(const FirefoxProxyOptions&) = default;
FirefoxProxyOptions::FirefoxProxyOptions(FirefoxProxyOptions&&) = default;
FirefoxProxyOptions& FirefoxProxyOptions::operator=(
    const FirefoxProxyOptions&) = default;
FirefoxProxyOptions& FirefoxProxyOptions::operator=(FirefoxProxyOptions&&) =
    default;
FirefoxProxyOptions::~FirefoxProxyOptions() = default;

bool AreFirefoxProxyOptionsValid(const ProxyServer& proxy,
                                 const FirefoxProxyOptions& options) {
  if (options.authorization.size() > kMaxFirefoxProxyText ||
      options.isolation_key.size() > kMaxFirefoxProxyText ||
      options.username.size() > kMaxFirefoxProxyLogin ||
      options.password.size() > kMaxFirefoxProxyLogin) {
    return false;
  }
  if (!options.authorization.empty() &&
      (!(proxy.is_http() || proxy.is_https()) ||
       !HttpUtil::IsValidHeaderValue(options.authorization))) {
    return false;
  }
  if (!(options.username.empty() && options.password.empty()) &&
      !proxy.is_socks()) {
    return false;
  }
  if (options.socks5_local_dns &&
      proxy.scheme() != ProxyServer::SCHEME_SOCKS5) {
    return false;
  }
  return !options.socks4_remote_dns ||
         proxy.scheme() == ProxyServer::SCHEME_SOCKS4;
}

ProxyChain ProxyChainWithFirefoxOptions(const ProxyServer& proxy,
                                        const FirefoxProxyOptions& options) {
  CHECK(AreFirefoxProxyOptionsValid(proxy, options));
  Table& table = GetTable();
  base::AutoLock lock(table.lock);
  auto it = std::ranges::find(table.entries, options, &Entry::options);
  if (it == table.entries.end()) {
    it = table.entries.insert(it, Entry{table.next_number++, options});
  }
  it->used = base::TimeTicks::Now();
  if (!table.drop_posted) {
    table.drop_posted = true;
    PostDropUnused();
  }
  return ProxyChain::WithOpaqueData({proxy}, it->number);
}

ProxyList WithFirefoxProxyDns(const ProxyList& proxies, bool proxy_dns) {
  ProxyList result;
  for (const ProxyChain& chain : proxies.AllChains()) {
    FirefoxProxyOptions options;
    if (chain.is_single_proxy()) {
      const ProxyServer::Scheme scheme = chain.First().scheme();
      options.socks4_remote_dns =
          proxy_dns && scheme == ProxyServer::SCHEME_SOCKS4;
      options.socks5_local_dns =
          !proxy_dns && scheme == ProxyServer::SCHEME_SOCKS5;
    }
    result.AddProxyChain(
        options == FirefoxProxyOptions()
            ? chain
            : ProxyChainWithFirefoxOptions(chain.First(), options));
  }
  return result;
}

FirefoxProxyOptions GetFirefoxProxyOptions(const ProxyChain& chain) {
  const std::optional<int> number = chain.opaque_data();
  if (!number) {
    return FirefoxProxyOptions();
  }
  Table& table = GetTable();
  base::AutoLock lock(table.lock);
  auto it = std::ranges::find(table.entries, *number, &Entry::number);
  if (it == table.entries.end()) {
    return FirefoxProxyOptions();
  }
  it->used = base::TimeTicks::Now();
  return it->options;
}

base::TimeDelta GetFirefoxProxyRetryDelay(const ProxyChain& chain,
                                          base::TimeDelta delay) {
  const uint32_t seconds = GetFirefoxProxyOptions(chain).failover_seconds;
  return seconds ? base::Seconds(seconds) : delay;
}

}  // namespace net
