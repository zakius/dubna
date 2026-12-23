// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#include "extensions/browser/firefox_svg_images.h"

#include <algorithm>
#include <optional>
#include <string>
#include <utility>

#include "base/barrier_callback.h"
#include "base/base64.h"
#include "base/files/file_util.h"
#include "base/files/important_file_writer.h"
#include "base/functional/bind.h"
#include "base/location.h"
#include "base/strings/strcat.h"
#include "base/strings/string_number_conversions.h"
#include "base/strings/string_view_util.h"
#include "base/task/sequenced_task_runner.h"
#include "base/task/thread_pool.h"
#include "base/time/time.h"
#include "content/public/browser/browser_context.h"
#include "content/public/browser/browser_task_traits.h"
#include "content/public/browser/browser_thread.h"
#include "content/public/browser/web_contents.h"
#include "crypto/hash.h"
#include "extensions/common/constants.h"
#include "extensions/common/extension.h"
#include "extensions/common/firefox_add_on.h"
#include "third_party/blink/public/common/web_preferences/web_preferences.h"
#include "third_party/blink/public/mojom/css/preferred_color_scheme.mojom-shared.h"
#include "ui/gfx/codec/png_codec.h"
#include "ui/native_theme/native_theme.h"
#include "url/url_constants.h"

namespace extensions {

namespace {

// In base64, it still fits in a URL (url::kMaxURLChars).
constexpr size_t kMaxSvgBytes = 1024 * 1024;

// The largest side of an image drawn at its own size, a theme's.
constexpr int kMaxOwnSide = 4096;

constexpr base::TimeDelta kTimeout = base::Seconds(5);

bool IsSvgFile(const base::FilePath& path) {
  return path.MatchesExtension(FILE_PATH_LITERAL(".svg"));
}

int MaxSide(const gfx::Size& size) {
  return size.IsEmpty() ? kMaxOwnSide : std::max(size.width(), size.height());
}

// The file of a kept drawing in one colour scheme: an SVG can have other
// colours for a dark one.
base::FilePath KeptFile(const base::FilePath& kept, bool dark) {
  return kept.AddExtensionASCII(dark ? "dark.png" : "light.png");
}

void SaveImage(const base::FilePath& path, const SkBitmap& image) {
  const std::optional<std::vector<uint8_t>> png =
      gfx::PNGCodec::EncodeBGRASkBitmap(image, /*discard_transparency=*/false);
  if (png && base::CreateDirectory(path.DirName())) {
    base::ImportantFileWriter::WriteFileAtomically(path,
                                                   base::as_string_view(*png));
  }
}

}  // namespace

// An SVG file: its kept drawing, or else what it takes to draw it. Neither when
// the file can't be read.
struct FirefoxSvgImages::File {
  SkBitmap image;
  GURL url;
  base::FilePath kept;
};

FirefoxSvgImages::FirefoxSvgImages(content::BrowserContext* context)
    : context_(context),
      folder_(context->GetPath().AppendASCII("Firefox SVG Images")),
      file_task_runner_(base::ThreadPool::CreateSequencedTaskRunner(
          {base::MayBlock(), base::TaskPriority::USER_VISIBLE,
           base::TaskShutdownBehavior::SKIP_ON_SHUTDOWN})) {
  registry_observation_.Observe(ExtensionRegistry::Get(context));
}

FirefoxSvgImages::~FirefoxSvgImages() = default;

// static
bool FirefoxSvgImages::HasSvgFile(
    const Extension& extension,
    const std::vector<ImageLoader::ImageRepresentation>& images) {
  return IsFirefoxAddOn(extension) &&
         std::ranges::any_of(images, [](const auto& image) {
           return IsSvgFile(image.resource.relative_path());
         });
}

void FirefoxSvgImages::LoadFiles(
    const std::vector<ImageLoader::ImageRepresentation>& images,
    ImagesCallback callback) {
  std::vector<size_t> svgs;
  for (size_t i = 0; i < images.size(); ++i) {
    if (IsSvgFile(images[i].resource.relative_path())) {
      svgs.push_back(i);
    }
  }
  using Loaded = std::pair<size_t, SkBitmap>;
  const base::RepeatingCallback<void(Loaded)> on_loaded =
      base::BarrierCallback<Loaded>(
          svgs.size(), base::BindOnce(
                           [](size_t count, ImagesCallback callback,
                              std::vector<Loaded> loaded) {
                             std::vector<SkBitmap> bitmaps(count);
                             for (auto& [index, bitmap] : loaded) {
                               bitmaps[index] = std::move(bitmap);
                             }
                             std::move(callback).Run(std::move(bitmaps));
                           },
                           images.size(), std::move(callback)));
  for (size_t index : svgs) {
    // The install prompt names no size: it scales what it gets.
    gfx::Size size = images[index].desired_size;
    if (size.IsEmpty()) {
      size = gfx::Size(extension_misc::EXTENSION_ICON_LARGE,
                       extension_misc::EXTENSION_ICON_LARGE);
    }
    LoadFile(images[index].resource, size,
             base::BindOnce(
                 [](base::RepeatingCallback<void(Loaded)> on_loaded,
                    size_t index, const SkBitmap& bitmap) {
                   on_loaded.Run(Loaded(index, bitmap));
                 },
                 on_loaded, index));
  }
}

void FirefoxSvgImages::LoadFile(const ExtensionResource& file,
                                const gfx::Size& size,
                                ImageCallback callback) {
  // The colour scheme that the hidden page will have. Should it have another
  // one, the drawing is kept for that one, and this one is drawn again.
  const bool dark =
      ui::NativeTheme::GetInstanceForWeb()->preferred_color_scheme() ==
      ui::NativeTheme::PreferredColorScheme::kDark;
  file_task_runner_->PostTaskAndReplyWithResult(
      FROM_HERE,
      base::BindOnce(&FirefoxSvgImages::ReadFile, file, size, folder_, dark),
      base::BindOnce(&FirefoxSvgImages::OnFileRead, weak_factory_.GetWeakPtr(),
                     file.extension_id(), size, std::move(callback)));
}

void FirefoxSvgImages::LoadDataUrl(const ExtensionId& extension_id,
                                   const GURL& url,
                                   const gfx::Size& size,
                                   ImageCallback callback) {
  if (url.spec().size() > url::kMaxURLChars) {
    base::SequencedTaskRunner::GetCurrentDefault()->PostTask(
        FROM_HERE, base::BindOnce(std::move(callback), SkBitmap()));
    return;
  }
  Queue({extension_id, url, size, base::FilePath(), std::move(callback)});
}

void FirefoxSvgImages::OnExtensionWillBeInstalled(
    content::BrowserContext* browser_context,
    const Extension* extension,
    bool is_update,
    const std::string& old_name) {
  // An update may have other icons.
  DeleteKept(*extension);
}

void FirefoxSvgImages::OnExtensionUninstalled(
    content::BrowserContext* browser_context,
    const Extension* extension,
    UninstallReason reason) {
  DeleteKept(*extension);
}

void FirefoxSvgImages::OnShutdown(ExtensionRegistry* registry) {
  registry_observation_.Reset();
  weak_factory_.InvalidateWeakPtrs();
  timer_.Stop();
  queue_.clear();
  web_contents_.reset();
}

void FirefoxSvgImages::DeleteKept(const Extension& extension) {
  if (IsFirefoxAddOn(extension)) {
    file_task_runner_->PostTask(FROM_HERE,
                                base::GetDeletePathRecursivelyCallback(
                                    folder_.AppendASCII(extension.id())));
  }
}

// static
FirefoxSvgImages::File FirefoxSvgImages::ReadFile(const ExtensionResource& file,
                                                  const gfx::Size& size,
                                                  const base::FilePath& folder,
                                                  bool dark) {
  File result;
  const base::FilePath path = file.GetFilePath();
  std::string svg;
  if (path.empty() ||
      !base::ReadFileToStringWithMaxSize(path, &svg, kMaxSvgBytes)) {
    return result;
  }
  result.kept = folder.AppendASCII(file.extension_id())
                    .AppendASCII(base::StrCat(
                        {base::HexEncodeLower(crypto::hash::Sha256(svg)), "-",
                         size.ToString()}));
  // The browser made this PNG itself, in a folder that no add-on can write to,
  // so it is as safe to decode here as the icons that an install saved again.
  if (const std::optional<std::vector<uint8_t>> png =
          base::ReadFileToBytes(KeptFile(result.kept, dark))) {
    result.image = gfx::PNGCodec::Decode(*png);
  }
  if (result.image.isNull()) {
    result.url = GURL(
        base::StrCat({"data:image/svg+xml;base64,", base::Base64Encode(svg)}));
  }
  return result;
}

void FirefoxSvgImages::OnFileRead(const ExtensionId& extension_id,
                                  const gfx::Size& size,
                                  ImageCallback callback,
                                  File file) {
  if (file.url.is_empty()) {
    std::move(callback).Run(file.image);
    return;
  }
  Queue({extension_id, file.url, size, file.kept, std::move(callback)});
}

void FirefoxSvgImages::Queue(Drawing drawing) {
  if (!registry_observation_.IsObserving()) {
    // The profile is shutting down.
    return;
  }
  queue_.push_back(std::move(drawing));
  if (!busy_) {
    busy_ = true;
    ScheduleNext();
  }
}

void FirefoxSvgImages::ScheduleNext() {
  // Best effort tasks wait until the browser has started.
  content::GetUIThreadTaskRunner({base::TaskPriority::BEST_EFFORT})
      ->PostTask(FROM_HERE, base::BindOnce(&FirefoxSvgImages::DrawNext,
                                           weak_factory_.GetWeakPtr()));
}

void FirefoxSvgImages::DrawNext() {
  if (queue_.empty()) {
    busy_ = false;
    web_contents_.reset();
    return;
  }
  const Drawing& drawing = queue_.front();
  if (!web_contents_ || web_contents_->IsCrashed() ||
      web_contents_extension_id_ != drawing.extension_id) {
    content::WebContents::CreateParams params(context_);
    params.initially_hidden = true;
    // DownloadImage() needs the page's frame, and no navigation makes one here.
    params.desired_renderer_state =
        content::WebContents::CreateParams::kInitializeAndWarmupRendererProcess;
    web_contents_ = content::WebContents::Create(params);
    web_contents_extension_id_ = drawing.extension_id;
  }
  timer_.Start(FROM_HERE, kTimeout, this, &FirefoxSvgImages::OnTimeout);
  web_contents_->DownloadImage(
      drawing.url, /*is_favicon=*/false, /*preferred_size=*/drawing.size,
      /*max_bitmap_size=*/MaxSide(drawing.size), /*bypass_cache=*/true,
      base::BindOnce(&FirefoxSvgImages::OnDrawn, weak_factory_.GetWeakPtr()));
}

void FirefoxSvgImages::OnDrawn(int id,
                               int http_status_code,
                               const GURL& image_url,
                               const std::vector<SkBitmap>& bitmaps,
                               const std::vector<gfx::Size>& sizes) {
  Finish(bitmaps.empty() ? SkBitmap() : bitmaps[0]);
}

void FirefoxSvgImages::OnTimeout() {
  // Its answer, should there be one, is dropped with it.
  web_contents_.reset();
  Finish(SkBitmap());
}

void FirefoxSvgImages::Finish(SkBitmap image) {
  timer_.Stop();
  Drawing drawing = std::move(queue_.front());
  queue_.pop_front();
  const int max_side = MaxSide(drawing.size);
  if (image.width() > max_side || image.height() > max_side) {
    // Only a renderer that was taken over gives this.
    image.reset();
  }
  // The install prompt shows an add-on that may never be installed.
  if (!image.drawsNothing() && !drawing.kept.empty() &&
      ExtensionRegistry::Get(context_)->GetInstalledExtension(
          drawing.extension_id)) {
    const bool dark =
        web_contents_->GetOrCreateWebPreferences().preferred_color_scheme ==
        blink::mojom::PreferredColorScheme::kDark;
    file_task_runner_->PostTask(
        FROM_HERE,
        base::BindOnce(&SaveImage, KeptFile(drawing.kept, dark), image));
  }
  ScheduleNext();
  std::move(drawing.callback).Run(image);
}

}  // namespace extensions
