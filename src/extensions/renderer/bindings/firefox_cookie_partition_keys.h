// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#ifndef EXTENSIONS_RENDERER_BINDINGS_FIREFOX_COOKIE_PARTITION_KEYS_H_
#define EXTENSIONS_RENDERER_BINDINGS_FIREFOX_COOKIE_PARTITION_KEYS_H_

#include <string_view>

#include "v8/include/v8-forward.h"
#include "v8/include/v8-local-handle.h"

namespace extensions {

// Firefox add-ons (dubna's webextensions/README.md): puts the keys of each
// cookie's partitionKey in Firefox's order, topLevelSite first, in `values`,
// the results of the function `name` ("cookies.getAll") or the arguments of
// the event `name` in `context`, if a Firefox add-on's. An add-on may compare
// two keys as JSON, and the browser's values come with their keys sorted.
// firefox_schema_view.h's FilterResults() calls it.
void OrderFirefoxPartitionKeys(v8::Local<v8::Context> context,
                               std::string_view name,
                               const v8::LocalVector<v8::Value>& values);

}  // namespace extensions

#endif  // EXTENSIONS_RENDERER_BINDINGS_FIREFOX_COOKIE_PARTITION_KEYS_H_
