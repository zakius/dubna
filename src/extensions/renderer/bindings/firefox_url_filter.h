// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#ifndef EXTENSIONS_RENDERER_BINDINGS_FIREFOX_URL_FILTER_H_
#define EXTENSIONS_RENDERER_BINDINGS_FIREFOX_URL_FILTER_H_

#include <string>
#include <string_view>

#include "v8/include/v8-forward.h"
#include "v8/include/v8-local-handle.h"

namespace extensions {

// Firefox add-ons (dubna's webextensions/README.md): the filter of
// webNavigation's events, { url: [...] }. Chromium's matches as Firefox's does,
// but for three things:
//
// - Firefox refuses an empty `url`. In Chromium it matches nothing.
// - Firefox puts a dot before the host that `hostContains` looks in, so
//   ".example" also finds the host example.net. Chromium puts it there for
//   hostSuffix and hostEquals only.
// - The new tab page is about:newtab (firefox_urls.cc).
//
// Returns the filter for a listener of `event_name`
// ("webNavigation.onCommitted") in `context`: for a Firefox add-on, a copy of
// `filter` that also finds those, otherwise `filter`. For a filter that
// Firefox refuses, sets `error` to its error.
v8::Local<v8::Object> AdaptFirefoxUrlFilter(v8::Local<v8::Context> context,
                                            std::string_view event_name,
                                            v8::Local<v8::Object> filter,
                                            std::string* error);

}  // namespace extensions

#endif  // EXTENSIONS_RENDERER_BINDINGS_FIREFOX_URL_FILTER_H_
