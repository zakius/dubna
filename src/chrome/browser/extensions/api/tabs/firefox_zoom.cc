// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#include "chrome/browser/extensions/api/tabs/firefox_zoom.h"

#include <cmath>
#include <utility>

#include "base/memory/scoped_refptr.h"
#include "base/strings/string_number_conversions.h"
#include "base/strings/stringprintf.h"
#include "chrome/browser/extensions/api/tabs/tabs_event_router.h"
#include "chrome/browser/profiles/profile.h"
#include "chrome/common/extensions/api/tabs.h"
#include "components/zoom/zoom_controller.h"
#include "content/public/browser/web_contents.h"
#include "extensions/browser/event_router.h"
#include "third_party/blink/public/common/page/page_zoom.h"

namespace extensions {

namespace {

// Firefox's zoom.minPercent and zoom.maxPercent.
constexpr double kFirefoxMinimumZoom = 0.3;
constexpr double kFirefoxMaximumZoom = 5;

}  // namespace

double FirefoxZoomFactor(double zoom_level) {
  return std::round(blink::ZoomLevelToZoomFactor(zoom_level) * 100) / 100;
}

double FirefoxTabZoomFactor(content::WebContents& contents) {
  const auto* controller = zoom::ZoomController::FromWebContents(&contents);
  return controller ? FirefoxZoomFactor(controller->GetZoomLevel()) : 1;
}

std::optional<std::string> FirefoxZoomError(double zoom_factor) {
  // 0 is the default zoom.
  if (zoom_factor == 0 || (zoom_factor >= kFirefoxMinimumZoom &&
                           zoom_factor <= kFirefoxMaximumZoom)) {
    return std::nullopt;
  }
  return base::StringPrintf(
      "Zoom value %s out of range (must be between %s and %s)",
      base::NumberToString(zoom_factor),
      base::NumberToString(kFirefoxMinimumZoom),
      base::NumberToString(kFirefoxMaximumZoom));
}

std::optional<double> TabsEventRouter::TabEntry::SetFirefoxZoomFactor(
    double zoom_factor) {
  const double old_zoom_factor =
      std::exchange(firefox_zoom_factor_, zoom_factor);
  if (old_zoom_factor == zoom_factor) {
    return std::nullopt;
  }
  return old_zoom_factor;
}

void TabsEventRouter::SendFirefoxZoomChange(
    content::WebContents& contents,
    api::tabs::OnZoomChange::ZoomChangeInfo info) {
  const auto* controller = zoom::ZoomController::FromWebContents(&contents);
  TabEntry* entry = GetTabEntry(contents);
  if (!controller || !entry) {
    return;
  }
  const double zoom_factor = FirefoxZoomFactor(controller->GetZoomLevel());
  const std::optional<double> old_zoom_factor =
      entry->SetFirefoxZoomFactor(zoom_factor);
  if (!old_zoom_factor) {
    return;
  }
  info.old_zoom_factor = *old_zoom_factor;
  info.new_zoom_factor = zoom_factor;
  info.zoom_settings.default_zoom_factor =
      FirefoxZoomFactor(controller->GetDefaultZoomLevel());
  DispatchEvent(
      Profile::FromBrowserContext(contents.GetBrowserContext()),
      events::TABS_ON_ZOOM_CHANGE, api::tabs::OnZoomChange::kEventName,
      base::MakeRefCounted<EventArgs>(api::tabs::OnZoomChange::Create(info)),
      EventRouter::UserGestureState::kUnknown,
      FirefoxTabStatus::Audience::kFirefoxAddOns);
}

}  // namespace extensions
