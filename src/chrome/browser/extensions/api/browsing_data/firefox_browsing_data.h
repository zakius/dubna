// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#ifndef CHROME_BROWSER_EXTENSIONS_API_BROWSING_DATA_FIREFOX_BROWSING_DATA_H_
#define CHROME_BROWSER_EXTENSIONS_API_BROWSING_DATA_FIREFOX_BROWSING_DATA_H_

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "base/functional/callback_forward.h"
#include "base/time/time.h"
#include "base/values.h"
#include "content/public/browser/browsing_data_filter_builder.h"
#include "content/public/browser/browsing_data_remover.h"
#include "url/origin.h"

class ExtensionFunction;
class Profile;

namespace extensions {

class Extension;

// Firefox add-ons (dubna's webextensions/README.md): Firefox's
// RemovalOptions.hostnames, for a Firefox add-on that sets it.
std::optional<std::vector<std::string>> FirefoxHostnames(
    const Extension* extension,
    const base::DictValue& options);

// Each hostname's https: and http: origin, as Chromium's `origins` takes
// them, for the data types other than cookies.
base::ListValue FirefoxHostnameOrigins(
    const std::vector<std::string>& hostnames);

// Firefox removes only the cookies whose domain, without its leading dot, is
// one of `hostnames`; Chromium's origin filter would clear the whole
// registrable domain, a tracker's subdomain taking the site's sign-in along.
// Runs `done` once they are gone.
void RemoveFirefoxHostCookies(Profile* profile,
                              const std::vector<std::string>& hostnames,
                              base::Time since,
                              base::OnceClosure done);

// The error for a Firefox add-on's removal of the data types in
// `removal_mask` since `since`, with `function`'s `args`, or empty when it
// may go ahead. Firefox refuses `since` for local storage, a
// RemovalOptions.cookieStoreId that doesn't exist, and one with a data type
// that it doesn't clear by store, with its errors.
std::string FirefoxRemovalError(const ExtensionFunction& function,
                                const base::ListValue& args,
                                uint64_t removal_mask,
                                base::Time since);

// Removes a Firefox add-on's cookies, indexedDB and local storage where
// Firefox does: in each container's storage partition as well as the default
// one's, and the private store's cookies, or only in the store of
// RemovalOptions.cookieStoreId, which in the private store clears its cookies
// alone, as in Firefox. A container's cookies and the private store's go as
// the default store's do: those of `hostnames`, or else of Chromium's
// `origins` in `mode`, since `since`. Takes those data types out of
// `removal_mask` when the default partition isn't one of the stores. Adds
// each removal it starts to `pending_tasks`, and `observer` hears of each
// when it is done, as `remover`'s observer.
void RemoveFirefoxStores(const ExtensionFunction& function,
                         const base::ListValue& args,
                         content::BrowsingDataRemover* remover,
                         content::BrowsingDataRemover::Observer* observer,
                         content::BrowsingDataFilterBuilder::Mode mode,
                         const std::vector<url::Origin>& origins,
                         const std::vector<std::string>& hostnames,
                         base::Time since,
                         uint64_t origin_type_mask,
                         uint64_t& removal_mask,
                         int& pending_tasks);

}  // namespace extensions

#endif  // CHROME_BROWSER_EXTENSIONS_API_BROWSING_DATA_FIREFOX_BROWSING_DATA_H_
