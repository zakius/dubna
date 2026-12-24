// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#ifndef EXTENSIONS_RENDERER_BINDINGS_FIREFOX_DOWNLOAD_TIMES_H_
#define EXTENSIONS_RENDERER_BINDINGS_FIREFOX_DOWNLOAD_TIMES_H_

#include <string>
#include <string_view>

#include "v8/include/v8-forward.h"
#include "v8/include/v8-local-handle.h"

namespace extensions {

// The Date of the string `text`: milliseconds, or an ISO string with a date
// at least. Empty when it is neither.
v8::Local<v8::Date> ParseFirefoxTime(v8::Local<v8::Context> context,
                                     const std::string& text);

// Firefox add-ons (dubna's webextensions/README.md): the times of a
// downloads.search() or erase() query (startedBefore, startedAfter,
// endedBefore and endedAfter) are a Date, milliseconds since the epoch as a
// number or a string, or an ISO string in Firefox. Chromium's schema takes
// strings, which its browser side compares as ISO strings.
//
// When `method` ("downloads.search") in `context`, a Firefox add-on's, is one
// of the two, this puts a copy of the query, with each of those times in
// Date.toISOString()'s form, in `arguments`. A string that is no time gives
// Firefox's error for the call, which is returned; otherwise that is empty.
// The schema refuses values of other types.
std::string NormalizeFirefoxDownloadTimes(
    v8::Local<v8::Context> context,
    std::string_view method,
    v8::LocalVector<v8::Value>& arguments);

}  // namespace extensions

#endif  // EXTENSIONS_RENDERER_BINDINGS_FIREFOX_DOWNLOAD_TIMES_H_
