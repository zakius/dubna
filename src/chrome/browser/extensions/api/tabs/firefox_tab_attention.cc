// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#include "chrome/browser/extensions/api/tabs/firefox_tab_attention.h"

#include "chrome/browser/ui/tab_ui_helper.h"
#include "components/tabs/public/tab_interface.h"

namespace extensions {

bool FirefoxTabNeedsAttention(const tabs::TabInterface& tab) {
  const TabUIHelper* helper = TabUIHelper::From(&tab);
  return helper && helper->needs_attention() && !tab.IsActivated();
}

}  // namespace extensions
