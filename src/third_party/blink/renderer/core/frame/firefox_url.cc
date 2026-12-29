// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#include "third_party/blink/renderer/core/frame/firefox_url.h"

#include "third_party/blink/public/platform/web_string.h"
#include "third_party/blink/public/web/web_firefox_url.h"
#include "third_party/blink/renderer/core/dom/document.h"
#include "third_party/blink/renderer/core/frame/local_dom_window.h"
#include "third_party/blink/renderer/platform/bindings/script_state.h"
#include "third_party/blink/renderer/platform/bindings/v8_per_context_data.h"
#include "third_party/blink/renderer/platform/heap/garbage_collected.h"
#include "third_party/blink/renderer/platform/weborigin/security_origin.h"
#include "third_party/blink/renderer/platform/wtf/text/strcat.h"

namespace blink {
namespace {

const char kFirefoxURLKey[] = "FirefoxURL";

class FirefoxURL final : public GarbageCollected<FirefoxURL>,
                         public V8PerContextData::Data {
 public:
  explicit FirefoxURL(const String& id)
      : real(StrCat({"chrome-extension://", id})),
        visible(StrCat({"moz-extension://", id})) {}

  const String real;
  const String visible;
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

}  // namespace

void SetFirefoxURLContext(v8::Local<v8::Context> context, const WebString& id) {
  auto* state = ScriptState::MaybeFrom(v8::Isolate::GetCurrent(), context);
  if (state && state->PerContextData() &&
      !state->PerContextData()->GetData(kFirefoxURLKey)) {
    state->PerContextData()->AddData(kFirefoxURLKey,
                                     MakeGarbageCollected<FirefoxURL>(id));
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

String FirefoxStyleURL(const String& url,
                       const String& injected_by,
                       const Document* document) {
  // insertCSS and manifest sheets have no JS caller. The injector supplies
  // its ID on this sheet only, never on a document shared with the web.
  if (!injected_by.empty()) {
    if (url.starts_with("blob:")) {
      return StrCat({"blob:", FirefoxStyleURL(url.substr(5), injected_by, document)});
    }
    return Translate(url, StrCat({"moz-extension://", injected_by}),
                     StrCat({"chrome-extension://", injected_by}));
  }
  // An add-on page can load a stylesheet without any script on the stack.
  // Use its own parser's world, never a stylesheet's (spoofable) base URL.
  if (document && document->domWindow() &&
      document->domWindow()->GetSecurityOrigin()->Protocol() == "chrome-extension") {
    return document->CompleteURL(url).GetString();
  }
  return FirefoxURLForLoad(url);
}

}  // namespace blink
