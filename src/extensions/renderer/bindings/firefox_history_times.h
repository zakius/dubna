// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#ifndef EXTENSIONS_RENDERER_BINDINGS_FIREFOX_HISTORY_TIMES_H_
#define EXTENSIONS_RENDERER_BINDINGS_FIREFOX_HISTORY_TIMES_H_

#include <string_view>

#include "v8/include/v8-forward.h"
#include "v8/include/v8-local-handle.h"

namespace extensions {

// Firefox add-ons (dubna's webextensions/README.md): the times that
// history.search(), deleteRange() and addUrl() take (startTime, endTime and
// visitTime) are a Date, milliseconds since the epoch as a number or a string,
// or an ISO string in Firefox. Chromium's schema takes the number only.
//
// When `method` ("history.search") in `context`, a Firefox add-on's, is one of
// the three, this puts a copy of its details, with those times as numbers, in
// `arguments`. The schema refuses a value that is no time.
void NormalizeFirefoxHistoryTimes(v8::Local<v8::Context> context,
                                  std::string_view method,
                                  v8::LocalVector<v8::Value>& arguments);

}  // namespace extensions

#endif  // EXTENSIONS_RENDERER_BINDINGS_FIREFOX_HISTORY_TIMES_H_
