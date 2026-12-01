// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#include "extensions/renderer/firefox_top_level_about_blank.h"

#include "extensions/common/extension.h"
#include "extensions/common/firefox_add_on.h"
#include "extensions/common/permissions/permission_set.h"
#include "extensions/common/permissions/permissions_data.h"
#include "extensions/common/url_pattern.h"
#include "extensions/common/url_pattern_set.h"
#include "extensions/renderer/renderer_extension_registry.h"
#include "third_party/blink/public/platform/web_security_origin.h"
#include "third_party/blink/public/web/web_document.h"
#include "third_party/blink/public/web/web_local_frame.h"
#include "url/gurl.h"
#include "url/origin.h"
#include "url/url_constants.h"

namespace extensions {

namespace {

bool HasPatternContaining(const URLPatternSet& hosts,
                          const URLPattern& wanted) {
  for (const URLPattern& pattern : hosts) {
    if (pattern.Contains(wanted)) {
      return true;
    }
  }
  return false;
}

// As Firefox's MatchPatternSetCore::MatchesAllWebUrls().
bool MatchesAllWebUrls(const URLPatternSet& hosts) {
  return HasPatternContaining(
             hosts, URLPattern(URLPattern::SCHEME_HTTP, "http://*/*")) &&
         HasPatternContaining(
             hosts, URLPattern(URLPattern::SCHEME_HTTPS, "https://*/*"));
}

}  // namespace

bool MayScriptFirefoxTopLevelAboutBlank(
    const ExtensionId& extension_id,
    blink::WebLocalFrame* frame,
    mojom::MatchOriginAsFallbackBehavior match_origin_as_fallback) {
  if (match_origin_as_fallback ==
          mojom::MatchOriginAsFallbackBehavior::kNever ||
      !frame->IsOutermostMainFrame() ||
      GURL(frame->GetDocument().Url()) != GURL(url::kAboutBlankURL)) {
    return false;
  }
  // Only a document that no other one made: Chromium's check reaches the
  // maker's origin (a sandboxed page's popup) and decides by it.
  url::Origin origin = frame->GetSecurityOrigin();
  if (!origin.opaque() ||
      origin.GetTupleOrPrecursorTupleIfOpaque().IsValid()) {
    return false;
  }
  const Extension* extension =
      RendererExtensionRegistry::Get()->GetByID(extension_id);
  return extension && IsFirefoxAddOn(*extension) &&
         MatchesAllWebUrls(extension->permissions_data()
                               ->active_permissions()
                               .explicit_hosts());
}

}  // namespace extensions
