// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#ifndef EXTENSIONS_RENDERER_FIREFOX_VIEWS_H_
#define EXTENSIONS_RENDERER_FIREFOX_VIEWS_H_

#include <limits>

#include "extensions/renderer/bindings/firefox_schema_view.h"
#include "v8/include/v8-forward.h"

namespace extensions {

// Firefox add-ons (dubna's webextensions/README.md): in extension.getViews(),
// a windowId or tabId of -1 stands for the pages in no window or tab, such as
// the background page, as in Firefox. In Chromium it stands for every page.

// The ID that means "in no window or tab" in ExtensionFrameHelper's filters,
// where -1 is Chromium's.
inline constexpr int kFirefoxNoWindowOrTab = std::numeric_limits<int>::min();

// The filter for `id`, a windowId or tabId that `context` passed.
inline int FirefoxViewFilter(v8::Local<v8::Context> context, int id) {
  return id == -1 && firefox_schema_view::IsFirefoxContext(context)
             ? kFirefoxNoWindowOrTab
             : id;
}

// Whether a page in the window or tab `id`, -1 for none, matches `filter`.
inline bool MatchesFirefoxViewFilter(int id, int filter) {
  return id == (filter == kFirefoxNoWindowOrTab ? -1 : filter);
}

}  // namespace extensions

#endif  // EXTENSIONS_RENDERER_FIREFOX_VIEWS_H_
