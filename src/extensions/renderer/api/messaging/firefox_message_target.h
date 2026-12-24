// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#ifndef EXTENSIONS_RENDERER_API_MESSAGING_FIREFOX_MESSAGE_TARGET_H_
#define EXTENSIONS_RENDERER_API_MESSAGING_FIREFOX_MESSAGE_TARGET_H_

#include <optional>
#include <string>
#include <string_view>

#include "base/values.h"
#include "extensions/common/extension_id.h"

namespace extensions {

class ScriptContext;

// Firefox add-ons (dubna's webextensions/README.md): the ID of the add-on that
// `target`, a Gecko ID given to runtime.sendMessage or runtime.connect, names:
// the one installed add-on with that Gecko ID, which has the key's ID if its
// manifest has a key, or else the ID that the Gecko ID gives. Empty when
// `target` isn't a Gecko ID.
ExtensionId ExtensionIdForGeckoId(std::string_view target);

// The `id` of the sender of a message or port that arrives in `receiver`, from
// the extension `sender`. A Firefox add-on knows another add-on by its Gecko
// ID, so it gets that one, when the Gecko ID names `sender` alone. A message of
// the add-on's own keeps `sender`, which is its runtime.id.
std::string FirefoxSenderId(const ScriptContext& receiver,
                            const ExtensionId& sender);

// The `windowId` of the sender of a message or port that arrives in `receiver`,
// as in Firefox: that of its tab, or of the window that shows a popup or
// sidebar. For the latter `tab` has a windowId and nothing else
// (firefox_page_window.h). None for other senders, and for a receiver that
// isn't a Firefox add-on's.
std::optional<int> FirefoxSenderWindowId(const ScriptContext& receiver,
                                         const base::DictValue& tab);

}  // namespace extensions

#endif  // EXTENSIONS_RENDERER_API_MESSAGING_FIREFOX_MESSAGE_TARGET_H_
