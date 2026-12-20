// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#include "extensions/renderer/bindings/firefox_pending_listeners.h"

#include <utility>
#include <vector>

#include "base/supports_user_data.h"
#include "extensions/renderer/bindings/firefox_schema_view.h"
#include "extensions/renderer/bindings/get_per_context_data.h"
#include "v8/include/v8-isolate.h"
#include "v8/include/v8-persistent-handle.h"
#include "v8/include/v8-promise.h"

namespace extensions {

namespace {

struct PendingListeners : public base::SupportsUserData::Data {
  static constexpr char kPerContextDataKey[] = "firefox_pending_listeners";

  // Weak: a pending promise that was collected can't settle any more, so
  // nothing waits for it. No reaction is attached to them, since that would
  // hide a rejection from the console.
  std::vector<v8::Global<v8::Promise>> promises;
};

bool IsPending(v8::Isolate* isolate, const v8::Global<v8::Promise>& promise) {
  return !promise.IsEmpty() &&
         promise.Get(isolate)->State() == v8::Promise::kPending;
}

}  // namespace

void TrackFirefoxListenerResult(v8::Local<v8::Context> context,
                                v8::Local<v8::Value> listener_result) {
  if (!listener_result->IsPromise() ||
      !firefox_schema_view::IsFirefoxContext(context)) {
    return;
  }
  PendingListeners* listeners = GetPerContextData<PendingListeners>(
      context, CreatePerContextData::kCreateIfMissing);
  if (!listeners) {
    return;
  }
  v8::Isolate* isolate = v8::Isolate::GetCurrent();
  std::erase_if(listeners->promises,
                [isolate](const v8::Global<v8::Promise>& promise) {
                  return !IsPending(isolate, promise);
                });
  v8::Global<v8::Promise> promise(isolate, listener_result.As<v8::Promise>());
  promise.SetWeak();
  listeners->promises.push_back(std::move(promise));
}

bool TakePendingFirefoxListeners(v8::Isolate* isolate,
                                 v8::Local<v8::Context> context) {
  PendingListeners* listeners = GetPerContextData<PendingListeners>(
      context, CreatePerContextData::kDontCreateIfMissing);
  if (!listeners) {
    return false;
  }
  bool pending = false;
  for (const v8::Global<v8::Promise>& promise : listeners->promises) {
    pending = pending || IsPending(isolate, promise);
  }
  listeners->promises.clear();
  return pending;
}

}  // namespace extensions
