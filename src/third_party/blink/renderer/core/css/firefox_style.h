// Copyright 2027 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#ifndef THIRD_PARTY_BLINK_RENDERER_CORE_CSS_FIREFOX_STYLE_H_
#define THIRD_PARTY_BLINK_RENDERER_CORE_CSS_FIREFOX_STYLE_H_

#include "third_party/blink/renderer/core/core_export.h"
#include "third_party/blink/renderer/core/css/css_property_names.h"
#include "third_party/blink/renderer/platform/wtf/text/string_view.h"
#include "third_party/blink/renderer/platform/wtf/text/wtf_string.h"

namespace blink {

class CSSParserContext;
class CSSValue;
class Document;
class Element;
class ExecutionContext;

// Firefox add-ons (dubna's webextensions/README.md): CSS has names that only
// Gecko knows, such as -moz-appearance, -moz-available and ::-moz-selection,
// and Blink drops a declaration or rule with one. In the pages and style sheets
// of a Firefox add-on, Blink's counterpart takes the place of each that has
// one. Where Gecko keeps its own name, such as -moz-linear-gradient(), a script
// that reads the style gets Blink's.
//
// The text is translated before it is parsed, so a web page's parsing doesn't
// change. -moz-element(), XUL's boxes and the parts of Gecko's own controls,
// such as ::-moz-range-thumb, have no counterpart.
String TranslateFirefoxCSS(const String& css);

// Whether `context` is for a Firefox add-on's page. Its base URL doesn't tell:
// a web page can give itself any, and would learn which add-ons are installed.
bool UsesFirefoxCSS(const CSSParserContext& context);

// Whether `document` is a Firefox add-on's page, or an SVG image that is its
// file or that its page made.
bool IsFirefoxAddOnDocument(const Document& document);

// The paint that `value`, a `fill` or `stroke` of `element`, comes to. Gecko
// lets a colour follow context-fill and context-stroke, and uses it, or black
// for a fill, where there is no context: outside a <marker>. Firefox's own
// buttons give an SVG image a context, but an add-on's image never gets one.
// Many add-ons draw their icons so, and Blink would paint nothing.
const CSSValue& FirefoxContextPaint(const Document& document,
                                    const Element& element,
                                    const CSSValue& value,
                                    bool is_fill);

// The same for the text of a sheet, a style attribute or a value that `context`
// is for, if that is a Firefox add-on's page. Any other comes back as it is.
String FirefoxCSSFor(const CSSParserContext& context, const String& css);

// The same for text that the running script hands over, if it is one of a
// Firefox add-on's page or content scripts. A content script's text is the
// add-on's wherever it goes, and the page's own stays as it is.
String FirefoxScriptCSS(const ExecutionContext* context, const String& css);

// Blink's property for `name`, by which such a script asks for one that Blink
// has no property of: "MozUserSelect" or "-moz-user-select". kInvalid if there
// is none.
CORE_EXPORT CSSPropertyID
FirefoxScriptPropertyID(const ExecutionContext* context, StringView name);

// The text of `style`, a <style>, whose text children are `css`: translated if
// content scripts put all of it there.
String FirefoxStyleText(const Element& style, const String& css);

// Blink's name for the property `name`, which a script of a Firefox add-on's
// page asks for. Null if it has none or `context` isn't such a page.
String FirefoxCSSPropertyFor(const ExecutionContext* context, StringView name);

}  // namespace blink

#endif  // THIRD_PARTY_BLINK_RENDERER_CORE_CSS_FIREFOX_STYLE_H_
