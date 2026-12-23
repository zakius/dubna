// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#ifndef CHROME_BROWSER_EXTENSIONS_API_SIDEBAR_ACTION_SIDEBAR_ACTION_API_H_
#define CHROME_BROWSER_EXTENSIONS_API_SIDEBAR_ACTION_SIDEBAR_ACTION_API_H_

#include "base/values.h"
#include "extensions/browser/extension_function.h"

namespace extensions {

// Firefox add-ons (dubna's webextensions/README.md): Firefox's sidebarAction
// API, for the sidebar of the add-on's sidebar_action, which is a side panel
// in this browser.

// A getter or setter of the values of a tab, a window or everywhere
// (firefox_sidebars.h).
class SidebarActionValueFunction : public ExtensionFunction {
 protected:
  SidebarActionValueFunction();
  ~SidebarActionValueFunction() override;

  ResponseAction Run() final;

  // Runs the call with its `details`, whose tab or window is there.
  virtual ResponseAction RunWithDetails(const base::DictValue& details) = 0;

  // The tab and window of `details`, each FirefoxSidebars::kGlobal for none. A
  // tab comes with its window.
  int tab_id_;
  int window_id_;

  // What a setter sets: the tab, the window or FirefoxSidebars::kGlobal.
  int key() const;
};

class SidebarActionSetTitleFunction : public SidebarActionValueFunction {
 public:
  DECLARE_EXTENSION_FUNCTION("sidebarAction.setTitle", UNKNOWN)

 protected:
  ~SidebarActionSetTitleFunction() override = default;
  ResponseAction RunWithDetails(const base::DictValue& details) override;
};

class SidebarActionGetTitleFunction : public SidebarActionValueFunction {
 public:
  DECLARE_EXTENSION_FUNCTION("sidebarAction.getTitle", UNKNOWN)

 protected:
  ~SidebarActionGetTitleFunction() override = default;
  ResponseAction RunWithDetails(const base::DictValue& details) override;
};

// The renderer has read the images of a path
// (sidebar_action_custom_bindings.js).
class SidebarActionSetIconFunction : public SidebarActionValueFunction {
 public:
  DECLARE_EXTENSION_FUNCTION("sidebarAction.setIcon", UNKNOWN)

 protected:
  ~SidebarActionSetIconFunction() override = default;
  ResponseAction RunWithDetails(const base::DictValue& details) override;
};

class SidebarActionSetPanelFunction : public SidebarActionValueFunction {
 public:
  DECLARE_EXTENSION_FUNCTION("sidebarAction.setPanel", UNKNOWN)

 protected:
  ~SidebarActionSetPanelFunction() override = default;
  ResponseAction RunWithDetails(const base::DictValue& details) override;
};

class SidebarActionGetPanelFunction : public SidebarActionValueFunction {
 public:
  DECLARE_EXTENSION_FUNCTION("sidebarAction.getPanel", UNKNOWN)

 protected:
  ~SidebarActionGetPanelFunction() override = default;
  ResponseAction RunWithDetails(const base::DictValue& details) override;
};

class SidebarActionIsOpenFunction : public ExtensionFunction {
 public:
  DECLARE_EXTENSION_FUNCTION("sidebarAction.isOpen", UNKNOWN)

 protected:
  ~SidebarActionIsOpenFunction() override = default;
  ResponseAction Run() override;
};

// Opens or closes the sidebar in the last focused window, on a user action.
class SidebarActionShowFunction : public ExtensionFunction {
 protected:
  ~SidebarActionShowFunction() override = default;
  ResponseAction Run() final;

  // Whether the sidebar opens or closes, when it `is_open`.
  virtual bool ShouldOpen(bool is_open) const = 0;
};

class SidebarActionOpenFunction : public SidebarActionShowFunction {
 public:
  DECLARE_EXTENSION_FUNCTION("sidebarAction.open", UNKNOWN)

 protected:
  ~SidebarActionOpenFunction() override = default;
  bool ShouldOpen(bool is_open) const override;
};

class SidebarActionCloseFunction : public SidebarActionShowFunction {
 public:
  DECLARE_EXTENSION_FUNCTION("sidebarAction.close", UNKNOWN)

 protected:
  ~SidebarActionCloseFunction() override = default;
  bool ShouldOpen(bool is_open) const override;
};

class SidebarActionToggleFunction : public SidebarActionShowFunction {
 public:
  DECLARE_EXTENSION_FUNCTION("sidebarAction.toggle", UNKNOWN)

 protected:
  ~SidebarActionToggleFunction() override = default;
  bool ShouldOpen(bool is_open) const override;
};

}  // namespace extensions

#endif  // CHROME_BROWSER_EXTENSIONS_API_SIDEBAR_ACTION_SIDEBAR_ACTION_API_H_
