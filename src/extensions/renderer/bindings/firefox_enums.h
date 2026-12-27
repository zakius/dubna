// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#ifndef EXTENSIONS_RENDERER_BINDINGS_FIREFOX_ENUMS_H_
#define EXTENSIONS_RENDERER_BINDINGS_FIREFOX_ENUMS_H_

#include <map>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "v8/include/v8-forward.h"
#include "v8/include/v8-local-handle.h"

namespace extensions {

// Firefox's tabs.UpdatePropertyName (browser/components/extensions/schemas/
// tabs.json).
inline constexpr std::string_view kFirefoxTabProperties[] = {
    "attention",    "audible",     "autoDiscardable", "discarded", "favIconUrl",
    "groupId",      "hidden",      "isArticle",       "mutedInfo", "pinned",
    "sharingState", "splitViewId", "status",          "title",     "url"};

// Firefox's webRequest.ResourceType (toolkit/components/extensions/schemas/
// web_request.json).
inline constexpr std::string_view kFirefoxResourceTypes[] = {
    "main_frame", "sub_frame",      "stylesheet",  "script",    "image",
    "object",     "xmlhttprequest", "xslt",        "ping",      "beacon",
    "xml_dtd",    "font",           "media",       "websocket", "csp_report",
    "imageset",   "web_manifest",   "speculative", "json",      "other"};

// Firefox add-ons (dubna's webextensions/README.md): both browsers give an API
// an object for each enum type of its schema, such as tabs.TabStatus. Firefox's
// key is the value in upper case, so that "favIconUrl" is FAVICONURL and
// "x86-64" is X86-64, where Chromium has FAV_ICON_URL and X86_64
// (StringType.getDescriptor() in Schemas.sys.mjs).
//
// Adds to `object`, the instance of the API `api_name` that `context` gets,
// Firefox's keys beside Chromium's `enums` (APIBinding::enums_: pairs of a
// value and its key by the type's name), and the types and values that only
// Firefox's schemas have. Does nothing unless `context` is a Firefox add-on's.
void AddFirefoxEnums(
    v8::Local<v8::Context> context,
    std::string_view api_name,
    const std::map<std::string,
                   std::vector<std::pair<std::string, std::string>>>& enums,
    v8::Local<v8::Object> object);

}  // namespace extensions

#endif  // EXTENSIONS_RENDERER_BINDINGS_FIREFOX_ENUMS_H_
