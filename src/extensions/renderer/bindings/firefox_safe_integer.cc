// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#include "extensions/renderer/bindings/firefox_safe_integer.h"

#include <stdint.h>

#include <cmath>

#include "base/numerics/safe_conversions.h"
#include "extensions/renderer/bindings/firefox_schema_view.h"
#include "v8/include/v8-context.h"
#include "v8/include/v8-isolate.h"
#include "v8/include/v8-primitive.h"

namespace extensions {

v8::Local<v8::Value> FirefoxSafeInteger(v8::Local<v8::Context> context,
                                        v8::Local<v8::Value> value) {
  // JavaScript's Number.MAX_SAFE_INTEGER.
  constexpr double kMaxSafeInteger = 9007199254740991.0;
  if (!value->IsNumber() || value->IsInt32()) {
    return value;
  }
  const double number = value.As<v8::Number>()->Value();
  if (std::trunc(number) != number || std::abs(number) > kMaxSafeInteger ||
      !firefox_schema_view::IsFirefoxContext(context)) {
    return value;
  }
  return v8::Integer::New(v8::Isolate::GetCurrent(),
                          base::saturated_cast<int32_t>(number));
}

}  // namespace extensions
