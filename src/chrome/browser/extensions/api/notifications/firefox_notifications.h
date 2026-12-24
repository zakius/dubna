// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#ifndef CHROME_BROWSER_EXTENSIONS_API_NOTIFICATIONS_FIREFOX_NOTIFICATIONS_H_
#define CHROME_BROWSER_EXTENSIONS_API_NOTIFICATIONS_FIREFOX_NOTIFICATIONS_H_

#include <string>

#include "base/values.h"
#include "chrome/common/extensions/api/notifications.h"

class Profile;

// Firefox add-ons (dubna's webextensions/README.md): notifications.create(),
// getAll() and onShown as in Firefox. Its notifications have a title, a message
// and an icon, which may be missing or fail to load; it takes the other options
// and doesn't show them. Here the system shows those that fit the type.
namespace extensions {

class Extension;

// The ID of a notification that the add-on gave none: "0", "1" and so on, as
// Firefox counts them, where Chromium makes a random one.
std::string NextFirefoxNotificationId(Profile& profile,
                                      const Extension& extension);

// For create(), whose images load in the renderer first. When the add-on
// cleared the notification meanwhile, the options in `args`, create()'s
// arguments, are marked "cleared" (notifications_custom_bindings.js). Such a
// notification of a Firefox add-on doesn't show: this fires onClosed and
// returns true.
bool CloseClearedFirefoxNotification(Profile& profile,
                                     const Extension& extension,
                                     const std::string& notification_id,
                                     const base::ListValue& args);

// For create(), before Chromium's checks. Returns whether `extension` is a
// Firefox add-on, whose notification needs no icon. For one, it drops the
// `options` that Chromium would refuse and Firefox ignores.
bool PrepareFirefoxNotification(
    const Extension& extension,
    api::notifications::NotificationOptions& options);

// After create() showed the notification `scoped_id`, `notification_id` to the
// extension. For a Firefox add-on, it keeps the options in `args`, create()'s
// arguments, for getAll(), and fires onShown once create() has answered.
void OnFirefoxNotificationShown(Profile& profile,
                                const Extension& extension,
                                const std::string& notification_id,
                                const std::string& scoped_id,
                                const base::ListValue& args);

// What getAll() gives for the notification `scoped_id`: the options that
// create() got, to a Firefox add-on, and true to every other extension.
base::Value GetAllValueOfNotification(Profile& profile,
                                      const Extension& extension,
                                      const std::string& scoped_id);

}  // namespace extensions

#endif  // CHROME_BROWSER_EXTENSIONS_API_NOTIFICATIONS_FIREFOX_NOTIFICATIONS_H_
