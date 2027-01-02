// Copyright 2027 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#ifndef CONTENT_PUBLIC_BROWSER_FIREFOX_WORKER_URL_H_
#define CONTENT_PUBLIC_BROWSER_FIREFOX_WORKER_URL_H_

#include "base/auto_reset.h"
#include "content/common/content_export.h"
#include "url/gurl.h"

namespace content {

// Firefox add-ons (dubna's webextensions/README.md): while this lives, the
// URLLoaderFactory that the browser makes is for the requests of the worker
// whose script is `url`. ContentBrowserClient::WillCreateURLLoaderFactory()
// says only which process and origin they come from, and Firefox's webRequest
// gives the script's address. For the UI thread.
class ScopedFirefoxWorkerUrl {
 public:
  explicit ScopedFirefoxWorkerUrl(const GURL& url);
  ~ScopedFirefoxWorkerUrl();

 private:
  const base::AutoReset<const GURL*> resetter_;
};

// The script of the worker that the factory is for. Empty for any other
// factory, and for a script without an address of its own (blob: and data:),
// whose requests Firefox counts as those of the page that made it.
CONTENT_EXPORT GURL CurrentFirefoxWorkerUrl();

}  // namespace content

#endif  // CONTENT_PUBLIC_BROWSER_FIREFOX_WORKER_URL_H_
