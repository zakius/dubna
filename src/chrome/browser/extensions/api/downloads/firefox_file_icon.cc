// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#include "chrome/browser/extensions/api/downloads/firefox_file_icon.h"

#include <algorithm>
#include <memory>
#include <utility>

#include "base/files/file_path.h"
#include "base/functional/bind.h"
#include "base/task/cancelable_task_tracker.h"
#include "chrome/browser/browser_process.h"
#include "chrome/browser/icon_loader.h"
#include "chrome/browser/icon_manager.h"
#include "components/download/public/common/download_item.h"
#include "skia/ext/image_operations.h"
#include "third_party/skia/include/core/SkBitmap.h"
#include "ui/base/webui/web_ui_util.h"
#include "ui/gfx/image/image.h"
#include "ui/gfx/image/image_skia.h"
#include "ui/gfx/image/image_skia_rep.h"
#include "url/gurl.h"

namespace extensions {

namespace {

// The pixels of IconLoader::LARGE on Linux, the largest icon it loads.
constexpr float kLargeIconSize = 48;

IconLoader::IconSize LoadedSize(int size) {
  if (size <= 16) {
    return IconLoader::SMALL;
  }
  return size <= 32 ? IconLoader::NORMAL : IconLoader::LARGE;
}

// `tracker` is what IconManager::LoadIcon() needs to run this: it lives until
// the icon is loaded.
void OnIconLoaded(std::unique_ptr<base::CancelableTaskTracker> tracker,
                  int size,
                  float scale,
                  base::OnceCallback<void(const std::string&)> callback,
                  gfx::Image icon) {
  if (icon.IsEmpty()) {
    std::move(callback).Run(std::string());
    return;
  }
  SkBitmap resized = skia::ImageOperations::Resize(
      icon.ToImageSkia()->GetRepresentation(scale).GetBitmap(),
      skia::ImageOperations::RESIZE_BEST, size, size);
  std::move(callback).Run(webui::GetBitmapDataUrl(resized));
}

}  // namespace

void LoadFirefoxFileIcon(
    const download::DownloadItem& item,
    int size,
    base::OnceCallback<void(const std::string&)> callback) {
  // Firefox's download has its path from the start. Here it comes a moment
  // later, and until then the URL tells the type of the file.
  base::FilePath path = item.GetTargetFilePath();
  if (path.empty()) {
    path = base::FilePath::FromUTF8Unsafe(item.GetURL().ExtractFileName());
  }

  float scale = std::max(1.0f, size / kLargeIconSize);
  auto tracker = std::make_unique<base::CancelableTaskTracker>();
  base::CancelableTaskTracker* tracker_ptr = tracker.get();
  g_browser_process->icon_manager()->LoadIcon(
      path, LoadedSize(size), scale,
      base::BindOnce(&OnIconLoaded, std::move(tracker), size, scale,
                     std::move(callback)),
      tracker_ptr);
}

}  // namespace extensions
