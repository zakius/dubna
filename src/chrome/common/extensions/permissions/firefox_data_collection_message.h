// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#ifndef CHROME_COMMON_EXTENSIONS_PERMISSIONS_FIREFOX_DATA_COLLECTION_MESSAGE_H_
#define CHROME_COMMON_EXTENSIONS_PERMISSIONS_FIREFOX_DATA_COLLECTION_MESSAGE_H_

#include "chrome/common/extensions/permissions/chrome_permission_message_rules.h"

namespace extensions {

// Firefox add-ons (dubna's webextensions/README.md): the line about an add-on's
// data collection permissions (firefox_data_collection.h) in the prompts and
// on the extensions page, with Firefox's words: "The developer says this
// extension collects: location, website content".
class FirefoxDataCollectionFormatter : public ChromePermissionMessageFormatter {
 public:
  // ChromePermissionMessageFormatter:
  PermissionMessage GetPermissionMessage(
      const PermissionIDSet& permissions) const override;
};

}  // namespace extensions

#endif  // CHROME_COMMON_EXTENSIONS_PERMISSIONS_FIREFOX_DATA_COLLECTION_MESSAGE_H_
