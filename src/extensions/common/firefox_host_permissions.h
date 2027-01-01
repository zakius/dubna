// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#ifndef EXTENSIONS_COMMON_FIREFOX_HOST_PERMISSIONS_H_
#define EXTENSIONS_COMMON_FIREFOX_HOST_PERMISSIONS_H_

#include <stddef.h>

#include <optional>
#include <string>
#include <string_view>
#include <vector>

class GURL;

namespace extensions {

class Extension;
class URLPatternSet;

// Firefox add-ons (dubna's webextensions/README.md): Firefox takes the host
// patterns in an add-on's optional_permissions as optional host permissions
// in Manifest V3 too (OptionalPermissionOrOrigin in its manifest schema).
// Chromium reads Manifest V3's host patterns only from host_permissions and
// optional_host_permissions. A Manifest V3 add-on's permissions take only
// permission names in Firefox, which drops a host pattern there with a
// warning, as Chromium does.
// For a Firefox add-on (firefox_add_on.h) and the key optional_permissions,
// moves the host patterns out of `unhandled`, the key's strings that aren't
// API permissions, and returns them. A string that Firefox reads as a
// permission's name ("foo", "foo.bar") stays. Returns none for other keys
// and other extensions.
std::vector<std::string> TakeFirefoxHostPatterns(
    const Extension& extension,
    std::string_view key,
    std::vector<std::string>* unhandled);

// Whether a Firefox add-on's host `pattern` is one of the about: scheme,
// which Firefox's manifest schema drops without a warning, where Chromium
// warns that the pattern is malformed.
bool IsQuietFirefoxHostPattern(const Extension& extension,
                               std::string_view pattern);

// Firefox's warning for a permission's name ("tabs") as item `index` of a
// Firefox add-on's host_permissions or optional_host_permissions (`key`), which
// both browsers then ignore. nullopt for other extensions, other keys and other
// malformed patterns, which keep Chromium's warning.
std::optional<std::string> FirefoxHostPermissionWarning(
    const Extension& extension,
    std::string_view key,
    size_t index,
    std::string_view pattern);

// Whether `patterns` match every http and https URL, as Firefox's
// MatchPatternSetCore::MatchesAllWebUrls().
bool MatchesAllWebUrls(const URLPatternSet& patterns);

// Whether the content scripts of `extension` fetch() and XMLHttpRequest from
// the hosts that the add-on has permission for, past CORS and with the page's
// cookies: those of a Firefox add-on with Manifest V2, as in Firefox. A host
// that is only in optional_permissions counts, as the user may grant it while
// a page is open; until then the network service's list of the add-on's hosts
// (cors_util.h) lacks it, so CORS holds.
bool HasCrossOriginContentScripts(const Extension& extension);

// Whether the content scripts of `extension` import(), fetch() and
// XMLHttpRequest the add-on's own files that it doesn't list in
// web_accessible_resources: those of a Firefox add-on with Manifest V2, as in
// Firefox (nsScriptSecurityManager::CheckLoadURIWithPrincipal()). The page that
// such a script runs in still can't.
bool ContentScriptsLoadOwnFiles(const Extension& extension);

// Whether a click on the button of `extension` gives it activeTab at `url`
// without that permission: a Firefox add-on with Manifest V3 that may ask for
// the site (Firefox's addActiveTabPermission()). Its required sites are among
// them in Firefox; here those are withheld ones.
bool IsFirefoxOptionalSite(const Extension& extension, const GURL& url);

}  // namespace extensions

#endif  // EXTENSIONS_COMMON_FIREFOX_HOST_PERMISSIONS_H_
