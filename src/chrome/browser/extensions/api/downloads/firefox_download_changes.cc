// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#include "chrome/browser/extensions/api/downloads/firefox_download_changes.h"

#include <algorithm>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>

#include "base/functional/bind.h"
#include "base/supports_user_data.h"
#include "chrome/browser/extensions/api/downloads/firefox_download_state.h"
#include "chrome/browser/extensions/api/downloads/firefox_remove_file.h"
#include "components/download/public/common/download_item.h"
#include "content/public/browser/download_item_utils.h"
#include "extensions/browser/extension_registry.h"
#include "extensions/common/extension.h"
#include "extensions/common/firefox_add_on.h"
#include "extensions/common/mojom/api_permission_id.mojom-shared.h"
#include "extensions/common/permissions/permissions_data.h"
#include "net/http/http_response_headers.h"
#include "url/gurl.h"

namespace extensions {

namespace {

const char kSeenStateKey = 0;

// DownloadItem user data: the FirefoxDownloadState() that
// TakeFirefoxDownloadChanges() saw last.
struct SeenState : public base::SupportsUserData::Data {
  base::DictValue state;
  // Firefox add-ons don't know the download yet.
  bool waits_for_name = false;
};

SeenState* GetSeenState(download::DownloadItem& item) {
  return static_cast<SeenState*>(item.GetUserData(&kSeenStateKey));
}

// Whether `item` is new and will have its name soon. A Firefox add-on's own
// download() has no answer from the server yet, and its event doesn't wait for
// that, as in Firefox.
bool IsWithoutName(const download::DownloadItem& item) {
  return item.GetState() == download::DownloadItem::IN_PROGRESS &&
         item.GetTargetFilePath().empty() &&
         (item.GetResponseHeaders() || !item.GetURL().SchemeIsHTTPOrHTTPS());
}

// Adds the event for the change from `previous` to `current`, if Firefox has
// one, to `events`.
void AddEvent(const download::DownloadItem& item,
              const base::DictValue& previous,
              const base::DictValue& current,
              std::vector<base::DictValue>& events) {
  base::DictValue event;
  for (std::string_view field :
       {"state", "paused", "canResume", "error", "exists"}) {
    // Firefox has null for no value.
    const base::Value* old_value = previous.Find(field);
    const base::Value* new_value = current.Find(field);
    base::Value before = old_value ? old_value->Clone() : base::Value();
    base::Value after = new_value ? new_value->Clone() : base::Value();
    if (before == after) {
      continue;
    }
    if (field == "exists" && IsFirefoxRemovedFile(item)) {
      continue;
    }
    base::DictValue change;
    change.Set("previous", std::move(before));
    change.Set("current", std::move(after));
    event.Set(field, std::move(change));
  }
  if (!event.empty()) {
    event.Set("id", static_cast<int>(item.GetId()));
    events.push_back(std::move(event));
  }
}

bool IsForFirefoxAddOns(bool firefox_add_ons,
                        content::BrowserContext* browser_context,
                        mojom::ContextType target_context,
                        const Extension* extension,
                        const base::DictValue* listener_filter,
                        std::optional<base::ListValue>& event_args_out,
                        mojom::EventFilteringInfoPtr& event_filtering_info_out,
                        bool* dispatch_separate_event_out) {
  return (extension && IsFirefoxAddOn(*extension)) == firefox_add_ons;
}

bool WillDispatchCreated(const base::DictValue& firefox_item,
                         content::BrowserContext* browser_context,
                         mojom::ContextType target_context,
                         const Extension* extension,
                         const base::DictValue* listener_filter,
                         std::optional<base::ListValue>& event_args_out,
                         mojom::EventFilteringInfoPtr& event_filtering_info_out,
                         bool* dispatch_separate_event_out) {
  if (extension && IsFirefoxAddOn(*extension)) {
    event_args_out.emplace();
    event_args_out->Append(firefox_item.Clone());
  }
  return true;
}

// Whether a Firefox add-on may get the events of `item`. Without one nothing is
// built or kept for the item: the browser makes one of each download in its
// history, and a running download changes twice a second.
bool MayNotifyFirefoxAddOn(const download::DownloadItem& item) {
  return std::ranges::any_of(
      ExtensionRegistry::Get(
          content::DownloadItemUtils::GetBrowserContext(&item))
          ->enabled_extensions(),
      [](const auto& extension) {
        return IsFirefoxAddOn(*extension) &&
               extension->permissions_data()->HasAPIPermission(
                   mojom::APIPermissionID::kDownloads);
      });
}

}  // namespace

std::vector<base::DictValue> TakeFirefoxDownloadChanges(
    download::DownloadItem& item) {
  std::vector<base::DictValue> events;
  if (!MayNotifyFirefoxAddOn(item)) {
    item.RemoveUserData(&kSeenStateKey);
    return events;
  }
  base::DictValue current = FirefoxDownloadState(item);
  SeenState* seen = GetSeenState(item);
  if (seen && seen->waits_for_name) {
    return events;
  }
  if (!seen) {
    auto first = std::make_unique<SeenState>();
    first->state = std::move(current);
    item.SetUserData(&kSeenStateKey, std::move(first));
    return events;
  }

  base::DictValue previous = std::move(seen->state);
  seen->state = current.Clone();

  // Firefox's pause() and cancel() both stop the download first, which it
  // reports as a pause, then set the error. cancel() then drops the data, and
  // with it the pause.
  const std::string* error = current.FindString("error");
  if (*previous.FindString("state") == "in_progress" && error &&
      *error == "USER_CANCELED") {
    base::DictValue stopped = previous.Clone();
    stopped.Set("state", "interrupted");
    stopped.Set("paused", true);
    stopped.Set("canResume", true);
    AddEvent(item, previous, stopped, events);

    previous = stopped.Clone();
    stopped.Set("error", *error);
    AddEvent(item, previous, stopped, events);
    previous = std::move(stopped);
  }
  AddEvent(item, previous, current, events);
  return events;
}

Event::WillDispatchCallback ForFirefoxAddOns(bool firefox_add_ons) {
  return base::BindRepeating(&IsForFirefoxAddOns, firefox_add_ons);
}

Event::WillDispatchCallback FirefoxDownloadCreatedCallback(
    download::DownloadItem& item,
    const base::DictValue& chromium_item) {
  if (!MayNotifyFirefoxAddOn(item)) {
    return Event::WillDispatchCallback();
  }
  if (SeenState* seen = GetSeenState(item); seen && IsWithoutName(item)) {
    seen->waits_for_name = true;
    return ForFirefoxAddOns(false);
  }
  return base::BindRepeating(&WillDispatchCreated,
                             FirefoxDownloadItem(item, chromium_item.Clone()));
}

bool TakeFirefoxDownloadCreated(download::DownloadItem& item) {
  SeenState* seen = GetSeenState(item);
  if (!seen || !seen->waits_for_name || IsWithoutName(item)) {
    return false;
  }
  seen->waits_for_name = false;
  seen->state = FirefoxDownloadState(item);
  return true;
}

}  // namespace extensions
