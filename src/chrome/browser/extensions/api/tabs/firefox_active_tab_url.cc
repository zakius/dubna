// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#include "chrome/browser/extensions/api/tabs/firefox_active_tab_url.h"

#include "content/public/browser/web_contents.h"
#include "extensions/browser/firefox_active_tab_document.h"
#include "extensions/common/extension.h"
#include "extensions/common/firefox_add_on.h"
#include "extensions/common/mojom/api_permission_id.mojom-shared.h"
#include "extensions/common/permissions/permissions_data.h"
#include "extensions/common/url_pattern.h"
#include "extensions/common/user_script.h"
#include "url/gurl.h"
#include "url/origin.h"

namespace extensions {

bool FirefoxActiveTabShowsUrl(const Extension& extension,
                              content::WebContents& contents,
                              int tab_id) {
  if (!IsFirefoxAddOn(extension) ||
      !extension.permissions_data()->HasAPIPermissionForTab(
          tab_id, mojom::APIPermissionID::kTab) ||
      !IsFirefoxActiveTabDocument(contents, extension.id())) {
    return false;
  }
  const GURL& url = contents.GetLastCommittedURL();
  // As ActiveTabPermissionGranter::GrantIfRequested() decides whether the
  // grant gets the page's origin: where it does, Chromium's check stands.
  if (!url.is_valid() || url::Origin::Create(url).opaque()) {
    return true;
  }
  return !URLPattern(UserScript::ValidUserScriptSchemes())
              .IsValidScheme(url.scheme());
}

}  // namespace extensions
