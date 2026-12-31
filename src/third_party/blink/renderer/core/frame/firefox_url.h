// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#ifndef THIRD_PARTY_BLINK_RENDERER_CORE_FRAME_FIREFOX_URL_H_
#define THIRD_PARTY_BLINK_RENDERER_CORE_FRAME_FIREFOX_URL_H_

#include <atomic>

#include "third_party/blink/renderer/core/core_export.h"
#include "third_party/blink/renderer/platform/wtf/text/wtf_string.h"

namespace blink {
class Document;
class ExecutionContext;
class KURL;

// Whether this process ever had an add-on's script context. Most processes have
// none, and the functions that hot CSS paths call ask this first. So a
// page can measure that some Firefox add-on runs a script in its process, but
// not which one; that is accepted, since such a script is easy to notice anyway.
CORE_EXPORT extern std::atomic_bool g_firefox_urls;
inline bool HasFirefoxURLs() {
  return g_firefox_urls.load(std::memory_order_relaxed);
}

// What a script writes into a web page's DOM, HTML or CSS stays as it wrote it,
// for every reader, as in Firefox: the page shares it, and could tell from any change that
// an add-on is installed. An address in the shown scheme is resolved where its
// load starts: url/firefox_url.h.
//
// These two translate what the browser itself builds, such as location and
// error stacks, and the arguments of APIs that keep nothing in the page, such
// as fetch(). They read the calling world, so they belong in functions that
// script calls. SecurityOrigin, permission checks, network requests and cache
// keys always hold Chromium's real scheme.
CORE_EXPORT String FirefoxURLForScript(const String& url);
CORE_EXPORT String FirefoxURLForLoad(const String& url);
String FirefoxPostMessageTarget(const String& origin);

// The address that a response came from. A web page asked for an add-on's file
// at the address the add-on gave out, which may have been a server's redirect,
// and finds that address here, as in Firefox. A page that has the response
// knows that the add-on is installed.
CORE_EXPORT String FirefoxResponseURLForScript(const KURL& url);

// For an address that the browser resolved from what a document holds, such as
// a link's href or an image in a computed style. Only the add-on's own page or
// worker reads its real address as the shown one there. In a web page a content
// script reads what the page reads: writing it back must change nothing.
CORE_EXPORT String FirefoxOwnURLForScript(const String& url);
// The way back, for the URL API: in a web page it keeps the scheme that it was
// given, since a content script may write the result back into the page.
CORE_EXPORT String FirefoxOwnURLForLoad(const String& url);
// The same for the address of an image or a style sheet that loaded. The load
// resolved the shown scheme, so this gives `written`, what the document holds,
// where that is the address of what loaded.
String FirefoxLoadedURLForScript(const String& url, const KURL& written);
// The same for text that holds URLs, such as a computed style.
CORE_EXPORT String TranslateFirefoxOwnTextForScript(const String& text);
inline String FirefoxOwnTextForScript(const String& text) {
  return HasFirefoxURLs() ? TranslateFirefoxOwnTextForScript(text) : text;
}

// The address that a load of `url` in `context` gets (url/firefox_url.h), for
// what is decided before the load. A detached document has no context and loads
// nothing. A saved page's archive has its files at the addresses as written.
KURL ResolveFirefoxURL(const KURL& url, ExecutionContext* context);

// Resolves the add-on's own address in one of its own documents, where markup
// and style sheets have no calling script. Other documents get `url` back.
String FirefoxURLForDocument(const Document&, const String& url);

}  // namespace blink

#endif  // THIRD_PARTY_BLINK_RENDERER_CORE_FRAME_FIREFOX_URL_H_
