// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#ifndef EXTENSIONS_RENDERER_FIREFOX_VIEWS_H_
#define EXTENSIONS_RENDERER_FIREFOX_VIEWS_H_

#include <limits>
#include <vector>

#include "extensions/common/extension.h"
#include "extensions/common/extension_id.h"
#include "extensions/common/firefox_add_on.h"
#include "extensions/common/mojom/view_type.mojom.h"
#include "extensions/renderer/bindings/firefox_schema_view.h"
#include "extensions/renderer/renderer_extension_registry.h"
#include "v8/include/v8-forward.h"

namespace content {
class RenderFrame;
}  // namespace content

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

// Whether a page of the extension `extension_id` with the type `type` matches
// the filter `filter`. Firefox's type for an options page that is embedded in
// the add-ons manager is "tab". Chromium has no filter that finds it.
inline bool MatchesViewType(mojom::ViewType type,
                            mojom::ViewType filter,
                            const ExtensionId& extension_id) {
  if (type == mojom::ViewType::kExtensionGuest &&
      filter == mojom::ViewType::kTabContents) {
    const Extension* const extension =
        RendererExtensionRegistry::Get()->GetByID(extension_id);
    return extension && IsFirefoxAddOn(*extension);
  }
  return type == filter;
}

// The place of a new page among the pages of getViews(), which Firefox lists in
// the order in which they opened. Chromium's order is random.
int NextFirefoxViewOrder();

// Whether `context` is of a popup or sidebar in a private window
// (extensions/browser/firefox_private_page.h).
bool IsFirefoxPrivatePage(v8::Local<v8::Context> context);

// Makes `views`, the pages that getViews() found for `context`, Firefox's list,
// when that is a Firefox add-on's: a private page and a normal one don't see
// each other, and the pages are in Firefox's order.
void ArrangeFirefoxViews(v8::Local<v8::Context> context,
                         std::vector<content::RenderFrame*>& views);

}  // namespace extensions

#endif  // EXTENSIONS_RENDERER_FIREFOX_VIEWS_H_
