// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#include "chrome/browser/extensions/api/browsing_data/firefox_browsing_data.h"

#include <algorithm>
#include <utility>

#include "base/barrier_closure.h"
#include "base/functional/bind.h"
#include "base/functional/callback.h"
#include "base/strings/string_util.h"
#include "chrome/browser/profiles/profile.h"
#include "content/public/browser/storage_partition.h"
#include "extensions/common/extension.h"
#include "extensions/common/firefox_add_on.h"
#include "mojo/public/cpp/bindings/callback_helpers.h"
#include "net/cookies/canonical_cookie.h"
#include "services/network/public/mojom/cookie_manager.mojom.h"

namespace extensions {

namespace {

network::mojom::CookieManager* CookieManager(Profile* profile) {
  return profile->GetDefaultStoragePartition()
      ->GetCookieManagerForBrowserProcess();
}

void DeleteHostCookies(base::WeakPtr<Profile> profile,
                       std::vector<std::string> hostnames,
                       base::Time since,
                       base::OnceClosure done,
                       const std::vector<net::CanonicalCookie>& cookies) {
  if (!profile) {
    std::move(done).Run();
    return;
  }
  std::vector<const net::CanonicalCookie*> matching;
  for (const net::CanonicalCookie& cookie : cookies) {
    std::string_view domain = cookie.Domain();
    if (domain.starts_with('.')) {
      domain.remove_prefix(1);
    }
    if (std::ranges::contains(hostnames, domain) &&
        (since.is_null() || cookie.CreationDate() >= since)) {
      matching.push_back(&cookie);
    }
  }
  base::RepeatingClosure deleted =
      base::BarrierClosure(matching.size(), std::move(done));
  for (const net::CanonicalCookie* cookie : matching) {
    // A cookie pipe that drops still counts the cookie, so that the call
    // answers.
    CookieManager(profile.get())
        ->DeleteCanonicalCookie(
            *cookie, mojo::WrapCallbackWithDefaultInvokeIfNotRun(
                         base::BindOnce([](base::RepeatingClosure deleted,
                                           bool) { deleted.Run(); },
                                        deleted),
                         false));
  }
}

}  // namespace

std::optional<std::vector<std::string>> FirefoxHostnames(
    const Extension* extension,
    const base::DictValue& options) {
  const base::ListValue* list = options.FindList("hostnames");
  if (!extension || !IsFirefoxAddOn(*extension) || !list) {
    return std::nullopt;
  }
  std::vector<std::string> hostnames;
  for (const base::Value& hostname : *list) {
    if (hostname.is_string()) {
      hostnames.push_back(base::ToLowerASCII(hostname.GetString()));
    }
  }
  return hostnames;
}

base::ListValue FirefoxHostnameOrigins(
    const std::vector<std::string>& hostnames) {
  base::ListValue origins;
  for (const std::string& hostname : hostnames) {
    origins.Append("https://" + hostname);
    origins.Append("http://" + hostname);
  }
  return origins;
}

void RemoveFirefoxHostCookies(Profile* profile,
                              const std::vector<std::string>& hostnames,
                              base::Time since,
                              base::OnceClosure done) {
  // With no answer, as when the network service or the profile goes, no
  // cookies are deleted and the call still answers.
  CookieManager(profile)->GetAllCookies(
      mojo::WrapCallbackWithDefaultInvokeIfNotRun(
          base::BindOnce(&DeleteHostCookies, profile->GetWeakPtr(), hostnames,
                         since, std::move(done)),
          std::vector<net::CanonicalCookie>()));
}

}  // namespace extensions
