// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#include "chrome/browser/resource_coordinator/firefox_kept_tab.h"

#include <memory>

#include "base/supports_user_data.h"
#include "content/public/browser/web_contents.h"

namespace resource_coordinator {

namespace {

const char kKeptTabKey[] = "firefox_kept_tab";

}  // namespace

void KeepTabWhenDiscarded(content::WebContents& contents) {
  contents.SetUserData(kKeptTabKey,
                       std::make_unique<base::SupportsUserData::Data>());
}

bool KeepsTabWhenDiscarded(const content::WebContents& contents) {
  return contents.GetUserData(kKeptTabKey) != nullptr;
}

}  // namespace resource_coordinator
