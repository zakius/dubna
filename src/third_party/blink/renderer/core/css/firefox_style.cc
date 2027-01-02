// Copyright 2027 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#include "third_party/blink/renderer/core/css/firefox_style.h"

#include <optional>
#include <string>
#include <string_view>

#include "base/containers/fixed_flat_map.h"
#include "base/containers/fixed_flat_set.h"
#include "base/containers/span.h"
#include "third_party/blink/public/web/web_firefox_style.h"
#include "third_party/blink/renderer/core/css/css_identifier_value.h"
#include "third_party/blink/renderer/core/css/css_value_list.h"
#include "third_party/blink/renderer/core/css/parser/css_parser.h"
#include "third_party/blink/renderer/core/css/parser/css_parser_context.h"
#include "third_party/blink/renderer/core/css/parser/css_parser_token.h"
#include "third_party/blink/renderer/core/css/parser/css_property_parser.h"
#include "third_party/blink/renderer/core/css/parser/css_tokenizer.h"
#include "third_party/blink/renderer/core/dom/document.h"
#include "third_party/blink/renderer/core/dom/element.h"
#include "third_party/blink/renderer/core/frame/firefox_gecko_members.h"
#include "third_party/blink/renderer/core/frame/firefox_source_world.h"
#include "third_party/blink/renderer/core/page/page.h"
#include "third_party/blink/renderer/core/svg/graphics/svg_image_chrome_client.h"
#include "third_party/blink/renderer/core/svg/svg_marker_element.h"
#include "third_party/blink/renderer/platform/graphics/color.h"
#include "third_party/blink/renderer/platform/wtf/text/string_builder.h"

namespace blink {

namespace {

constexpr std::string_view kPrefix = "-moz-";

// What Firefox 162 takes with the prefix and Blink without it.
constexpr auto kSameName = base::MakeFixedFlatSet<std::string_view>({
    // Properties.
    "animation",
    "animation-delay",
    "animation-direction",
    "animation-duration",
    "animation-fill-mode",
    "animation-iteration-count",
    "animation-name",
    "animation-play-state",
    "animation-timing-function",
    "appearance",
    "backface-visibility",
    "border-image",
    "box-sizing",
    "font-feature-settings",
    "font-language-override",
    "hyphens",
    "perspective",
    "perspective-origin",
    "tab-size",
    "text-size-adjust",
    "transform",
    "transform-origin",
    "transform-style",
    "transition",
    "transition-delay",
    "transition-duration",
    "transition-property",
    "transition-timing-function",
    "user-select",
    // Values.
    "crisp-edges",
    "fit-content",
    "grab",
    "grabbing",
    "max-content",
    "min-content",
    "none",
    "zoom-in",
    "zoom-out",
    // Selectors and rules.
    "keyframes",
    "placeholder",
    "read-only",
    "read-write",
    "selection",
});

constexpr auto kOtherName =
    base::MakeFixedFlatMap<std::string_view, std::string_view>({
        // Properties.
        {"border-end", "border-inline-end"},
        {"border-end-color", "border-inline-end-color"},
        {"border-end-style", "border-inline-end-style"},
        {"border-end-width", "border-inline-end-width"},
        {"border-start", "border-inline-start"},
        {"border-start-color", "border-inline-start-color"},
        {"border-start-style", "border-inline-start-style"},
        {"border-start-width", "border-inline-start-width"},
        {"box-align", "-webkit-box-align"},
        {"box-direction", "-webkit-box-direction"},
        {"box-flex", "-webkit-box-flex"},
        {"box-ordinal-group", "-webkit-box-ordinal-group"},
        {"box-orient", "-webkit-box-orient"},
        {"box-pack", "-webkit-box-pack"},
        {"margin-end", "margin-inline-end"},
        {"margin-start", "margin-inline-start"},
        {"padding-end", "padding-inline-end"},
        {"padding-start", "padding-inline-start"},
        // Values.
        {"available", "-webkit-fill-available"},
        {"center", "-webkit-center"},
        {"fixed", "monospace"},
        {"left", "-webkit-left"},
        {"linear-gradient", "-webkit-linear-gradient"},
        {"radial-gradient", "-webkit-radial-gradient"},
        {"repeating-linear-gradient", "-webkit-repeating-linear-gradient"},
        {"repeating-radial-gradient", "-webkit-repeating-radial-gradient"},
        {"right", "-webkit-right"},
        // Colors. Where CSS has no name for one, it is Firefox's own.
        {"activehyperlinktext", "ActiveText"},
        {"cellhighlight", "light-dark(#f0f0f0, #00ddff)"},
        {"cellhighlighttext", "light-dark(#000, #2b2a33)"},
        {"combobox", "ButtonFace"},
        {"comboboxtext", "ButtonText"},
        {"default-background-color", "Canvas"},
        {"default-color", "CanvasText"},
        {"dialog", "light-dark(#f0f0f0, #23222b)"},
        {"dialogtext", "CanvasText"},
        {"field", "Field"},
        {"fieldtext", "FieldText"},
        {"html-cellhighlight", "light-dark(#f0f0f0, #00ddff)"},
        {"html-cellhighlighttext", "light-dark(#000, #2b2a33)"},
        {"hyperlinktext", "LinkText"},
        {"menuhover", "light-dark(#3399ff, #52525e)"},
        {"menuhovertext", "CanvasText"},
        {"oddtreerow", "light-dark(#fff, #23222b)"},
        {"visitedhyperlinktext", "VisitedText"},
        // Selectors.
        {"any", "is"},
        {"focusring", "focus-visible"},
        {"full-screen", "fullscreen"},
        {"list-bullet", "marker"},
        {"list-number", "marker"},
        {"ui-invalid", "user-invalid"},
        {"ui-valid", "user-valid"},
    });

// Blink's name for Gecko's `name`, or an empty one.
std::string_view Translate(StringView name) {
  if (!name.starts_with('-')) {
    return {};
  }
  const std::string lower = name.ToString().ToAsciiLower().Utf8();
  if (!lower.starts_with(kPrefix)) {
    return {};
  }
  const std::string_view unprefixed =
      std::string_view(lower).substr(kPrefix.size());
  const auto same = kSameName.find(unprefixed);
  if (same != kSameName.end()) {
    return *same;
  }
  const auto other = kOtherName.find(unprefixed);
  return other != kOtherName.end() ? other->second : std::string_view();
}

// Whether a script of a Firefox add-on runs, in its page or as a content script.
bool IsFirefoxScript(const ExecutionContext* context) {
  return IsFirefoxAddOnPage(context) || FirefoxCurrentWorld(context);
}

// Whether the rest of an @-moz-document rule's head is url-prefix(), with
// nothing or an empty string in it. `tokenizer` stops behind the rule's brace.
bool IsForAnyDocument(CSSTokenizer& tokenizer) {
  auto next = [&tokenizer] {
    CSSParserToken token = tokenizer.TokenizeSingleWithComments();
    while (token.GetType() == kWhitespaceToken ||
           token.GetType() == kCommentToken) {
      token = tokenizer.TokenizeSingleWithComments();
    }
    return token;
  };
  const CSSParserToken name = next();
  if (name.GetType() != kFunctionToken ||
      !EqualIgnoringAsciiCase(name.Value(), "url-prefix")) {
    return false;
  }
  CSSParserToken argument = tokenizer.TokenizeSingleWithComments();
  if (argument.GetType() == kStringToken && argument.Value().empty()) {
    argument = next();
  }
  return argument.GetType() == kRightParenthesisToken &&
         next().GetType() == kLeftBraceToken;
}

}  // namespace

String TranslateFirefoxCSS(const String& css) {
  if (css.FindIgnoringAsciiCase("-moz-") == kNotFound) {
    return css;
  }
  StringBuilder result;
  wtf_size_t copied = 0;
  // Names only: strings, addresses, comments, classes and attribute selectors
  // stay as they are.
  bool is_class = false;
  bool is_attribute = false;
  CSSTokenizer tokenizer(css);
  for (CSSParserToken token = tokenizer.TokenizeSingleWithComments();
       token.GetType() != kEOFToken;
       token = tokenizer.TokenizeSingleWithComments()) {
    const bool follows_dot = is_class;
    is_class = token.GetType() == kDelimiterToken && token.Delimiter() == '.';
    if (token.GetType() == kLeftBracketToken) {
      is_attribute = true;
    } else if (token.GetType() == kRightBracketToken) {
      is_attribute = false;
    }
    if ((token.GetType() != kIdentToken && token.GetType() != kFunctionToken &&
         token.GetType() != kAtKeywordToken) ||
        follows_dot || is_attribute) {
      continue;
    }
    const std::string_view name = Translate(token.Value());
    const wtf_size_t start =
        tokenizer.PreviousOffset() + (token.GetType() == kAtKeywordToken);
    const wtf_size_t length = token.Value().length();
    // How a sheet addresses Firefox alone. Gecko takes no other condition from
    // an author's sheet.
    if (token.GetType() == kAtKeywordToken &&
        EqualIgnoringAsciiCase(token.Value(), "-moz-document")) {
      if (IsForAnyDocument(tokenizer)) {
        result.Append(StringView(css, copied, start - copied));
        result.Append("media all");
        copied = tokenizer.PreviousOffset();
      }
      continue;
    }
    if (name.empty()) {
      continue;
    }
    if (tokenizer.StringRangeAt(start, length) != token.Value()) {
      continue;  // Written with an escape.
    }
    result.Append(StringView(css, copied, start - copied));
    result.Append(base::as_byte_span(name));
    copied = start + length;
  }
  result.Append(StringView(css, copied));
  return result.ReleaseString();
}

bool UsesFirefoxCSS(const CSSParserContext& context) {
  const Document* document = context.GetDocument();
  // A content script's own CSS is as good as that of the add-on's pages.
  return context.FirefoxWorld() ||
         (document && IsFirefoxAddOnDocument(*document));
}

bool IsFirefoxAddOnDocument(const Document& document) {
  if (IsFirefoxAddOnPage(document.GetExecutionContext())) {
    return true;
  }
  const auto* image = document.GetPage()
                          ? DynamicTo<IsolatedSVGChromeClient>(
                                document.GetPage()->GetChromeClient())
                          : nullptr;
  return image && image->IsFirefoxAddOn();
}

const CSSValue& FirefoxContextPaint(const Document& document,
                                    const Element& element,
                                    const CSSValue& value,
                                    bool is_fill) {
  const auto* list = DynamicTo<CSSValueList>(value);
  const auto* paint =
      DynamicTo<CSSIdentifierValue>(list ? list->Item(0) : value);
  if (!paint ||
      (paint->GetValueID() != CSSValueID::kContextFill &&
       paint->GetValueID() != CSSValueID::kContextStroke) ||
      !IsFirefoxAddOnDocument(document)) {
    return value;
  }
  for (const Element* parent = &element; parent;
       parent = parent->ParentOrShadowHostElement()) {
    if (IsA<SVGMarkerElement>(parent)) {
      return *paint;
    }
  }
  if (list) {
    return list->Item(1);
  }
  return *CSSIdentifierValue::Create(is_fill ? CSSValueID::kBlack
                                             : CSSValueID::kNone);
}

String FirefoxCSSFor(const CSSParserContext& context, const String& css) {
  return UsesFirefoxCSS(context) ? TranslateFirefoxCSS(css) : css;
}

String FirefoxScriptCSS(const ExecutionContext* context, const String& css) {
  return IsFirefoxScript(context) ? TranslateFirefoxCSS(css) : css;
}

CSSPropertyID FirefoxScriptPropertyID(const ExecutionContext* context,
                                      StringView name) {
  const bool is_camel_case = name.starts_with("Moz");
  if ((!is_camel_case && !name.starts_with('-')) || !IsFirefoxScript(context)) {
    return CSSPropertyID::kInvalid;
  }
  const String script_name = name.ToString();
  StringBuilder css_name;
  for (wtf_size_t i = 0; i < script_name.length(); ++i) {
    if (is_camel_case && IsAsciiUpper(script_name[i])) {
      css_name.Append('-');
    }
    css_name.Append(script_name[i]);
  }
  const std::string_view translated = Translate(css_name.ToString());
  return translated.empty()
             ? CSSPropertyID::kInvalid
             : UnresolvedCSSPropertyID(context,
                                       String(base::span(translated)));
}

String FirefoxStyleText(const Element& style, const String& css) {
  return HasFirefoxScriptText(style) ? TranslateFirefoxCSS(css) : css;
}

String FirefoxCSSPropertyFor(const ExecutionContext* context, StringView name) {
  if (!name.starts_with('-') || !IsFirefoxAddOnPage(context)) {
    return String();
  }
  const std::string_view translated = Translate(name);
  return translated.empty() ? String() : String(base::span(translated));
}

WebString TranslateFirefoxStyle(const WebString& css) {
  return TranslateFirefoxCSS(css);
}

std::optional<SkColor> ParseFirefoxCssColor(const WebString& css) {
  Color color;
  return CSSParser::ParseColor(color, String(css).StripWhiteSpace())
             ? std::make_optional(color.toSkColor4f().toSkColor())
             : std::nullopt;
}

}  // namespace blink
