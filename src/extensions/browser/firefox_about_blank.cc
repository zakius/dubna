// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#include "extensions/browser/firefox_about_blank.h"

#include "content/public/browser/render_frame_host.h"
#include "extensions/browser/extension_registry.h"
#include "extensions/common/extension.h"
#include "extensions/common/firefox_add_on.h"
#include "extensions/common/firefox_host_permissions.h"
#include "extensions/common/permissions/permission_set.h"
#include "extensions/common/permissions/permissions_data.h"
#include "url/gurl.h"
#include "url/origin.h"
#include "url/url_constants.h"

namespace extensions {

bool MayScriptFirefoxAboutBlank(const PermissionsData& permissions,
                                int tab_id,
                                content::RenderFrameHost& frame) {
  const url::Origin& origin = frame.GetLastCommittedOrigin();
  if (!frame.IsInPrimaryMainFrame() ||
      frame.GetLastCommittedURL() != GURL(url::kAboutBlankURL) ||
      !origin.opaque() || origin.GetTupleOrPrecursorTupleIfOpaque().IsValid()) {
    return false;
  }
  const Extension* extension = ExtensionRegistry::Get(frame.GetBrowserContext())
                                   ->enabled_extensions()
                                   .GetByID(permissions.extension_id());
  return extension && IsFirefoxAddOn(*extension) &&
         (permissions.HasActiveTab(tab_id) ||
          MatchesAllWebUrls(permissions.active_permissions().explicit_hosts()));
}

}  // namespace extensions
