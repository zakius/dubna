// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#ifndef THIRD_PARTY_BLINK_RENDERER_CORE_FRAME_FIREFOX_URL_H_
#define THIRD_PARTY_BLINK_RENDERER_CORE_FRAME_FIREFOX_URL_H_

#include <atomic>

#include "third_party/blink/renderer/core/core_export.h"
#include "third_party/blink/renderer/platform/wtf/allocator/allocator.h"
#include "third_party/blink/renderer/platform/wtf/text/atomic_string.h"
#include "third_party/blink/renderer/platform/wtf/text/wtf_string.h"

namespace blink {
class Attribute;
class ContainerNode;
class Document;
class Element;
class KURL;

// Whether this process ever had an add-on's script context. Most processes have
// none, and the functions that hot DOM and CSS paths call ask this first. So a
// page can measure that some Firefox add-on runs a script in its process, but
// not which one; that is accepted, since such a script is easy to notice anyway.
CORE_EXPORT extern std::atomic_bool g_firefox_urls;
inline bool HasFirefoxURLs() {
  return g_firefox_urls.load(std::memory_order_relaxed);
}

// Translate only where an add-on's own script hands a string over or gets one
// back: these read the calling world, so they belong in functions that script
// calls. Parsing, serialization, style recalculation and caches run in
// whichever world happens to force them, and what they store is shared with
// the page: a page could tell from it that an add-on is installed.
// SecurityOrigin, permission checks, network requests and cache keys always
// hold Chromium's real scheme. An address in the shown scheme that got past
// these functions, such as a web page's own, is resolved where its load starts:
// url/firefox_url.h.
CORE_EXPORT String FirefoxURLForScript(const String& url);
CORE_EXPORT String FirefoxURLForLoad(const String& url);
String FirefoxPostMessageTarget(const String& origin);

// The address that a response came from. A web page asked for an add-on's file
// at the address the add-on gave out, which may have been a server's redirect,
// and finds that address here, as in Firefox. A page that has the response
// knows that the add-on is installed.
CORE_EXPORT String FirefoxResponseURLForScript(const KURL& url);

// The same for text that holds URLs, such as CSS or a srcset.
CORE_EXPORT String TranslateFirefoxTextForScript(const String& text);
CORE_EXPORT String TranslateFirefoxTextForLoad(const String& text);
inline String FirefoxTextForScript(const String& text) {
  return HasFirefoxURLs() ? TranslateFirefoxTextForScript(text) : text;
}
inline String FirefoxTextForLoad(const String& text) {
  return HasFirefoxURLs() ? TranslateFirefoxTextForLoad(text) : text;
}
// For CSS the browser injects for an add-on, without a script.
String FirefoxTextForLoad(const String& text, const String& add_on);

// An attribute's value, translated as a URL or as text by its name.
AtomicString FirefoxAttributeForScript(const Element&, const Attribute&);
AtomicString FirefoxAttributeForLoad(const Element&, const Attribute&);

// Resolves the add-on's own address in one of its own documents, where markup
// and style sheets have no calling script. Other documents get `url` back.
String FirefoxURLForDocument(const Document&, const String& url);

// A <style> element's text stays as it was written. The add-on whose script
// wrote it is kept beside the element until the sheet is parsed.
void FirefoxStyleWritten(Element& style);
String FirefoxStyleText(const Element& style, const String& text);

// A cloned <style> keeps its original's writer, whoever clones it.
class FirefoxStyleClone {
  STACK_ALLOCATED();

 public:
  FirefoxStyleClone(const ContainerNode& from, ContainerNode& to);
  ~FirefoxStyleClone();

 private:
  const ContainerNode* const previous_;
};

}  // namespace blink

#endif  // THIRD_PARTY_BLINK_RENDERER_CORE_FRAME_FIREFOX_URL_H_
