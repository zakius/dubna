// Copyright 2027 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#include "third_party/blink/renderer/platform/loader/fetch/firefox_resource_timing.h"

#include <atomic>
#include <utility>

#include "third_party/blink/public/platform/web_firefox_resource_timing.h"
#include "third_party/blink/renderer/platform/weborigin/kurl.h"
#include "third_party/blink/renderer/platform/wtf/wtf.h"
#include "v8/include/v8-context.h"
#include "v8/include/v8-isolate.h"
#include "v8/include/v8-local-handle.h"

namespace blink {

namespace {

// Workers read it too.
std::atomic<bool (*)(v8::Local<v8::Context>, const WebURL&)> g_may_read{
    nullptr};

bool MayRead(const String& url) {
  v8::Isolate* isolate =
      IsMainThread() ? v8::Isolate::TryGetCurrent() : nullptr;
  // No reader when another process sent the details unasked.
  auto* const may_read = g_may_read.load();
  if (!isolate || !isolate->InContext() || !may_read) {
    return false;
  }
  v8::HandleScope scope(isolate);
  return may_read(isolate->GetCurrentContext(), KURL(url));
}

}  // namespace

void SetFirefoxResourceTimingReader(
    bool (*may_read)(v8::Local<v8::Context> context, const WebURL& url)) {
  g_may_read = may_read;
}

bool KeepsFirefoxResourceTiming() {
  return g_may_read.load();
}

FirefoxResourceTiming::FirefoxResourceTiming(
    mojom::blink::ResourceTimingInfoPtr info)
    : info_(std::move(info)) {}

FirefoxResourceTiming::~FirefoxResourceTiming() = default;

mojom::blink::ResourceTimingInfo* FirefoxResourceTiming::operator->() const {
  return info_->firefox_info && MayRead(info_->name) ? info_->firefox_info.get()
                                                     : info_.get();
}

}  // namespace blink
