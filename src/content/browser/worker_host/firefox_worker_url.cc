// Copyright 2027 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#include "content/public/browser/firefox_worker_url.h"

#include "content/public/browser/browser_thread.h"

namespace content {

namespace {

const GURL* g_worker_url = nullptr;

}  // namespace

ScopedFirefoxWorkerUrl::ScopedFirefoxWorkerUrl(const GURL& url)
    : resetter_(&g_worker_url, &url) {
  CHECK_CURRENTLY_ON(BrowserThread::UI);
}

ScopedFirefoxWorkerUrl::~ScopedFirefoxWorkerUrl() = default;

GURL CurrentFirefoxWorkerUrl() {
  if (!g_worker_url || g_worker_url->SchemeIsLocal()) {
    return GURL();
  }
  return g_worker_url->GetWithoutRef();
}

}  // namespace content
