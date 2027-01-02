// Copyright 2027 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#include "third_party/blink/renderer/core/frame/firefox_source_world.h"

#include "third_party/blink/renderer/core/execution_context/execution_context.h"
#include "third_party/blink/renderer/core/frame/firefox_own_file.h"
#include "third_party/blink/renderer/core/html/forms/html_input_element.h"
#include "third_party/blink/renderer/core/html/html_frame_element_base.h"
#include "third_party/blink/renderer/core/html/html_image_element.h"
#include "third_party/blink/renderer/core/html/html_link_element.h"
#include "third_party/blink/renderer/core/html/html_script_element.h"
#include "third_party/blink/renderer/core/html/html_source_element.h"
#include "third_party/blink/renderer/core/html/media/html_media_element.h"
#include "third_party/blink/renderer/core/html_names.h"
#include "third_party/blink/renderer/platform/bindings/dom_wrapper_world.h"
#include "third_party/blink/renderer/platform/heap/collection_support/heap_hash_map.h"
#include "third_party/blink/renderer/platform/heap/persistent.h"
#include "third_party/blink/renderer/platform/weborigin/kurl.h"
#include "third_party/blink/renderer/platform/wtf/std_lib_extras.h"
#include "third_party/blink/renderer/platform/wtf/text/string_hash.h"

namespace blink {

namespace {

// Only elements that a Firefox content script wrote.
using Writers =
    GCedHeapHashMap<WeakMember<const Element>, Member<const DOMWrapperWorld>>;

// Of a `src`, a link's `href` or the text of a <style>. No element has two of
// them.
Writers& GetWriters() {
  DEFINE_STATIC_LOCAL(Persistent<Writers>, writers,
                      (MakeGarbageCollected<Writers>()));
  return *writers;
}

Writers& GetSrcsetWriters() {
  DEFINE_STATIC_LOCAL(Persistent<Writers>, writers,
                      (MakeGarbageCollected<Writers>()));
  return *writers;
}

const DOMWrapperWorld* FindWriter(const Writers& writers,
                                  const Element& element) {
  const auto it = writers.find(&element);
  return it == writers.end() ? nullptr : it->value.Get();
}

const DOMWrapperWorld* WorldOf(const DOMWrapperWorld* writer,
                               const Element& element,
                               const DOMWrapperWorld* current) {
  const ExecutionContext* context = element.GetExecutionContext();
  return writer || (context && IsFirefoxContentScript(*context, current))
             ? writer
             : current;
}

// Firefox takes a <track>'s, an <embed>'s and a video's poster as the page's.
bool HasFirefoxSource(const Element& element) {
  return IsA<HTMLImageElement>(element) || IsA<HTMLSourceElement>(element) ||
         IsA<HTMLInputElement>(element) || IsA<HTMLMediaElement>(element) ||
         IsA<HTMLScriptElement>(element) || IsA<HTMLLinkElement>(element) ||
         IsA<HTMLFrameElementBase>(element);
}

using MediaWorlds = GCedHeapHashMap<String, Member<const DOMWrapperWorld>>;
using ContextMedia =
    GCedHeapHashMap<WeakMember<const ExecutionContext>, Member<MediaWorlds>>;

ContextMedia& GetContextMedia() {
  DEFINE_STATIC_LOCAL(Persistent<ContextMedia>, media,
                      (MakeGarbageCollected<ContextMedia>()));
  return *media;
}

const Node* g_style_text_node = nullptr;

void SetWriter(Writers& writers,
               const Element& element,
               const DOMWrapperWorld* world) {
  if (world) {
    writers.Set(&element, world);
  } else {
    writers.erase(&element);
  }
}

}  // namespace

const DOMWrapperWorld* FirefoxCurrentWorld(const ExecutionContext* context) {
  const DOMWrapperWorld* world = context ? context->GetCurrentWorld() : nullptr;
  return world && IsFirefoxContentScript(*context, world) ? world : nullptr;
}

void SetFirefoxSource(const Element& element,
                      const Element::AttributeModificationParams& params) {
  if (params.name != html_names::kSrcAttr &&
      params.name != html_names::kSrcsetAttr &&
      (params.name != html_names::kHrefAttr ||
       !IsA<HTMLLinkElement>(element))) {
    return;
  }
  if (params.reason ==
      Element::AttributeModificationReason::kByMoveToNewDocument) {
    return;
  }
  const DOMWrapperWorld* world =
      params.reason == Element::AttributeModificationReason::kDirectly
          ? FirefoxCurrentWorld(element.GetExecutionContext())
          : nullptr;
  SetWriter(
      params.name == html_names::kSrcsetAttr ? GetSrcsetWriters()
                                             : GetWriters(),
      element,
      world && HasFirefoxSource(element) && KURL(params.new_value).IsValid()
          ? world
          : nullptr);
}

FirefoxStyleTextScope::FirefoxStyleTextScope(const Node& node)
    : previous_(g_style_text_node) {
  g_style_text_node = &node;
}

FirefoxStyleTextScope::~FirefoxStyleTextScope() {
  g_style_text_node = previous_;
}

void SetFirefoxStyleText(const Element& style) {
  SetWriter(GetWriters(), style,
            g_style_text_node == &style
                ? FirefoxCurrentWorld(style.GetExecutionContext())
                : nullptr);
}

const DOMWrapperWorld* FirefoxSourceWriter(const Element& element) {
  return FindWriter(GetWriters(), element);
}

const DOMWrapperWorld* FirefoxSourceWorld(const Element& element,
                                          const DOMWrapperWorld* current) {
  return WorldOf(FirefoxSourceWriter(element), element, current);
}

const DOMWrapperWorld* FirefoxSrcsetWorld(const Element& element,
                                          const DOMWrapperWorld* current) {
  return WorldOf(FindWriter(GetSrcsetWriters(), element), element, current);
}

void AllowFirefoxMedia(const ExecutionContext& context,
                       const KURL& url,
                       const DOMWrapperWorld* world) {
  auto media = GetContextMedia().insert(&context, nullptr);
  if (media.is_new_entry) {
    media.stored_value->value = MakeGarbageCollected<MediaWorlds>();
  }
  media.stored_value->value->Set(url.GetString(), world);
}

const DOMWrapperWorld* FirefoxMediaWorld(const ExecutionContext& context,
                                         const KURL& url) {
  const auto media = GetContextMedia().find(&context);
  if (media == GetContextMedia().end()) {
    return nullptr;
  }
  const auto it = media->value->find(url.GetString());
  return it == media->value->end() ? nullptr : it->value.Get();
}

}  // namespace blink
