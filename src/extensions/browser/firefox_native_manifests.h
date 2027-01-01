// Copyright 2027 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#ifndef EXTENSIONS_BROWSER_FIREFOX_NATIVE_MANIFESTS_H_
#define EXTENSIONS_BROWSER_FIREFOX_NATIVE_MANIFESTS_H_

#include <string>
#include <vector>

#include "base/files/file_path.h"

namespace extensions {

class Extension;

// Firefox add-ons (dubna's webextensions/README.md): the JSON files with which
// another program or an administrator gives a Firefox add-on something outside
// the browser, in the places where Firefox looks for them
// (NativeManifests.sys.mjs).
enum class FirefoxNativeManifest {
  // A native application for runtime.connectNative(), by its name
  // (firefox_native_host_launcher.h).
  kNativeApplication,
  // The data of storage.managed, by the add-on's Gecko ID
  // (firefox_managed_storage.h).
  kManagedStorage,
};

// The Gecko ID of `add_on`, a Firefox add-on, by which such a manifest names
// it, when that ID is the add-on's own: when AMO signed it, or when the user
// loaded the add-on unpacked. Anyone can write any Gecko ID into an unsigned
// .xpi, so for one from there it is empty.
std::string OwnGeckoId(const Extension& add_on);

// Where the manifest `name` of the type `type` may be, in Firefox's order. The
// name becomes part of the paths, so the caller has to have checked it. Without
// `allow_user_level`, only the places for all users. Empty on Android, where
// Firefox has no native manifests either. Call it where blocking is allowed.
std::vector<base::FilePath> FirefoxNativeManifestPaths(
    FirefoxNativeManifest type,
    const std::string& name,
    bool allow_user_level);

}  // namespace extensions

#endif  // EXTENSIONS_BROWSER_FIREFOX_NATIVE_MANIFESTS_H_
