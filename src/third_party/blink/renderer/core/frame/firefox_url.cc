// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#include "third_party/blink/renderer/core/frame/firefox_url.h"

#include "third_party/blink/public/platform/web_string.h"
#include "third_party/blink/public/web/web_firefox_url.h"
#include "third_party/blink/renderer/core/dom/document.h"
#include "third_party/blink/renderer/core/execution_context/execution_context.h"
#include "third_party/blink/renderer/core/frame/local_dom_window.h"
#include "third_party/blink/renderer/platform/bindings/dom_wrapper_world.h"
#include "third_party/blink/renderer/platform/bindings/script_state.h"
#include "third_party/blink/renderer/platform/bindings/v8_per_context_data.h"
#include "third_party/blink/renderer/platform/heap/garbage_collected.h"
#include "third_party/blink/renderer/platform/loader/fetch/resource_fetcher.h"
#include "third_party/blink/renderer/platform/weborigin/firefox_add_ons.h"
#include "third_party/blink/renderer/platform/weborigin/kurl.h"
#include "third_party/blink/renderer/platform/weborigin/security_origin.h"
#include "third_party/blink/renderer/platform/wtf/text/strcat.h"
#include "third_party/blink/renderer/platform/wtf/text/string_builder.h"

namespace blink {
namespace {

const char kFirefoxURLKey[] = "FirefoxURL";

class FirefoxURL final : public GarbageCollected<FirefoxURL>,
                         public V8PerContextData::Data {
 public:
  FirefoxURL(const String& id, bool own)
      : real(StrCat({"chrome-extension://", id})),
        visible(StrCat({"moz-extension://", id})),
        own(own) {}

  const String real;
  const String visible;
  // Whether this is the add-on's own page or worker, not a content script.
  const bool own;
};

FirefoxURL* CurrentAddOn(bool incumbent = false) {
  auto* isolate = v8::Isolate::TryGetCurrent();
  if (!isolate || !isolate->InContext()) {
    return nullptr;
  }
  v8::HandleScope scope(isolate);
  auto context = incumbent ? isolate->GetIncumbentContext() : isolate->GetCurrentContext();
  if (context.IsEmpty()) {
    return nullptr;
  }
  auto* state = ScriptState::MaybeFrom(isolate, context);
  if (!state || !state->PerContextData()) {
    return nullptr;
  }
  return static_cast<FirefoxURL*>(state->PerContextData()->GetData(kFirefoxURLKey));
}

// Whether a page or its worker calls: neither an extension's content script nor
// an extension's own page.
bool IsWebPageScript() {
  auto* isolate = v8::Isolate::TryGetCurrent();
  if (!isolate || !isolate->InContext()) {
    return false;
  }
  v8::HandleScope scope(isolate);
  auto* state = ScriptState::MaybeFrom(isolate, isolate->GetCurrentContext());
  const auto* context = state ? ExecutionContext::From(state) : nullptr;
  return context && !state->World().IsIsolatedWorld() &&
         context->GetSecurityOrigin()->Protocol() != "chrome-extension";
}

// Accept only an exact origin or a path below it. A port, credentials,
// backslash or a longer host must never turn into an extension URL.
String Translate(const String& url, const String& from, const String& to) {
  if (url == from) {
    return to;
  }
  if (url.starts_with(from) && url[from.length()] == '/') {
    return StrCat({to, StringView(url, from.length())});
  }
  return url;
}

// Translates every URL in `text` that Translate() would. A URL inside another
// one's query stays, as it does there.
String TranslateText(const String& text, const String& from, const String& to) {
  String::size_type found = text.find(from);
  if (found == String::npos) {
    return text;
  }
  const auto ends_url = [&](String::size_type i) {
    return i == text.length() || IsAsciiSpace(text[i]) || text[i] == '"' ||
           text[i] == '\'' || text[i] == '(' || text[i] == ')' || text[i] == ',';
  };
  StringBuilder result;
  String::size_type copied = 0;
  for (; found != String::npos; found = text.find(from, found + from.length())) {
    const String::size_type end = found + from.length();
    String::size_type start = found;
    if (start >= 5 && StringView(text, start - 5, 5) == "blob:") {
      start -= 5;
    }
    if ((start == 0 || ends_url(start - 1)) &&
        (ends_url(end) || text[end] == '/')) {
      result.Append(StringView(text, copied, found - copied));
      result.Append(to);
      copied = end;
    }
  }
  result.Append(StringView(text, copied));
  return result.ToString();
}

bool StartsWith(const String& url, const char* scheme) {
  return url.starts_with(scheme) ||
         (url.starts_with("blob:") && StringView(url, 5).starts_with(scheme));
}

}  // namespace

std::atomic_bool g_firefox_urls = false;

void AddFirefoxAddOn(const WebString& id, bool content_scripts_load_own_files) {
  RememberFirefoxAddOn(id, content_scripts_load_own_files);
}

void SetFirefoxURLContext(v8::Local<v8::Context> context, const WebString& id) {
  auto* state = ScriptState::MaybeFrom(v8::Isolate::GetCurrent(), context);
  if (state && state->PerContextData() &&
      !state->PerContextData()->GetData(kFirefoxURLKey)) {
    state->PerContextData()->AddData(kFirefoxURLKey,
                                     MakeGarbageCollected<FirefoxURL>(
                                         id, !state->World().IsIsolatedWorld()));
    g_firefox_urls = true;
  }
}

String FirefoxURLForScript(const String& url) {
  if (url.starts_with("blob:chrome-extension://")) {
    return StrCat({"blob:", FirefoxURLForScript(url.substr(5))});
  }
  if (url.starts_with("chrome-extension://")) {
    if (auto* addon = CurrentAddOn()) {
      return Translate(url, addon->real, addon->visible);
    }
  }
  return url;
}

String FirefoxURLForLoad(const String& url) {
  if (url.starts_with("blob:moz-extension://")) {
    return StrCat({"blob:", FirefoxURLForLoad(url.substr(5))});
  }
  if (url.starts_with("moz-extension://")) {
    if (auto* addon = CurrentAddOn()) {
      return Translate(url, addon->visible, addon->real);
    }
  }
  return url;
}

String FirefoxOwnURLForScript(const String& url) {
  if (url.starts_with("chrome-extension://") ||
      url.starts_with("blob:chrome-extension://")) {
    auto* addon = CurrentAddOn();
    return addon && addon->own ? FirefoxURLForScript(url) : url;
  }
  return url;
}

String FirefoxOwnURLForLoad(const String& url) {
  if (url.starts_with("moz-extension://") ||
      url.starts_with("blob:moz-extension://")) {
    auto* addon = CurrentAddOn();
    return addon && addon->own ? FirefoxURLForLoad(url) : url;
  }
  return url;
}

String FirefoxLoadedURLForScript(const String& url, const KURL& written) {
  return written.ProtocolIs("moz-extension") &&
                 ResolveFirefoxURL(written) == KURL(url)
             ? written.GetString()
             : FirefoxOwnURLForScript(url);
}

String TranslateFirefoxOwnTextForScript(const String& text) {
  if (text.contains("chrome-extension://")) {
    auto* addon = CurrentAddOn();
    if (addon && addon->own) {
      return TranslateText(text, addon->real, addon->visible);
    }
  }
  return text;
}

String FirefoxPostMessageTarget(const String& origin) {
  // postMessage belongs to the target window. Use the sending world,
  // just as DOMWindow::postMessage uses the incumbent window as source.
  if (origin.starts_with("moz-extension://")) {
    if (auto* addon = CurrentAddOn(/*incumbent=*/true)) {
      return Translate(origin, addon->visible, addon->real);
    }
  }
  return origin;
}

String FirefoxResponseURLForScript(const KURL& url) {
  if (!url.ProtocolIs("chrome-extension")) {
    return FirefoxURLForScript(url.GetString());
  }
  const String id = url.Host().ToString();
  if (IsFirefoxAddOn(id) && IsWebPageScript()) {
    return Translate(url.GetString(), StrCat({"chrome-extension://", id}),
                     StrCat({"moz-extension://", id}));
  }
  return FirefoxURLForScript(url.GetString());
}

KURL ResolveFirefoxURL(const KURL& url, ExecutionContext* context) {
  if (!url.ProtocolIs("moz-extension") || !context ||
      context->Fetcher()->Archive()) {
    return url;
  }
  return ResolveFirefoxURL(url, *context->GetSecurityOrigin());
}

String FirefoxURLForDocument(const Document& document, const String& url) {
  if (!StartsWith(url, "moz-extension://") || !document.domWindow()) {
    return url;
  }
  const auto* origin = document.domWindow()->GetSecurityOrigin();
  if (origin->Protocol() != "chrome-extension" ||
      !IsFirefoxAddOn(origin->Host())) {
    return url;
  }
  const bool blob = url.starts_with("blob:");
  const String translated = Translate(
      blob ? url.substr(5) : url, StrCat({"moz-extension://", origin->Host()}),
      StrCat({"chrome-extension://", origin->Host()}));
  return blob ? StrCat({"blob:", translated}) : translated;
}

}  // namespace blink
