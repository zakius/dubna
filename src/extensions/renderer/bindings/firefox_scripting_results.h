// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#ifndef EXTENSIONS_RENDERER_BINDINGS_FIREFOX_SCRIPTING_RESULTS_H_
#define EXTENSIONS_RENDERER_BINDINGS_FIREFOX_SCRIPTING_RESULTS_H_

#include <string_view>

#include "v8/include/v8-forward.h"
#include "v8/include/v8-local-handle.h"

namespace extensions {

// Firefox add-ons (dubna's webextensions/README.md): gives `values`, the
// results of the scripting, userScripts or tabs API's function `name` in
// `context`, if a Firefox add-on's, the form they have in Firefox:
//
// - scripting.executeScript() and userScripts.execute(): a frame's `error`
//   becomes the value that the script threw, from the {clone} or the
//   {name, message} that the browser passes on (firefox_scripting.h). A frame
//   without one has a `result`, which is undefined if the script gave none.
// - Those two and tabs.executeScript(): an object that a script gave is its
//   structured clone, such as a Map, where Chromium passes JSON.
//   tabs.executeScript() gives undefined for a script without a result.
// - scripting.getRegisteredContentScripts(): the keys of each script are in
//   Firefox's order. An add-on may compare scripts as JSON, and the browser's
//   values come with their keys sorted.
//
// firefox_schema_view.h's FilterResults() calls it.
void GiveFirefoxScriptingResults(v8::Local<v8::Context> context,
                                 std::string_view name,
                                 const v8::LocalVector<v8::Value>& values);

}  // namespace extensions

#endif  // EXTENSIONS_RENDERER_BINDINGS_FIREFOX_SCRIPTING_RESULTS_H_
