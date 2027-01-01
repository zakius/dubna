// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#include "extensions/browser/firefox_action_values.h"

#include <cmath>
#include <map>
#include <memory>

#include "base/containers/map_util.h"
#include "extensions/browser/extension_action.h"
#include "extensions/browser/extension_action_icon_factory.h"
#include "extensions/browser/extension_icon_image.h"
#include "extensions/browser/firefox_action_window.h"
#include "extensions/common/api/extension_action/action_info.h"
#include "extensions/common/firefox_add_on.h"
#include "extensions/common/firefox_page_action.h"
#include "extensions/common/firefox_theme_icons.h"
#include "extensions/common/icons/extension_icon_set.h"
#include "ui/gfx/image/image.h"

namespace extensions {

namespace {

// A colour channel's share of the relative luminance (WCAG 2.0).
double Linear(U8CPU channel) {
  double value = channel / 255.0;
  if (value <= 0.03928) {
    return value / 12.92;
  }
  return std::pow((value + 0.055) / 1.055, 2.4);
}

constexpr SkAlpha kStoredTransparent = 1;

// The colour that StoredBadgeColor() made `color` of.
SkColor GivenBadgeColor(const Extension& extension, SkColor color) {
  return IsFirefoxAddOn(extension) && SkColorGetA(color) == kStoredTransparent
             ? SkColorSetA(color, SK_AlphaTRANSPARENT)
             : color;
}

template <class T>
void ClearValue(std::map<int, T>& values,
                const std::map<int, T>& defaults,
                int key) {
  values.erase(key);
  if (key != ExtensionAction::kDefaultTabId) {
    return;
  }
  if (const T* value = base::FindOrNull(defaults, key)) {
    values[key] = *value;
  }
}

}  // namespace

void FirefoxActionValues::Clear(ExtensionAction& action,
                                const ExtensionAction& defaults,
                                Value value,
                                int key) {
  switch (value) {
    case Value::kTitle:
      ClearValue(action.title_, defaults.title_, key);
      break;
    case Value::kPopup:
      ClearValue(action.popup_url_, defaults.popup_url_, key);
      break;
    case Value::kIcon:
      // The manifest's icon isn't in the map: without a value, it shows.
      ClearValue(action.icon_, defaults.icon_, key);
      break;
    case Value::kBadgeBackgroundColor:
      ClearValue(action.badge_background_color_,
                 defaults.badge_background_color_, key);
      break;
    case Value::kBadgeTextColor:
      ClearValue(action.badge_text_color_, defaults.badge_text_color_, key);
      break;
  }
}

SkColor FirefoxActionValues::StoredBadgeColor(const Extension& extension,
                                              SkColor color) {
  return IsFirefoxAddOn(extension) && SkColorGetA(color) == SK_AlphaTRANSPARENT
             ? SkColorSetA(color, kStoredTransparent)
             : color;
}

SkColor FirefoxActionValues::BadgeBackgroundColor(const ExtensionAction& action,
                                                  const Extension& extension,
                                                  int tab_id) {
  const std::map<int, SkColor>& values = action.badge_background_color_;
  // ExtensionActionStorageManager saves an unset global colour as transparent
  // black, and restores it after a restart, so that counts as none.
  const SkColor* global =
      base::FindOrNull(values, ExtensionAction::kDefaultTabId);
  if (!IsFirefoxAddOn(extension) || values.contains(tab_id) ||
      values.contains(FirefoxWindowOfTab(tab_id)) ||
      (global && SkColorGetA(*global) != SK_AlphaTRANSPARENT)) {
    return GivenBadgeColor(extension, action.GetBadgeBackgroundColor(tab_id));
  }
  return SkColorSetARGB(255, 217, 0, 0);
}

SkColor FirefoxActionValues::BadgeTextColor(const ExtensionAction& action,
                                            const Extension& extension,
                                            int tab_id) {
  SkColor color = action.GetBadgeTextColor(tab_id);
  if (!IsFirefoxAddOn(extension) || SkColorGetA(color) != SK_AlphaTRANSPARENT) {
    return GivenBadgeColor(extension, color);
  }
  // Firefox's choice, from WCAG's contrast ratio: black has (L + 0.05) / 0.05,
  // white 1.05 / (L + 0.05).
  SkColor background = BadgeBackgroundColor(action, extension, tab_id);
  double luminance = 0.2126 * Linear(SkColorGetR(background)) +
                     0.7152 * Linear(SkColorGetG(background)) +
                     0.0722 * Linear(SkColorGetB(background));
  if (1.05 * 0.05 < (luminance + 0.05) * (luminance + 0.05)) {
    return SK_ColorBLACK;
  }
  return SK_ColorWHITE;
}

void FirefoxActionValues::SetShowMatches(ExtensionAction& action,
                                         int tab_id,
                                         std::optional<bool> matches) {
  if (matches) {
    action.firefox_show_matches_[tab_id] = *matches;
  } else {
    action.firefox_show_matches_.erase(tab_id);
  }
}

bool FirefoxActionValues::ShowOrHide(ExtensionAction& action,
                                     const Extension& extension,
                                     int tab_id,
                                     bool visible) {
  if (action.action_type() != ActionInfo::Type::kPage ||
      !HasFirefoxShowMatches(extension)) {
    return false;
  }
  action.is_visible_[tab_id] = visible;
  return true;
}

void FirefoxActionValues::SetThemeIcons(ExtensionAction& action,
                                        content::BrowserContext* context,
                                        const Extension& extension,
                                        const ActionInfo& info) {
  const FirefoxThemeIcons icons = GetFirefoxThemeIcons(extension, info);
  if (icons.dark.empty()) {
    return;
  }
  action.default_icon_ = std::make_unique<ExtensionIconSet>(icons.dark);
  action.firefox_light_icon_image_ = std::make_unique<IconImage>(
      context, &extension, icons.light, ExtensionAction::ActionIconSize(),
      ExtensionAction::FallbackIcon().AsImageSkia(), /*observer=*/nullptr);
}

IconImage* FirefoxActionValues::LightIconImage(ExtensionAction& action) {
  return action.firefox_light_icon_image_.get();
}

gfx::Image ExtensionActionIconFactory::GetFirefoxLightIcon(int tab_id) {
  // An icon that the add-on set for the tab is for any text.
  if (!firefox_light_icon_observation_.IsObserving() ||
      !action_->GetExplicitlySetIcon(tab_id).IsEmpty() ||
      !action_->GetDeclarativeIcon(tab_id).IsEmpty()) {
    return gfx::Image();
  }
  return firefox_light_icon_observation_.GetSource()->image();
}

}  // namespace extensions
