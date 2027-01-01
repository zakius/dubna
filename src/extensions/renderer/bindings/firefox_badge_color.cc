// Copyright 2027 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#include "extensions/renderer/bindings/firefox_badge_color.h"

#include <optional>
#include <string>

#include "base/strings/stringprintf.h"
#include "extensions/renderer/bindings/firefox_schema_view.h"
#include "third_party/blink/public/platform/web_string.h"
#include "third_party/blink/public/web/web_firefox_style.h"
#include "third_party/skia/include/core/SkColor.h"

namespace extensions {

void WriteFirefoxBadgeColorInHex(v8::Local<v8::Context> context,
                                 std::string_view method,
                                 base::ListValue& arguments) {
  if ((!method.ends_with(".setBadgeBackgroundColor") &&
       !method.ends_with(".setBadgeTextColor")) ||
      !firefox_schema_view::IsFirefoxContext(context) || arguments.empty() ||
      !arguments[0].is_dict()) {
    return;
  }
  base::DictValue& details = arguments[0].GetDict();
  const std::string* css = details.FindString("color");
  if (!css) {
    return;
  }
  if (std::optional<SkColor> color =
          blink::ParseFirefoxCssColor(blink::WebString::FromUtf8(*css))) {
    details.Set("color",
                base::StringPrintf("#%02x%02x%02x%02x", SkColorGetR(*color),
                                   SkColorGetG(*color), SkColorGetB(*color),
                                   SkColorGetA(*color)));
  }
}

}  // namespace extensions
