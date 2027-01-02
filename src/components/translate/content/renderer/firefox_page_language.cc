// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#include <optional>
#include <string>
#include <string_view>
#include <utility>

#include "base/i18n/language_tag.h"
#include "components/translate/content/renderer/translate_agent.h"
#include "components/translate/core/language_detection/language_detection_util.h"
#include "content/public/renderer/render_frame.h"
#include "third_party/blink/public/platform/web_string.h"
#include "third_party/blink/public/web/web_frame_content_dumper.h"

namespace translate {

namespace {

// As much of a page as Firefox reads.
constexpr size_t kMaximumTextLength = 60 * 1024;

// Firefox names Chinese by its script, Chromium by a region.
std::string FirefoxLanguageCode(std::string_view language) {
  if (language == "zh-CN") {
    return "zh";
  }
  if (language == "zh-TW") {
    return "zh-Hant";
  }
  return std::string(language);
}

}  // namespace

void TranslateAgent::DetectFirefoxLanguage(
    DetectFirefoxLanguageCallback callback) {
  // The page's text as it is now, not as it was when it was parsed. This runs
  // only when an add-on asks, with CLD3, which is part of the browser.
  const std::string text =
      blink::WebFrameContentDumper::DumpFrameTreeAsText(
          render_frame()->GetWebFrame(), kMaximumTextLength)
          .Utf8();
  float score = 0;
  if (std::optional<base::i18n::LanguageTag> language =
          DetermineTextLanguage(text, /*is_model_reliable=*/nullptr, score)) {
    std::move(callback).Run(FirefoxLanguageCode(language->tag_string()));
    return;
  }
  // Too little text to tell: what the page says of itself.
  std::move(callback).Run(
      last_details_ && !last_details_->adopted_language.empty()
          ? FirefoxLanguageCode(last_details_->adopted_language)
          : "und");
}

}  // namespace translate
