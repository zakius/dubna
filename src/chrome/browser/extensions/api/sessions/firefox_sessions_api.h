// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#ifndef CHROME_BROWSER_EXTENSIONS_API_SESSIONS_FIREFOX_SESSIONS_API_H_
#define CHROME_BROWSER_EXTENSIONS_API_SESSIONS_FIREFOX_SESSIONS_API_H_

#include "extensions/browser/extension_function.h"

namespace sessions::tab_restore {
struct Tab;
}

namespace extensions {

// Firefox add-ons (dubna's webextensions/README.md): what Firefox's sessions
// API has and Chromium's lacks. Only Firefox add-ons on the desktop see these
// functions; Firefox for Android has no sessions API.

// The values an add-on keeps with a tab or a window
// (chrome/browser/sessions/firefox_session_values.h). In setTabValue() and
// setWindowValue(), the renderer has made the value JSON
// (extensions/renderer/bindings/firefox_session_value_json.h).
class SessionsGetTabValueFunction : public ExtensionFunction {
 public:
  DECLARE_EXTENSION_FUNCTION("sessions.getTabValue", UNKNOWN)

 protected:
  ~SessionsGetTabValueFunction() override = default;
  ResponseAction Run() override;
};

class SessionsSetTabValueFunction : public ExtensionFunction {
 public:
  DECLARE_EXTENSION_FUNCTION("sessions.setTabValue", UNKNOWN)

 protected:
  ~SessionsSetTabValueFunction() override = default;
  ResponseAction Run() override;
};

class SessionsRemoveTabValueFunction : public ExtensionFunction {
 public:
  DECLARE_EXTENSION_FUNCTION("sessions.removeTabValue", UNKNOWN)

 protected:
  ~SessionsRemoveTabValueFunction() override = default;
  ResponseAction Run() override;
};

class SessionsGetWindowValueFunction : public ExtensionFunction {
 public:
  DECLARE_EXTENSION_FUNCTION("sessions.getWindowValue", UNKNOWN)

 protected:
  ~SessionsGetWindowValueFunction() override = default;
  ResponseAction Run() override;
};

class SessionsSetWindowValueFunction : public ExtensionFunction {
 public:
  DECLARE_EXTENSION_FUNCTION("sessions.setWindowValue", UNKNOWN)

 protected:
  ~SessionsSetWindowValueFunction() override = default;
  ResponseAction Run() override;
};

class SessionsRemoveWindowValueFunction : public ExtensionFunction {
 public:
  DECLARE_EXTENSION_FUNCTION("sessions.removeWindowValue", UNKNOWN)

 protected:
  ~SessionsRemoveWindowValueFunction() override = default;
  ResponseAction Run() override;
};

// Take a closed tab or window off the list that getRecentlyClosed() gives and
// the user can reopen.
class SessionsForgetClosedTabFunction : public ExtensionFunction {
 public:
  DECLARE_EXTENSION_FUNCTION("sessions.forgetClosedTab", UNKNOWN)

 protected:
  ~SessionsForgetClosedTabFunction() override = default;
  ResponseAction Run() override;
};

class SessionsForgetClosedWindowFunction : public ExtensionFunction {
 public:
  DECLARE_EXTENSION_FUNCTION("sessions.forgetClosedWindow", UNKNOWN)

 protected:
  ~SessionsForgetClosedWindowFunction() override = default;
  ResponseAction Run() override;
};

// The windowId of a closed tab in getRecentlyClosed(), which Firefox's
// forgetClosedTab() takes: the window it was in, or the current one if that is
// closed.
int GetFirefoxClosedTabWindowId(ExtensionFunction& function,
                                const sessions::tab_restore::Tab& tab);

}  // namespace extensions

#endif  // CHROME_BROWSER_EXTENSIONS_API_SESSIONS_FIREFOX_SESSIONS_API_H_
