// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#ifndef CHROME_BROWSER_EXTENSIONS_API_DOWNLOADS_FIREFOX_DOWNLOAD_QUERY_H_
#define CHROME_BROWSER_EXTENSIONS_API_DOWNLOADS_FIREFOX_DOWNLOAD_QUERY_H_

#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "base/functional/function_ref.h"
#include "base/values.h"
#include "chrome/browser/download/download_query.h"
#include "chrome/common/extensions/api/downloads.h"

namespace content {
class BrowserContext;
}

namespace download {
class DownloadItem;
}

namespace extensions {

class Extension;

// Firefox add-ons (dubna's webextensions/README.md): a query of
// downloads.search() or erase() as Firefox reads it (ext-downloads.js), where
// Chromium reads it otherwise:
// - Firefox's values of a download's state (firefox_download_state.h).
// - `query`: a term with a "-" leaves out what has the rest of it. A term is
//   looked for in the URL and the filename.
// - `url`, `filename`, `urlRegex` and `filenameRegex` ignore case.
// - `cookieStoreId` finds the downloads of a store (firefox_download_store.h).
// - `startedBefore`, `startedAfter`, `endedBefore` and `endedAfter` include a
//   download of that very millisecond. The renderer makes each of Firefox's
//   forms of a time an ISO string (firefox_download_times.h).
// - `orderBy` takes every property of a DownloadItem, and `limit` has no
//   bounds of its own. Without `orderBy`, the oldest download comes first.
class FirefoxDownloadQuery {
 public:
  // Takes those fields out of `query` for a Firefox add-on. Null for other
  // extensions, whose query stays as it is.
  static std::unique_ptr<FirefoxDownloadQuery> Take(
      const Extension* extension,
      api::downloads::DownloadQuery& query);

  explicit FirefoxDownloadQuery(api::downloads::DownloadQuery& query);
  FirefoxDownloadQuery(const FirefoxDownloadQuery&) = delete;
  FirefoxDownloadQuery& operator=(const FirefoxDownloadQuery&) = delete;
  ~FirefoxDownloadQuery();

  // The filter of the fields taken.
  DownloadQuery::FilterCallback Filter() const;

  // Sorts `downloads` by the query's orderBy and cuts them to its limit.
  // `to_json` makes Chromium's DownloadItem of a download.
  void OrderAndLimit(
      base::FunctionRef<base::DictValue(download::DownloadItem*,
                                        content::BrowserContext*)> to_json,
      DownloadQuery::DownloadVector& downloads) const;

 private:
  api::downloads::DownloadQuery taken_;
  // The fields of `taken_` that FirefoxDownloadState() has.
  base::DictValue state_;
};

}  // namespace extensions

#endif  // CHROME_BROWSER_EXTENSIONS_API_DOWNLOADS_FIREFOX_DOWNLOAD_QUERY_H_
