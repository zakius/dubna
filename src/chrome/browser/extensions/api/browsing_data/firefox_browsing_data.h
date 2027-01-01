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

// Leaves of `result`, what browsingData.settings() gives, what Firefox's has
// for a Firefox add-on: `since`, and the data types Firefox's dialog clears.
// A policy that keeps history still shows in dataRemovalPermitted.
void KeepFirefoxSettings(const Extension* extension, base::DictValue& result);

// Whether `function`, with its `args`, is a Firefox add-on's call that removes
// the saved passwords. Chromium's API no longer does; RemoveFirefoxData() does.
bool RemovesFirefoxPasswords(const ExtensionFunction& function,
                             const base::ListValue& args);

// The error for a Firefox add-on's removal of the data types in
// `removal_mask` since `since`, with `function`'s `args`, or empty when it
// may go ahead. Firefox refuses the data of installed web apps and of
// extensions (RemovalOptions.originTypes), `since` for local storage, a
// RemovalOptions.cookieStoreId that doesn't exist, and one with a data type
// that it doesn't clear by store, with its errors. Refused only here: passwords
// with a list of sites, where Firefox ignores the list and removes them all.
std::string FirefoxRemovalError(const ExtensionFunction& function,
                                const base::ListValue& args,
                                uint64_t removal_mask,
                                base::Time since);

// Removes, for a Firefox add-on, what Firefox clears otherwise than Chromium:
// - The cache goes whole, whatever `since` says.
// - Form data is what was typed in forms, not addresses and payment cards.
// - The saved passwords go, which Chromium's API refuses.
// - Downloads leave the list of private windows too.
// - With RemovalOptions.cookieStoreId, cookies, indexedDB and local storage go
//   only in that store: the default one, or a container's storage partition.
//   In the private store only cookies go.
// - Without it, Chromium's removal clears the containers as well as the
//   default store (Helium's clear-data.patch), and this the private store's
//   cookies. Cookies of `hostnames` go here in each container too.
// A store's cookies go as the default store's do: those of `hostnames`, or
// else of Chromium's `origins` in `mode`, since `since`.
// Takes out of `removal_mask` what Chromium's removal must leave alone after
// this. Adds each removal it starts to `pending_tasks`, and `observer` hears
// of each when it is done, as `remover`'s observer.
void RemoveFirefoxData(const ExtensionFunction& function,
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
