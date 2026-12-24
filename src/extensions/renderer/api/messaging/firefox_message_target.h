// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#ifndef EXTENSIONS_RENDERER_API_MESSAGING_FIREFOX_MESSAGE_TARGET_H_
#define EXTENSIONS_RENDERER_API_MESSAGING_FIREFOX_MESSAGE_TARGET_H_

#include <string>
#include <string_view>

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

}  // namespace extensions

#endif  // EXTENSIONS_RENDERER_API_MESSAGING_FIREFOX_MESSAGE_TARGET_H_
