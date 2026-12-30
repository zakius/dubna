// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#ifndef URL_FIREFOX_URL_H_
#define URL_FIREFOX_URL_H_

#include "base/component_export.h"
#include "url/gurl.h"

namespace url {

// The scheme that a Firefox add-on's getURL() writes. Nothing loads or commits
// from it: a request that names it is resolved to the add-on's real address,
// chrome-extension://<ID>/, before any permission check, so the checks see the
// address they were written for.
inline constexpr char kFirefoxAddOnScheme[] = "moz-extension";

// The real address of moz-extension://<ID> and of what is below it; every
// other address, such as one with a port, credentials or a longer host, comes
// back as it is.
//
// This depends on the address alone. It must not ask whether that add-on is
// installed: a web page could tell the answer from the difference.
COMPONENT_EXPORT(URL) GURL ResolveFirefoxURL(const GURL& url);

}  // namespace url

#endif  // URL_FIREFOX_URL_H_
