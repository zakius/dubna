// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#ifndef EXTENSIONS_RENDERER_FIREFOX_MEMBERS_H_
#define EXTENSIONS_RENDERER_FIREFOX_MEMBERS_H_

#include <string>
#include <string_view>
#include <vector>

#include "base/functional/function_ref.h"
#include "v8/include/v8-forward.h"
#include "v8/include/v8-local-handle.h"

namespace extensions {

class ScriptContext;

// Firefox add-ons (dubna's webextensions/README.md): whether the bindings
// leave `feature_name` out of a Firefox add-on's `script_context`, as they
// leave out a feature the context doesn't have, where Chromium has it and
// Firefox doesn't, so that `typeof` is "undefined":
// - what Firefox doesn't have at all, such as downloads.onDeterminingFilename.
// - storage.session in a content script, where Chromium's calls fail until the
//   background page calls setAccessLevel(), which Firefox doesn't have.
// - downloads.open without the downloads.open permission, where Chromium's
//   call fails.
// - tabs.captureTab without the <all_urls> permission, and
//   tabs.captureVisibleTab without it and activeTab, where the calls fail.
// - runtime.onUserScriptConnect and onUserScriptMessage without the userScripts
//   permission.
bool IsHiddenFromFirefoxAddOn(const ScriptContext& script_context,
                              std::string_view feature_name);

// Firefox add-ons: deletes from `api`, a new object of the namespace `api_name`
// in a Firefox add-on's `script_context`, what Firefox doesn't have in the
// objects it holds, such as privacy.services.autofillEnabled. The bindings ask
// IsHiddenFromFirefoxAddOn() only about the namespace's own members.
void DeleteChromiumProperties(ScriptContext& script_context,
                              std::string_view api_name,
                              v8::Local<v8::Object> api);

// Firefox add-ons: deletes from `object`, the global browser or chrome of a
// Firefox add-on's `script_context`, the properties that Firefox doesn't have
// and that need no permission: chrome.dom, and chrome.loadTimes() and
// chrome.csi(), which Chromium gives every page and by which libraries know
// Chrome.
void DeleteChromiumNamespaces(ScriptContext& script_context,
                              v8::Local<v8::Object> object);

// Firefox add-ons: a page that the add-on gets a permission in, such as
// nativeMessaging after permissions.request(), has the permission's functions
// at once in Firefox, and loses them with the permission. Chromium gives an
// open page the namespaces of a new permission, but changes no members of a
// namespace the page has used, such as runtime.connectNative.
//
// Adds to each namespace in `apis`, the ones a Firefox add-on's
// `script_context` has used, the members it lacks, and removes the functions
// and settings it no longer has; the same for browser's object of the namespace
// (firefox_browser_object.h). `create_api` makes a namespace's object with what
// is available now.
void UpdateFirefoxMembers(
    ScriptContext& script_context,
    v8::Local<v8::Object> apis,
    base::FunctionRef<v8::Local<v8::Object>(const std::string&)> create_api);

// Firefox add-ons: Firefox takes a whole namespace, such as bookmarks, from an
// open page once its permission is gone, so that `if (browser.bookmarks)` is
// false; Chromium leaves one there whose calls fail. Deletes from `object`, the
// global browser or chrome of a Firefox add-on's `script_context`, the
// namespaces named after a permission that `available`, the names of the API
// features the context has, doesn't hold.
void DeleteLostFirefoxApis(ScriptContext& script_context,
                           const std::vector<std::string>& available,
                           v8::Local<v8::Object> object);

}  // namespace extensions

#endif  // EXTENSIONS_RENDERER_FIREFOX_MEMBERS_H_
