// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#include "extensions/renderer/bindings/firefox_event_object.h"

#include "extensions/renderer/bindings/event_emitter.h"
#include "gin/per_isolate_data.h"
#include "v8/include/v8-context.h"
#include "v8/include/v8-isolate.h"
#include "v8/include/v8-object.h"
#include "v8/include/v8-sandbox.h"
#include "v8/include/v8-template.h"

namespace extensions {

v8::Local<v8::Object> CreateFirefoxEventObject(v8::Local<v8::Context> context,
                                               EventEmitter& emitter) {
  v8::Isolate* isolate = v8::Isolate::GetCurrent();
  // gin made the template with the emitter's first object.
  v8::Local<v8::Object> object =
      gin::PerIsolateData::From(isolate)
          ->GetObjectTemplate(&EventEmitter::kWrapperInfo)
          ->NewInstance(context)
          .ToLocalChecked();
  // As gin's WrappableBase does it, which keeps one object only.
  v8::Object::Wrap(isolate, object, &emitter,
                   static_cast<v8::CppHeapPointerTag>(
                       EventEmitter::kWrapperInfo.pointer_tag));
  return object;
}

}  // namespace extensions
