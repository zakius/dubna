// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#include "extensions/browser/api/declarative_net_request/firefox_host_headers.h"

#include "base/strings/strcat.h"
#include "extensions/browser/api/declarative_net_request/request_action.h"
#include "extensions/browser/extension_registry.h"
#include "extensions/common/extension.h"
#include "extensions/common/extension_set.h"
#include "extensions/common/permissions/permissions_data.h"
#include "url/gurl.h"

namespace extensions::declarative_net_request {

void RemoveRefusedHostHeaders(content::BrowserContext* browser_context,
                              std::vector<RequestAction>& actions) {
  for (RequestAction& action : actions) {
    if (!action.firefox_add_on) {
      continue;
    }
    const Extension* extension = ExtensionRegistry::Get(browser_context)
                                     ->enabled_extensions()
                                     .GetByID(action.extension_id);
    std::erase_if(
        action.request_headers_to_modify,
        [extension](const RequestAction::HeaderInfo& info) {
          // Rules store header names in lower case.
          if (info.header != "host" || !info.value) {
            return false;
          }
          const GURL url(base::StrCat({"https://", *info.value}));
          return !extension ||
                 !extension->permissions_data()->HasHostPermission(url);
        });
  }
}

}  // namespace extensions::declarative_net_request
