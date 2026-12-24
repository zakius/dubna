// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#include "extensions/renderer/api/messaging/firefox_message_target.h"

#include "extensions/common/extension.h"
#include "extensions/common/firefox_add_on.h"
#include "extensions/common/firefox_gecko_id.h"
#include "extensions/common/manifest.h"
#include "extensions/renderer/renderer_extension_registry.h"
#include "extensions/renderer/script_context.h"

namespace extensions {

ExtensionId ExtensionIdForGeckoId(std::string_view target) {
  ExtensionId id = ExtensionIdFromGeckoId(target);
  RendererExtensionRegistry* registry = RendererExtensionRegistry::Get();
  if (id.empty() || registry->Contains(id)) {
    return id;
  }
  // Chromium lets more than one add-on name a Gecko ID, as Firefox doesn't:
  // then none of them is the target. A Chrome extension that names one isn't
  // the add-on.
  ExtensionId found;
  for (const ExtensionId& installed : registry->GetIDs()) {
    const Extension* extension = registry->GetByID(installed);
    if (extension && IsFirefoxAddOn(*extension) &&
        GeckoId(*extension->manifest()->value()) == target) {
      if (!found.empty()) {
        return id;
      }
      found = installed;
    }
  }
  return found.empty() ? id : found;
}

std::string FirefoxSenderId(const ScriptContext& receiver,
                            const ExtensionId& sender) {
  const Extension* extension = receiver.extension();
  if (!extension || !IsFirefoxAddOn(*extension) || extension->id() == sender) {
    return sender;
  }
  const Extension* other = RendererExtensionRegistry::Get()->GetByID(sender);
  if (!other || !IsFirefoxAddOn(*other)) {
    return sender;
  }
  std::string_view gecko_id = GeckoId(*other->manifest()->value());
  // Another add-on may claim the Gecko ID: only the one that messages to it
  // reach is known by it.
  return ExtensionIdForGeckoId(gecko_id) == sender ? std::string(gecko_id)
                                                   : sender;
}

std::optional<int> FirefoxSenderWindowId(const ScriptContext& receiver,
                                         const base::DictValue& tab) {
  const Extension* extension = receiver.extension();
  return extension && IsFirefoxAddOn(*extension) ? tab.FindInt("windowId")
                                                 : std::nullopt;
}

}  // namespace extensions
