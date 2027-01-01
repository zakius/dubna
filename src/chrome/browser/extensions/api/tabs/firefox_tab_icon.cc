// Copyright 2027 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#include "chrome/browser/extensions/api/tabs/firefox_tab_icon.h"

#include <memory>
#include <optional>
#include <utility>
#include <vector>

#include "base/base64.h"
#include "base/strings/strcat.h"
#include "base/supports_user_data.h"
#include "content/public/browser/favicon_status.h"
#include "content/public/browser/navigation_entry.h"
#include "third_party/skia/include/core/SkBitmap.h"
#include "ui/gfx/codec/png_codec.h"
#include "ui/gfx/image/image.h"
#include "ui/gfx/image/image_skia.h"
#include "ui/gfx/image/image_skia_rep.h"

namespace extensions {

namespace {

// Sharp on a screen of any usual scale.
constexpr float kScale = 2.0f;

// Kept with the tab's page: add-ons ask for all tabs at once, and often.
struct MadeIcon : public base::SupportsUserData::Data {
  uint32_t bitmap_id = 0;
  std::string url;
};
constexpr int kMadeIconKey = 0;

}  // namespace

std::string FirefoxTabIconUrl(content::NavigationEntry& entry) {
  const content::FaviconStatus& icon = entry.GetFavicon();
  // The browser draws an icon in the scale that it is asked for.
  const SkBitmap bitmap =
      icon.image.AsImageSkia().GetRepresentation(kScale).GetBitmap();
  if (bitmap.drawsNothing()) {
    return icon.url.spec();
  }
  const auto* made = static_cast<MadeIcon*>(entry.GetUserData(&kMadeIconKey));
  if (made && made->bitmap_id == bitmap.getGenerationID()) {
    return made->url;
  }
  const std::optional<std::vector<uint8_t>> png =
      gfx::PNGCodec::EncodeBGRASkBitmap(bitmap,
                                        /*discard_transparency=*/false);
  if (!png) {
    return icon.url.spec();
  }
  auto made_icon = std::make_unique<MadeIcon>();
  made_icon->bitmap_id = bitmap.getGenerationID();
  made_icon->url =
      base::StrCat({"data:image/png;base64,", base::Base64Encode(*png)});
  std::string url = made_icon->url;
  entry.SetUserData(&kMadeIconKey, std::move(made_icon));
  return url;
}

bool HasFirefoxTabIconChanged(content::NavigationEntry& entry) {
  const auto* made = static_cast<MadeIcon*>(entry.GetUserData(&kMadeIconKey));
  if (!made) {
    return false;
  }
  const std::string old_url = made->url;
  return FirefoxTabIconUrl(entry) != old_url;
}

}  // namespace extensions
