// Copyright 2027 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#ifndef THIRD_PARTY_BLINK_RENDERER_CORE_FRAME_FIREFOX_SOURCE_WORLD_H_
#define THIRD_PARTY_BLINK_RENDERER_CORE_FRAME_FIREFOX_SOURCE_WORLD_H_

#include "third_party/blink/renderer/core/core_export.h"
#include "third_party/blink/renderer/core/dom/element.h"
#include "third_party/blink/renderer/platform/wtf/allocator/allocator.h"

namespace blink {

class CSSParserContext;
class DOMWrapperWorld;
class ExecutionContext;
class KURL;
struct FrameLoadRequest;

// Firefox add-ons (dubna's webextensions/README.md): whose load it is, the
// page's or a content script's. The page's CSP doesn't hold for a content
// script's. Chromium asks which script runs as the load starts. Firefox asks
// who wrote the address (its triggering principal), whoever then puts the
// element in the page:
// - An absolute `src`, `srcset` or link's `href` that the content script set is
//   the content script's. A relative one is the page's, since the page decides
//   where it leads (Firefox's nsContentUtils::GetAttrTriggeringPrincipal()).
// - The text of a <style> is the content script's when that set it through
//   textContent or innerHTML, until anyone changes the text another way.
// - What the content script wrote as HTML, or cloned, is the page's.

// The world of the Firefox content script that runs now, or null.
CORE_EXPORT const DOMWrapperWorld* FirefoxCurrentWorld(
    const ExecutionContext* context);

// The world of a load that the page wrote, where Chromium would take `current`,
// that of the script that runs. The same one unless that is a Firefox content
// script's.
CORE_EXPORT const DOMWrapperWorld* FirefoxPageWorld(
    const ExecutionContext* context,
    const DOMWrapperWorld* current);

// An attribute of `element` changes. Before the element acts on it.
CORE_EXPORT void SetFirefoxSource(
    const Element& element,
    const Element::AttributeModificationParams& params);

// While it exists, a script sets the whole text of `node`.
class CORE_EXPORT FirefoxStyleTextScope {
  STACK_ALLOCATED();

 public:
  explicit FirefoxStyleTextScope(const Node& node);
  FirefoxStyleTextScope(const FirefoxStyleTextScope&) = delete;
  FirefoxStyleTextScope& operator=(const FirefoxStyleTextScope&) = delete;
  ~FirefoxStyleTextScope();

 private:
  const Node* const previous_;
};

// While it exists, a copy of `text` goes into the copy of its parent, as with
// cloneNode().
class CORE_EXPORT FirefoxTextCopyScope {
  STACK_ALLOCATED();

 public:
  explicit FirefoxTextCopyScope(const Node& text);
  FirefoxTextCopyScope(const FirefoxTextCopyScope&) = delete;
  FirefoxTextCopyScope& operator=(const FirefoxTextCopyScope&) = delete;
  ~FirefoxTextCopyScope();

 private:
  const Node* const previous_;
};

// The text of `style`, a <style>, changed. Before its sheet is made.
CORE_EXPORT void SetFirefoxStyleText(
    const Element& style,
    const ContainerNode::ChildrenChange& change);

// Whether content scripts alone put the text in `style`, a <style>, in whatever
// way. A script's copy of a <style> is as the original. Unlike
// FirefoxSourceWriter() this grants nothing: Gecko's names work in it
// (firefox_style.h).
bool HasFirefoxScriptText(const Element& style);

// The world of the content script that wrote the `src`, `href` or text of
// `element`, or null when the page did.
CORE_EXPORT const DOMWrapperWorld* FirefoxSourceWriter(const Element& element);

// The world whose load of `element`'s address, or whose <style>, it is, where
// Chromium would take `current`, that of the script that runs. The same one
// unless a Firefox content script wrote it or runs.
CORE_EXPORT const DOMWrapperWorld* FirefoxSourceWorld(
    const Element& element,
    const DOMWrapperWorld* current);
// The same for its `srcset`.
CORE_EXPORT const DOMWrapperWorld* FirefoxSrcsetWorld(
    const Element& element,
    const DOMWrapperWorld* current);

// `context` is that of a sheet that CSS or a link of `writer`, a content
// script's world or null, loaded. What the sheet loads is the add-on's too when
// it is the add-on's file, and a web site's sheet has nothing of it (Firefox's
// sheet principals). The file's address gets the scheme that getURL() writes,
// for those who read one that the sheet has as a relative one.
CORE_EXPORT void SetFirefoxSheetWorld(CSSParserContext& context,
                                      const DOMWrapperWorld* writer);

// The same for what `owner`, an <iframe>, loads. A javascript: URL runs in the
// world that starts it, as in Chromium, and srcdoc's text is the page's.
CORE_EXPORT void SetFirefoxFrameWorld(const Element& owner,
                                      FrameLoadRequest& request);

// A media element loads its file later, and its player doesn't know the
// element. `world`, a content script's, may load `url` as media in `context`.
// The page still can't: its CSP refuses its own element before it has a player.
// A file of the add-on that isn't web accessible is refused to both.
CORE_EXPORT void AllowFirefoxMedia(const ExecutionContext& context,
                                   const KURL& url,
                                   const DOMWrapperWorld* world);
// It was redirected.
CORE_EXPORT void FollowFirefoxMedia(const ExecutionContext& context,
                                    const KURL& from,
                                    const KURL& to);
CORE_EXPORT const DOMWrapperWorld* FirefoxMediaWorld(
    const ExecutionContext& context,
    const KURL& url);

}  // namespace blink

#endif  // THIRD_PARTY_BLINK_RENDERER_CORE_FRAME_FIREFOX_SOURCE_WORLD_H_
