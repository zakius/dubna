// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#include "chrome/browser/extensions/api/downloads/firefox_download_changes.h"

#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>

#include "base/functional/bind.h"
#include "base/supports_user_data.h"
#include "components/download/public/common/download_item.h"
#include "extensions/common/firefox_add_on.h"

namespace extensions {

namespace {

// DownloadItem user data: downloads.removeFile() was called for it.
const char kRemoveFileKey = 0;

// Copies the change of `field` in `delta`, if it has one, to `changes`.
// Chromium leaves out a side without a value, where Firefox has null. It also
// leaves out `previous` when it didn't follow the download until now, and then
// reports every field: `initial`, the field's value in a new download, tells
// which of them changed.
void CopyChange(const base::DictValue& delta,
                std::string_view field,
                base::Value initial,
                base::DictValue& changes) {
  const base::DictValue* change = delta.FindDict(field);
  if (!change) {
    return;
  }
  const base::Value* previous = change->Find("previous");
  const base::Value* current = change->Find("current");
  base::Value firefox_previous =
      previous ? previous->Clone() : std::move(initial);
  base::Value firefox_current = current ? current->Clone() : base::Value();
  if (firefox_previous == firefox_current) {
    return;
  }
  base::DictValue firefox_change;
  firefox_change.Set("previous", std::move(firefox_previous));
  firefox_change.Set("current", std::move(firefox_current));
  changes.Set(field, std::move(firefox_change));
}

// Firefox's event for Chromium's `delta`, empty if Firefox has none.
base::DictValue FirefoxChanges(const download::DownloadItem& item,
                               const base::DictValue& delta) {
  base::DictValue changes;
  CopyChange(delta, "state", base::Value("in_progress"), changes);
  CopyChange(delta, "paused", base::Value(false), changes);
  CopyChange(delta, "canResume", base::Value(false), changes);
  CopyChange(delta, "error", base::Value(), changes);

  // In Firefox the file exists once the download completes. In Chromium it
  // exists from the start, so only its removal is a change there.
  const std::string* state = delta.FindStringByDottedPath("state.current");
  if (state && *state == "complete") {
    base::DictValue exists;
    exists.Set("previous", false);
    exists.Set("current", true);
    changes.Set("exists", std::move(exists));
  } else if (item.GetFileExternallyRemoved() &&
             !item.GetUserData(&kRemoveFileKey)) {
    CopyChange(delta, "exists", base::Value(true), changes);
  }

  if (!changes.empty()) {
    changes.Set("id", delta.Find("id")->Clone());
  }
  return changes;
}

bool WillDispatchFirefoxDownloadChange(
    const base::DictValue& changes,
    content::BrowserContext* browser_context,
    mojom::ContextType target_context,
    const Extension* extension,
    const base::DictValue* listener_filter,
    std::optional<base::ListValue>& event_args_out,
    mojom::EventFilteringInfoPtr& event_filtering_info_out,
    bool* dispatch_separate_event_out) {
  if (!extension || !IsFirefoxAddOn(*extension)) {
    return true;
  }
  if (changes.empty()) {
    return false;
  }
  event_args_out.emplace();
  event_args_out->Append(changes.Clone());
  return true;
}

}  // namespace

Event::WillDispatchCallback FirefoxDownloadChangeCallback(
    const download::DownloadItem& item,
    const base::DictValue& delta) {
  return base::BindRepeating(&WillDispatchFirefoxDownloadChange,
                             FirefoxChanges(item, delta));
}

void NoteFirefoxRemoveFile(download::DownloadItem& item) {
  item.SetUserData(&kRemoveFileKey,
                   std::make_unique<base::SupportsUserData::Data>());
}

}  // namespace extensions
