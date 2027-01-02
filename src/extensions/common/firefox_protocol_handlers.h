// Copyright 2027 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#ifndef EXTENSIONS_COMMON_FIREFOX_PROTOCOL_HANDLERS_H_
#define EXTENSIONS_COMMON_FIREFOX_PROTOCOL_HANDLERS_H_

#include <cstddef>
#include <string>

class GURL;

namespace extensions {

class Extension;

// Firefox add-ons (dubna's webextensions/README.md): the address of entry
// `index` of the manifest's protocol_handlers, whose `uri_template` may be a path
// in the add-on, as in Firefox. Empty if Firefox refuses an add-on with this
// entry; `error` then says why. Chromium's own checks come after this one: it
// leaves out a handler at an http: address, which sends the link unencrypted.
GURL ReadFirefoxProtocolHandler(const Extension& extension,
                                size_t index,
                                const std::string& protocol,
                                const std::string& uri_template,
                                std::u16string& error);

// Whether a navigation that came from `url` came from the add-on's own protocol
// handler. Nothing else leads on from an address of such a scheme. In Firefox
// the handler's page needn't be in web_accessible_resources.
bool IsFromFirefoxProtocolHandler(const Extension& extension, const GURL& url);

}  // namespace extensions

#endif  // EXTENSIONS_COMMON_FIREFOX_PROTOCOL_HANDLERS_H_
