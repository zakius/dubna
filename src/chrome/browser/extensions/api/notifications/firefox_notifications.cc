// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#include "chrome/browser/extensions/api/notifications/firefox_notifications.h"

#include <map>
#include <memory>
#include <utility>

#include "base/functional/bind.h"
#include "base/location.h"
#include "base/memory/scoped_refptr.h"
#include "base/memory/weak_ptr.h"
#include "base/supports_user_data.h"
#include "base/task/sequenced_task_runner.h"
#include "chrome/browser/extensions/api/notifications/extension_notification_display_helper.h"
#include "chrome/browser/extensions/api/notifications/extension_notification_display_helper_factory.h"
#include "chrome/browser/profiles/profile.h"
#include "extensions/browser/event_router.h"
#include "extensions/common/extension.h"
#include "extensions/common/extension_id.h"
#include "extensions/common/firefox_add_on.h"

namespace extensions {

namespace {

using api::notifications::TemplateType;

// The options of the profile's notifications, by their scoped ID.
struct ShownOptions : public base::SupportsUserData::Data {
  std::map<std::string, base::DictValue> by_id;
};

std::map<std::string, base::DictValue>& GetShownOptions(Profile& profile) {
  static constexpr char kKey[] = "firefox_notifications";
  if (!profile.GetUserData(&kKey)) {
    profile.SetUserData(&kKey, std::make_unique<ShownOptions>());
  }
  return static_cast<ShownOptions*>(profile.GetUserData(&kKey))->by_id;
}

bool IsShown(Profile& profile, const std::string& scoped_id) {
  return ExtensionNotificationDisplayHelperFactory::GetForProfile(&profile)
      ->GetByNotificationId(scoped_id);
}

void DispatchOnShown(base::WeakPtr<Profile> profile,
                     const ExtensionId& extension_id,
                     const std::string& notification_id,
                     const std::string& scoped_id) {
  if (!profile || !IsShown(*profile, scoped_id)) {
    return;
  }
  EventRouter::Get(profile.get())
      ->DispatchEventToExtension(
          extension_id,
          std::make_unique<Event>(
              events::FOR_TEST, api::notifications::OnShown::kEventName,
              base::MakeRefCounted<EventArgs>(
                  api::notifications::OnShown::Create(notification_id))));
}

}  // namespace

bool PrepareFirefoxNotification(
    const Extension& extension,
    api::notifications::NotificationOptions& options) {
  if (!IsFirefoxAddOn(extension)) {
    return false;
  }
  if (!options.icon_url) {
    options.icon_url.emplace();
  }
  // Chromium refuses a priority below the default.
  if (options.priority && *options.priority < 0) {
    options.priority.reset();
  }
  if (options.type == TemplateType::kImage && !options.image_bitmap) {
    options.type = TemplateType::kBasic;
  }
  if (options.type == TemplateType::kList &&
      (!options.items || options.items->empty())) {
    options.type = TemplateType::kBasic;
  }
  if (options.type != TemplateType::kImage) {
    options.image_bitmap.reset();
  }
  if (options.type != TemplateType::kList) {
    options.items.reset();
  }
  if (options.type != TemplateType::kProgress) {
    options.progress.reset();
  }
  return true;
}

void OnFirefoxNotificationShown(Profile& profile,
                                const Extension& extension,
                                const std::string& notification_id,
                                const std::string& scoped_id,
                                const base::ListValue& args) {
  if (!IsFirefoxAddOn(extension)) {
    return;
  }
  std::map<std::string, base::DictValue>& shown = GetShownOptions(profile);
  std::erase_if(shown, [&profile](const auto& entry) {
    return !IsShown(profile, entry.first);
  });
  base::DictValue options = args[1].GetDict().Clone();
  // The renderer adds the images to the options.
  for (const char* image : {"iconBitmap", "appIconMaskBitmap", "imageBitmap"}) {
    options.Remove(image);
  }
  if (base::ListValue* buttons = options.FindList("buttons")) {
    for (base::Value& button : *buttons) {
      button.GetDict().Remove("iconBitmap");
    }
  }
  shown.insert_or_assign(scoped_id, std::move(options));

  base::SequencedTaskRunner::GetCurrentDefault()->PostTask(
      FROM_HERE, base::BindOnce(&DispatchOnShown, profile.GetWeakPtr(),
                                extension.id(), notification_id, scoped_id));
}

base::Value GetAllValueOfNotification(Profile& profile,
                                      const Extension& extension,
                                      const std::string& scoped_id) {
  if (IsFirefoxAddOn(extension)) {
    const std::map<std::string, base::DictValue>& shown =
        GetShownOptions(profile);
    if (auto it = shown.find(scoped_id); it != shown.end()) {
      return base::Value(it->second.Clone());
    }
  }
  return base::Value(true);
}

}  // namespace extensions
