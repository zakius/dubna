// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#ifndef CHROME_BROWSER_EXTENSIONS_API_SEARCH_FIREFOX_SEARCH_API_H_
#define CHROME_BROWSER_EXTENSIONS_API_SEARCH_FIREFOX_SEARCH_API_H_

#include <stddef.h>

#include <vector>

#include "base/task/cancelable_task_tracker.h"
#include "chrome/browser/extensions/api/search/search_api.h"
#include "chrome/common/extensions/api/search.h"
#include "components/favicon_base/favicon_types.h"
#include "extensions/browser/extension_function.h"

// Firefox add-ons (dubna's webextensions/README.md): the functions of Firefox's
// search API that Chromium lacks. The engines are those the user can pick as
// the default or search with from the address bar.
namespace extensions {

// Each engine's icon is a data: URL, as in Firefox, when the browser has it.
// Otherwise it is the icon's web address, where Firefox, which ships its
// engines' icons, has none.
class SearchGetFunction : public ExtensionFunction {
 public:
  DECLARE_EXTENSION_FUNCTION("search.get", UNKNOWN)
  SearchGetFunction();

 protected:
  ~SearchGetFunction() override;
  ResponseAction Run() override;

 private:
  void OnIcon(size_t index, const favicon_base::FaviconRawBitmapResult& icon);

  std::vector<api::search::SearchEngine> engines_;
  // The icons still to come.
  size_t left_ = 0;
  base::CancelableTaskTracker tracker_;
};

// search.query() with a named engine, and a new tab by default.
class SearchSearchFunction : public SearchQueryFunction {
 public:
  DECLARE_EXTENSION_FUNCTION("search.search", UNKNOWN)
  SearchSearchFunction() = default;

 protected:
  ~SearchSearchFunction() override = default;
  ResponseAction Run() override;
};

}  // namespace extensions

#endif  // CHROME_BROWSER_EXTENSIONS_API_SEARCH_FIREFOX_SEARCH_API_H_
