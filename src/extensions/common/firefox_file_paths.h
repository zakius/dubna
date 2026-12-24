// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#ifndef EXTENSIONS_COMMON_FIREFOX_FILE_PATHS_H_
#define EXTENSIONS_COMMON_FIREFOX_FILE_PATHS_H_

#include <set>
#include <string>
#include <string_view>
#include <vector>

#include "extensions/common/user_script.h"

namespace base {
class FilePath;
}

namespace extensions {

class Extension;
class ManifestHandler;
struct InstallWarning;

// Firefox add-ons (dubna's webextensions/README.md): Firefox reads a file path
// of the manifest as a URL, and loads an add-on whose manifest names a file
// that the add-on doesn't have. It shows no icon for a missing icon and a blank
// sidebar for a missing panel. Chromium refuses such an add-on.

// `path` as a Firefox add-on's manifest means it: without the spaces around
// it, which a URL drops (" icon.png" is icon.png). Another extension's `path`
// stays as it is.
std::string_view FirefoxResourcePath(const Extension& extension,
                                     std::string_view path);

// Firefox refuses an add-on whose icons, or the default_icon of an action
// that it reads (browser_action in Manifest V2, action from V3, page_action,
// and on desktop sidebar_action), aren't paths in the add-on: a value that
// isn't a string, one of spaces alone, an absolute URL
// ("http://foo.com/icon.png"), or icons that aren't an object. Chromium
// refuses most of them with its own error. For such a Firefox add-on, sets
// `error` to Firefox's ("Reading manifest: Error processing icons.16: ...")
// and returns false; returns true for any other extension.
bool CheckFirefoxIconPaths(const Extension& extension, std::u16string* error);

// Called when `handler` refuses `extension` (ManifestHandler::Validate). When
// the handler checks the files of icons, actions or the side panel and
// `extension` is a Firefox add-on, moves `error` to `warnings` and returns
// true: the add-on loads. The browser shows the default icon for an icon file
// that the add-on doesn't have.
bool FirefoxLoadsWithoutFile(const Extension& extension,
                             const ManifestHandler& handler,
                             std::string* error,
                             std::vector<InstallWarning>* warnings);

// The content scripts of `extension`, a Firefox add-on, without the files that
// it doesn't have, for the check of the others' content. Adds Chromium's error
// for each such file to `warnings`. The add-on loads, and the script runs its
// other files, where Firefox runs none of them.
UserScriptList FirefoxContentScriptsWithFiles(
    const Extension& extension,
    std::vector<InstallWarning>* warnings);

// Removes from `image_paths`, the images that the installer decodes, those
// that a Firefox add-on at `extension_root` doesn't have or that are empty, as
// FirefoxLoadsWithoutFile() lets it load without them.
void RemoveMissingFirefoxImages(const Extension& extension,
                                const base::FilePath& extension_root,
                                std::set<base::FilePath>* image_paths);

}  // namespace extensions

#endif  // EXTENSIONS_COMMON_FIREFOX_FILE_PATHS_H_
