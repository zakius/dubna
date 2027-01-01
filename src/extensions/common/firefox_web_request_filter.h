// Copyright 2027 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#ifndef EXTENSIONS_COMMON_FIREFOX_WEB_REQUEST_FILTER_H_
#define EXTENSIONS_COMMON_FIREFOX_WEB_REQUEST_FILTER_H_

class GURL;

namespace extensions {

class URLPatternSet;

// Firefox add-ons (dubna's webextensions/README.md): whether a webRequest
// listener whose filter has `urls` may see a request to `url`. In Firefox
// <all_urls> has no extension's files: only a moz-extension: pattern has them.
// NoScript answers its requests only after it has loaded all of its own
// scripts.
bool MayMatchFirefoxFilter(const URLPatternSet& urls, const GURL& url);

}  // namespace extensions

#endif  // EXTENSIONS_COMMON_FIREFOX_WEB_REQUEST_FILTER_H_
