// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#include "extensions/browser/api/declarative_net_request/firefox_host_headers.h"

#include "base/strings/strcat.h"
#include "base/strings/string_util.h"
#include "extensions/browser/api/declarative_net_request/request_action.h"
#include "extensions/browser/extension_registry.h"
#include "extensions/common/extension.h"
#include "extensions/common/extension_set.h"
#include "extensions/common/firefox_add_on.h"
#include "extensions/common/firefox_restricted_sites.h"
#include "extensions/common/permissions/permissions_data.h"
#include "url/gurl.h"

namespace extensions::declarative_net_request {

namespace {

bool HasPermissionForHost(const Extension* extension, std::string_view host) {
  // "other.example:80@allowed.example" is allowed.example to GURL, but the
  // header goes out as it is, and a server may read another host in it.
  if (host.find_first_of("@/?#\\ \t") != std::string_view::npos) {
    return false;
  }
  const GURL url(base::StrCat({"https://", host}));
  return extension && extension->permissions_data()->HasHostPermission(url) &&
         !IsFirefoxRestrictedSite(url);
}

}  // namespace

void RemoveRefusedHostHeaders(content::BrowserContext* browser_context,
                              std::vector<RequestAction>& actions) {
  for (RequestAction& action : actions) {
    if (!action.firefox_add_on) {
      continue;
    }
    const Extension* extension = ExtensionRegistry::Get(browser_context)
                                     ->enabled_extensions()
                                     .GetByID(action.extension_id);
    std::erase_if(action.request_headers_to_modify,
                  [extension](const RequestAction::HeaderInfo& info) {
                    // Rules store header names in lower case.
                    if (info.header != "host" || !info.value) {
                      return false;
                    }
                    return !HasPermissionForHost(extension, *info.value);
                  });
  }
}

bool IsRefusedHostHeader(content::BrowserContext* browser_context,
                         const ExtensionId& extension_id,
                         std::string_view name,
                         std::string_view value) {
  if (!base::EqualsCaseInsensitiveASCII(name, "host")) {
    return false;
  }
  const Extension* extension = ExtensionRegistry::Get(browser_context)
                                   ->enabled_extensions()
                                   .GetByID(extension_id);
  return extension && IsFirefoxAddOn(*extension) &&
         !HasPermissionForHost(extension, value);
}

}  // namespace extensions::declarative_net_request
