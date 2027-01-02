// Copyright 2027 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#include "third_party/blink/renderer/core/frame/firefox_source_world.h"

#include "third_party/blink/renderer/core/css/parser/css_parser_context.h"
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
#include "third_party/blink/renderer/core/loader/frame_load_request.h"
#include "third_party/blink/renderer/platform/bindings/dom_wrapper_world.h"
#include "third_party/blink/renderer/platform/heap/collection_support/heap_hash_map.h"
#include "third_party/blink/renderer/platform/heap/collection_support/heap_hash_set.h"
#include "third_party/blink/renderer/platform/heap/persistent.h"
#include "third_party/blink/renderer/platform/weborigin/firefox_add_ons.h"
#include "third_party/blink/renderer/platform/weborigin/kurl.h"
#include "third_party/blink/renderer/platform/weborigin/security_origin.h"
#include "third_party/blink/renderer/platform/wtf/std_lib_extras.h"
#include "third_party/blink/renderer/platform/wtf/text/string_hash.h"
#include "url/firefox_url.h"

namespace blink {

namespace {

// Only elements that a Firefox content script wrote.
using Writers =
    GCedHeapHashMap<WeakMember<const Element>, Member<const DOMWrapperWorld>>;

// Of a `src`, a link's `href` or the text of a <style>. No element loads two of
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

// The <style>s for HasFirefoxScriptText().
using Styles = GCedHeapHashSet<WeakMember<const Element>>;

Styles& GetScriptStyles() {
  DEFINE_STATIC_LOCAL(Persistent<Styles>, styles,
                      (MakeGarbageCollected<Styles>()));
  return *styles;
}

const DOMWrapperWorld* FindWriter(const Writers& writers,
                                  const Element& element) {
  const auto it = writers.find(&element);
  return it == writers.end() ? nullptr : it->value.Get();
}

const DOMWrapperWorld* WorldOf(const DOMWrapperWorld* writer,
                               const Element& element,
                               const DOMWrapperWorld* current) {
  return writer ? writer
                : FirefoxPageWorld(element.GetExecutionContext(), current);
}

// Where SetFirefoxSource() keeps the author of `element`'s attribute `name`, or
// null for one that is always the page's. Firefox takes a <track>'s, an
// <embed>'s and a module script's as that too.
Writers* WritersOf(const Element& element, const QualifiedName& name) {
  if (name == html_names::kSrcsetAttr) {
    return &GetSrcsetWriters();
  }
  const bool loads_it =
      name == html_names::kHrefAttr ? IsA<HTMLLinkElement>(element)
      : name == html_names::kSrcAttr
          ? IsA<HTMLImageElement>(element) || IsA<HTMLSourceElement>(element) ||
                IsA<HTMLInputElement>(element) ||
                IsA<HTMLMediaElement>(element) ||
                IsA<HTMLScriptElement>(element) ||
                IsA<HTMLFrameElementBase>(element)
          : false;
  return loads_it ? &GetWriters() : nullptr;
}

using MediaWorlds = GCedHeapHashMap<String, Member<const DOMWrapperWorld>>;
using ContextMedia =
    GCedHeapHashMap<WeakMember<const ExecutionContext>, Member<MediaWorlds>>;

ContextMedia& GetContextMedia() {
  DEFINE_STATIC_LOCAL(Persistent<ContextMedia>, media,
                      (MakeGarbageCollected<ContextMedia>()));
  return *media;
}

String MediaKey(const KURL& url) {
  KURL key(url);
  key.RemoveFragmentIdentifier();
  return key.GetString();
}

const Node* g_style_text_node = nullptr;
const Node* g_copied_text = nullptr;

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
  if (!context || !IsMainThread() ||
      !DOMWrapperWorld::NonMainWorldsExistInMainThread()) {
    return nullptr;
  }
  const DOMWrapperWorld* world = context->GetCurrentWorld();
  return IsFirefoxContentScript(*context, world) ? world : nullptr;
}

const DOMWrapperWorld* FirefoxPageWorld(const ExecutionContext* context,
                                        const DOMWrapperWorld* current) {
  return context && IsFirefoxContentScript(*context, current) ? nullptr
                                                              : current;
}

void SetFirefoxSource(const Element& element,
                      const Element::AttributeModificationParams& params) {
  Writers* const writers = WritersOf(element, params.name);
  if (!writers ||
      params.reason ==
          Element::AttributeModificationReason::kByMoveToNewDocument) {
    return;
  }
  const DOMWrapperWorld* world =
      params.reason == Element::AttributeModificationReason::kDirectly
          ? FirefoxCurrentWorld(element.GetExecutionContext())
          : nullptr;
  SetWriter(*writers, element,
            world && KURL(params.new_value).IsValid() ? world : nullptr);
}

FirefoxStyleTextScope::FirefoxStyleTextScope(const Node& node)
    : previous_(g_style_text_node) {
  g_style_text_node = &node;
}

FirefoxStyleTextScope::~FirefoxStyleTextScope() {
  g_style_text_node = previous_;
}

FirefoxTextCopyScope::FirefoxTextCopyScope(const Node& text)
    : previous_(g_copied_text) {
  g_copied_text = &text;
}

FirefoxTextCopyScope::~FirefoxTextCopyScope() {
  g_copied_text = previous_;
}

void SetFirefoxStyleText(const Element& style,
                         const ContainerNode::ChildrenChange& change) {
  const DOMWrapperWorld* world =
      FirefoxCurrentWorld(style.GetExecutionContext());
  const bool sets_all = g_style_text_node == &style;
  SetWriter(GetWriters(), style, sets_all ? world : nullptr);
  const Element* original =
      g_copied_text ? g_copied_text->parentElement() : nullptr;
  if (!world || (original && !HasFirefoxScriptText(*original))) {
    GetScriptStyles().erase(&style);
  } else if (sets_all || (change.IsChildInsertion() && style.HasOneChild())) {
    GetScriptStyles().insert(&style);
  }
}

bool HasFirefoxScriptText(const Element& style) {
  return GetScriptStyles().Contains(&style);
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

void SetFirefoxSheetWorld(CSSParserContext& context,
                          const DOMWrapperWorld* writer) {
  const ExecutionContext* execution_context = context.GetExecutionContext();
  if (!writer || !execution_context) {
    return;
  }
  KURL url = ResolveFirefoxURL(context.BaseURL());
  if (!writer
           ->IsolatedWorldSecurityOrigin(execution_context->GetAgentClusterID())
           ->IsSameOriginWith(SecurityOrigin::Create(url).get())) {
    return;
  }
  url.SetProtocol(url::kFirefoxAddOnScheme);
  context.SetFirefoxFile(writer, url);
}

void SetFirefoxFrameWorld(const Element& owner, FrameLoadRequest& request) {
  const KURL& url = request.GetResourceRequest().Url();
  if (url.ProtocolIsJavaScript()) {
    return;
  }
  request.SetJavascriptWorld(
      url.IsAboutSrcdocUrl()
          ? FirefoxPageWorld(owner.GetExecutionContext(),
                             request.JavascriptWorld())
          : FirefoxSourceWorld(owner, request.JavascriptWorld()));
}

void AllowFirefoxMedia(const ExecutionContext& context,
                       const KURL& url,
                       const DOMWrapperWorld* world) {
  auto media = GetContextMedia().insert(&context, nullptr);
  if (media.is_new_entry) {
    media.stored_value->value = MakeGarbageCollected<MediaWorlds>();
  }
  media.stored_value->value->Set(MediaKey(url), world);
}

void FollowFirefoxMedia(const ExecutionContext& context,
                        const KURL& from,
                        const KURL& to) {
  if (const DOMWrapperWorld* world = FirefoxMediaWorld(context, from)) {
    AllowFirefoxMedia(context, to, world);
  }
}

const DOMWrapperWorld* FirefoxMediaWorld(const ExecutionContext& context,
                                         const KURL& url) {
  const auto media = GetContextMedia().find(&context);
  if (media == GetContextMedia().end()) {
    return nullptr;
  }
  const auto it = media->value->find(MediaKey(url));
  return it == media->value->end() ? nullptr : it->value.Get();
}

}  // namespace blink
