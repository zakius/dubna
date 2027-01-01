// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#include "chrome/browser/extensions/api/tabs/firefox_tab_capture.h"

#include <algorithm>
#include <cstdint>
#include <memory>
#include <utility>
#include <vector>

#include "base/barrier_closure.h"
#include "base/base64.h"
#include "base/functional/bind.h"
#include "base/functional/callback.h"
#include "base/functional/callback_helpers.h"
#include "base/location.h"
#include "base/memory/ref_counted.h"
#include "base/memory/weak_ptr.h"
#include "base/strings/strcat.h"
#include "base/task/bind_post_task.h"
#include "base/task/sequenced_task_runner.h"
#include "base/task/thread_pool.h"
#include "base/time/time.h"
#include "base/unguessable_token.h"
#include "chrome/browser/extensions/api/tabs/tabs_constants.h"
#include "components/paint_preview/browser/compositor_utils.h"
#include "components/paint_preview/browser/paint_preview_client.h"
#include "components/paint_preview/common/capture_result.h"
#include "components/paint_preview/common/mojom/paint_preview_recorder.mojom.h"
#include "components/paint_preview/common/recording_map.h"
#include "components/paint_preview/public/paint_preview_compositor_client.h"
#include "components/paint_preview/public/paint_preview_compositor_service.h"
#include "components/services/paint_preview_compositor/public/mojom/paint_preview_compositor.mojom.h"
#include "components/sessions/content/session_tab_helper.h"
#include "components/sessions/core/session_id.h"
#include "components/viz/common/frame_sinks/copy_output_result.h"
#include "components/zoom/zoom_controller.h"
#include "content/public/browser/browser_thread.h"
#include "content/public/browser/navigation_controller.h"
#include "content/public/browser/navigation_handle.h"
#include "content/public/browser/render_frame_host.h"
#include "content/public/browser/render_widget_host_view.h"
#include "content/public/browser/visibility.h"
#include "content/public/browser/web_contents.h"
#include "content/public/browser/web_contents_observer.h"
#include "extensions/browser/extensions_browser_client.h"
#include "extensions/common/extension.h"
#include "extensions/common/mojom/api_permission_id.mojom-shared.h"
#include "extensions/common/permissions/permission_set.h"
#include "extensions/common/permissions/permissions_data.h"
#include "extensions/common/url_pattern.h"
#include "mojo/public/cpp/base/proto_wrapper.h"
#include "third_party/blink/public/common/page/page_zoom.h"
#include "third_party/skia/include/core/SkBitmap.h"
#include "third_party/skia/include/core/SkCanvas.h"
#include "third_party/skia/include/core/SkColor.h"
#include "third_party/skia/include/core/SkImage.h"
#include "third_party/skia/include/core/SkPaint.h"
#include "third_party/skia/include/core/SkRect.h"
#include "third_party/skia/include/core/SkSamplingOptions.h"
#include "third_party/skia/include/effects/SkImageFilters.h"
#include "ui/gfx/codec/jpeg_codec.h"
#include "ui/gfx/codec/png_codec.h"
#include "ui/gfx/geometry/point.h"
#include "ui/gfx/geometry/point_conversions.h"
#include "ui/gfx/geometry/point_f.h"
#include "ui/gfx/geometry/rect.h"
#include "ui/gfx/geometry/rect_f.h"
#include "ui/gfx/geometry/size.h"
#include "ui/gfx/geometry/size_conversions.h"
#include "ui/gfx/geometry/size_f.h"
#include "url/gurl.h"
#include "url/origin.h"
#include "url/scheme_host_port.h"
#include "url/url_constants.h"

namespace extensions {

namespace {

using api::extension_types::ImageDetails;
using api::extension_types::ImageFormat;
using paint_preview::mojom::PaintPreviewCompositor;

constexpr char kCaptureFailedError[] = "Failed to capture tab";
constexpr int kDefaultJpegQuality = 92;

// Firefox's limits for a canvas, which a capture is drawn on.
constexpr int kMaxSide = 32767;
constexpr int64_t kMaxBytes = 500'000'000;

// How long the compositor's process stays after a capture. An add-on that
// captures a long page or many tabs makes one capture after the other.
constexpr base::TimeDelta kCompositorLinger = base::Seconds(30);

// How long a capture waits for the page's frames, which may be busy.
constexpr base::TimeDelta kMaxFrameWait = base::Seconds(1);

// The utility process that draws recorded pages, shared by the captures that
// run at the same time. It lives as long as something holds this.
class CompositorProcess : public base::RefCounted<CompositorProcess> {
 public:
  CompositorProcess() : service_(nullptr, base::OnTaskRunnerDeleter(nullptr)) {
    service_ = paint_preview::StartCompositorService(base::BindOnce(
        &CompositorProcess::OnDisconnected, weak_factory_.GetWeakPtr()));
    current_ = this;
  }
  CompositorProcess(const CompositorProcess&) = delete;
  CompositorProcess& operator=(const CompositorProcess&) = delete;

  static scoped_refptr<CompositorProcess> Get() {
    return current_ ? base::WrapRefCounted(current_)
                    : base::MakeRefCounted<CompositorProcess>();
  }

  paint_preview::PaintPreviewCompositorService& service() { return *service_; }

 private:
  friend class base::RefCounted<CompositorProcess>;
  ~CompositorProcess() { OnDisconnected(); }

  // The process is gone, so the next capture starts another.
  void OnDisconnected() {
    if (current_ == this) {
      current_ = nullptr;
    }
  }

  static CompositorProcess* current_;

  std::unique_ptr<paint_preview::PaintPreviewCompositorService,
                  base::OnTaskRunnerDeleter>
      service_;
  base::WeakPtrFactory<CompositorProcess> weak_factory_{this};
};

// static
CompositorProcess* CompositorProcess::current_ = nullptr;

// `image` as Firefox gives a page that the add-on may not read: at most 300
// pixels wide and high, blurred, and with what a poor JPEG loses, which makes
// the blur harder to undo. Unlike in Firefox, a smaller one isn't enlarged
// first: text in a tiny window would stay readable. Null if that fails.
SkBitmap BlurImage(const SkBitmap& image) {
  constexpr float kMaxBlurredSide = 300;
  constexpr float kBlurRadius = 5;
  constexpr int kBlurredJpegQuality = 20;

  const float scale = std::min(
      1.f, kMaxBlurredSide / std::max(image.width(), image.height()));
  gfx::Size size = gfx::ScaleToRoundedSize(
      gfx::Size(image.width(), image.height()), scale);
  size.SetToMax(gfx::Size(1, 1));
  SkBitmap blurred;
  if (!blurred.tryAllocN32Pixels(size.width(), size.height(),
                                 /*isOpaque=*/true)) {
    return SkBitmap();
  }
  blurred.eraseColor(SK_ColorWHITE);
  SkPaint paint;
  paint.setImageFilter(
      SkImageFilters::Blur(kBlurRadius, kBlurRadius, /*input=*/nullptr));
  SkCanvas(blurred).drawImageRect(
      image.asImage(), SkRect::MakeWH(size.width(), size.height()),
      SkSamplingOptions(SkFilterMode::kLinear, SkMipmapMode::kLinear), &paint);

  const std::optional<std::vector<uint8_t>> jpeg =
      gfx::JPEGCodec::Encode(blurred, kBlurredJpegQuality);
  return jpeg ? gfx::JPEGCodec::Decode(*jpeg) : SkBitmap();
}

// `drawn` at `position` on a white image of `size`, blurred if `blur`, as a
// data: URL. Firefox also draws on white, which shows where the captured area
// leaves the page.
FirefoxTabCapture EncodeImage(const SkBitmap& drawn,
                              const gfx::Point& position,
                              const gfx::Size& size,
                              bool blur,
                              ImageFormat format,
                              int quality) {
  SkBitmap image;
  if (!image.tryAllocN32Pixels(size.width(), size.height(),
                               /*isOpaque=*/true)) {
    return base::unexpected(kCaptureFailedError);
  }
  image.eraseColor(SK_ColorWHITE);
  if (!drawn.drawsNothing()) {
    SkCanvas(image).drawImage(drawn.asImage(), position.x(), position.y());
  }
  if (blur) {
    image = BlurImage(image);
    if (image.drawsNothing()) {
      return base::unexpected(kCaptureFailedError);
    }
  }

  const bool jpeg = format == ImageFormat::kJpeg;
  const std::optional<std::vector<uint8_t>> encoded =
      jpeg ? gfx::JPEGCodec::Encode(image, quality)
           : gfx::PNGCodec::EncodeBGRASkBitmap(image,
                                               /*discard_transparency=*/true);
  if (!encoded) {
    return base::unexpected(kCaptureFailedError);
  }
  return base::ok(
      base::StrCat({jpeg ? "data:image/jpeg;base64," : "data:image/png;base64,",
                    base::Base64Encode(*encoded)}));
}

// One capture. What it waits for holds it: the page's renderer, the compositor
// and the thread that encodes the image. When one of them goes away, it drops
// its callback, and so the capture ends and its destructor answers.
class TabCapture : public base::RefCountedThreadSafe<
                       TabCapture,
                       content::BrowserThread::DeleteOnUIThread> {
 public:
  TabCapture(const std::optional<ImageDetails>& details,
             bool blur,
             base::OnceCallback<void(FirefoxTabCapture)> callback)
      : callback_(std::move(callback)),
        blur_(blur),
        compositor_(nullptr, base::OnTaskRunnerDeleter(nullptr)) {
    if (!details) {
      return;
    }
    if (details->format != ImageFormat::kNone) {
      format_ = details->format;
    }
    quality_ = details->quality.value_or(kDefaultJpegQuality);
    scale_ = details->scale;
    // Firefox heeds `resetScrollPosition` only for Mozilla's own add-ons.
    if (details->rect) {
      rect_ = gfx::RectF(details->rect->x, details->rect->y,
                         details->rect->width, details->rect->height);
    }
  }
  TabCapture(const TabCapture&) = delete;
  TabCapture& operator=(const TabCapture&) = delete;

  void Start(content::WebContents& contents) {
    content::RenderFrameHost* frame = contents.GetPrimaryMainFrame();
    content::RenderWidgetHostView* view = contents.GetRenderWidgetHostView();
    // A frame has no embedding token until its first page is there.
    if (!view || !frame->IsRenderFrameLive() || !frame->GetEmbeddingToken() ||
        contents.GetController().NeedsReload() ||
        view->GetVisibleViewportSize().IsEmpty()) {
      Answer(base::unexpected(kFirefoxInvisibleTabError));
      return;
    }
    // Small areas, put together, would show more than an image of the page.
    if (blur_ && rect_) {
      blur_ = false;
      size_ = gfx::Size(1, 1);
      Encode(gfx::Point(), SkBitmap());
      return;
    }

    const float screen_scale = view->GetDeviceScaleFactor();
    // A blurred image has at most one pixel per CSS pixel (BlurImage()).
    const float scale = blur_ ? 1 : scale_.value_or(screen_scale);
    // The recording is in the screen's pixels.
    drawing_scale_ = scale / screen_scale;
    if (rect_) {
      rect_->Scale(scale * ZoomFactor(contents));
      size_ = gfx::ToRoundedSize(rect_->size());
    } else {
      size_ = gfx::ScaleToRoundedSize(view->GetVisibleViewportSize(), scale);
    }
    if (size_.IsEmpty() || size_.width() > kMaxSide ||
        size_.height() > kMaxSide ||
        int64_t{4} * size_.width() * size_.height() > kMaxBytes) {
      Answer(base::unexpected("Invalid size for a capture"));
      return;
    }

    // What the user sees is there already, also a video or a canvas, which a
    // recording may lack. A larger scale has to be drawn anew to be sharp.
    if (!rect_ && scale <= screen_scale &&
        contents.GetVisibility() == content::Visibility::VISIBLE &&
        view->IsSurfaceAvailableForCopy()) {
      page_ = frame->GetEmbeddingToken();
      // Waits for what the add-on has just changed, the zoom or the scroll
      // position, to be there too, as Firefox would draw it, and for frames of
      // other sites that have just loaded.
      const std::vector<content::RenderFrameHost*> frames = DrawnFrames(*frame);
      const auto copy =
          base::BindRepeating(&TabCapture::CopySurface, this,
                              contents.GetWeakPtr(),
                              // Unscaled, the image is the surface as it is.
                              scale == screen_scale ? gfx::Size() : size_);
      // A frame is in the page's picture only once the page has been drawn with
      // it, so the page is waited for once more.
      const base::RepeatingClosure drawn = base::BarrierClosure(
          frames.size(),
          frames.size() == 1
              ? copy
              : base::BindRepeating(&TabCapture::WaitForPage, this,
                                    contents.GetWeakPtr(), copy));
      for (content::RenderFrameHost* each : frames) {
        each->InsertVisualStateCallback(base::IgnoreArgs<bool>(drawn));
      }
      base::SequencedTaskRunner::GetCurrentDefault()->PostDelayedTask(
          FROM_HERE, copy, kMaxFrameWait);
      return;
    }
    Record(contents);
  }

 private:
  friend struct content::BrowserThread::DeleteOnThread<
      content::BrowserThread::UI>;
  friend class base::DeleteHelper<TabCapture>;

  ~TabCapture() {
    if (callback_) {
      Answer(base::unexpected(kCaptureFailedError));
    }
  }

  static float ZoomFactor(content::WebContents& contents) {
    auto* zoom = zoom::ZoomController::FromWebContents(&contents);
    // An Android page may have no zoom controller.
    return zoom ? blink::ZoomLevelToZoomFactor(zoom->GetZoomLevel()) : 1;
  }

  // The page and the frames in its viewport that have a process of their own,
  // and so draw on their own.
  static std::vector<content::RenderFrameHost*> DrawnFrames(
      content::RenderFrameHost& page) {
    std::vector<content::RenderFrameHost*> frames;
    const gfx::Rect viewport = page.GetView()->GetViewBounds();
    page.ForEachRenderFrameHost([&](content::RenderFrameHost* frame) {
      content::RenderWidgetHostView* const view = frame->GetView();
      if (view && view->IsShowing() &&
          view->GetViewBounds().Intersects(viewport) &&
          (!frame->GetParent() || frame->GetParent()->GetView() != view)) {
        frames.push_back(frame);
      }
    });
    return frames;
  }

  void WaitForPage(base::WeakPtr<content::WebContents> contents,
                   const base::RepeatingClosure& drawn) {
    if (ShowsSamePage(contents.get())) {
      contents->GetPrimaryMainFrame()->InsertVisualStateCallback(
          base::IgnoreArgs<bool>(drawn));
    }
  }

  void CopySurface(base::WeakPtr<content::WebContents> contents,
                   const gfx::Size& image_size) {
    if (copied_ || !ShowsSamePage(contents.get())) {
      return;
    }
    copied_ = true;
    contents->GetRenderWidgetHostView()->CopyFromSurface(
        gfx::Rect(), image_size, base::TimeDelta(),
        base::BindPostTaskToCurrentDefault(
            base::BindOnce(&TabCapture::OnSurfaceCopied, this, contents)));
  }

  // Whether the page that the add-on may capture is still there: it may have no
  // access to the next one.
  bool ShowsSamePage(content::WebContents* contents) const {
    return contents && contents->GetPrimaryMainFrame()->IsRenderFrameLive() &&
           contents->GetPrimaryMainFrame()->GetEmbeddingToken() == page_;
  }

  void OnSurfaceCopied(base::WeakPtr<content::WebContents> contents,
                       const content::CopyFromSurfaceResult& result) {
    if (result.has_value() && !result->bitmap.drawsNothing()) {
      size_ = gfx::Size(result->bitmap.width(), result->bitmap.height());
      Encode(gfx::Point(), result->bitmap);
    } else if (ShowsSamePage(contents.get())) {
      Record(*contents);
    }
  }

  // Records how the page is drawn, with its frames, as for a print. This works
  // in a background tab too.
  void Record(content::WebContents& contents) {
    process_ = CompositorProcess::Get();
    // Keeps the renderer of a background tab at work, unknown to the page.
    capturing_ = contents.IncrementCapturerCount(
        gfx::Size(), /*stay_hidden=*/true, /*stay_awake=*/false,
        /*is_activity=*/false);
    paint_preview::PaintPreviewClient::CreateForWebContents(&contents);
    paint_preview::PaintPreviewClient::PaintPreviewParams params(
        paint_preview::RecordingPersistence::kMemoryBuffer);
    params.inner.is_main_frame = true;
    params.inner.capture_links = false;
    params.inner.max_capture_size = 0;
    paint_preview::PaintPreviewClient::FromWebContents(&contents)
        ->CapturePaintPreview(std::move(params), contents.GetPrimaryMainFrame(),
                              base::BindOnce(&TabCapture::OnRecorded, this));
  }

  void OnRecorded(base::UnguessableToken,
                  paint_preview::mojom::PaintPreviewStatus,
                  std::unique_ptr<paint_preview::CaptureResult> result) {
    capturing_.RunAndReset();
    if (!result || !result->capture_success) {
      Answer(base::unexpected(kCaptureFailedError));
      return;
    }
    const paint_preview::PaintPreviewFrameProto& frame =
        result->proto.root_frame();
    area_ = gfx::Rect(size_);
    if (rect_) {
      area_.set_origin(gfx::ToRoundedPoint(rect_->origin()));
    } else {
      area_.set_origin(gfx::ToRoundedPoint(gfx::ScalePoint(
          gfx::PointF(frame.scroll_offset_x(), frame.scroll_offset_y()),
          drawing_scale_)));
    }

    auto request =
        paint_preview::mojom::PaintPreviewBeginCompositeRequest::New();
    auto [recordings, proto] =
        paint_preview::RecordingMapFromCaptureResult(std::move(*result));
    request->recording_map = std::move(recordings);
    request->preview = mojo_base::ProtoWrapper(std::move(proto));
    compositor_ = process_->service().CreateCompositor(base::BindOnce(
        &TabCapture::OnCompositorConnected, this, std::move(request)));
  }

  void OnCompositorConnected(
      paint_preview::mojom::PaintPreviewBeginCompositeRequestPtr request) {
    compositor_->BeginMainFrameComposite(
        std::move(request), base::BindOnce(&TabCapture::OnRecordingRead, this));
  }

  void OnRecordingRead(
      PaintPreviewCompositor::BeginCompositeStatus status,
      paint_preview::mojom::PaintPreviewBeginCompositeResponsePtr response) {
    if (status != PaintPreviewCompositor::BeginCompositeStatus::kSuccess &&
        status !=
            PaintPreviewCompositor::BeginCompositeStatus::kPartialSuccess) {
      Answer(base::unexpected(kCaptureFailedError));
      return;
    }
    const gfx::Rect page(gfx::ScaleToCeiledSize(
        response->frames.at(response->root_frame_guid)->scroll_extents,
        drawing_scale_));
    const gfx::Rect drawn = gfx::IntersectRects(area_, page);
    // The compositor takes an empty area for the whole page.
    if (drawn.IsEmpty()) {
      Encode(gfx::Point(), SkBitmap());
      return;
    }
    compositor_->BitmapForMainFrame(
        drawn, drawing_scale_,
        base::BindOnce(&TabCapture::OnDrawn, this,
                       drawn.origin() - area_.OffsetFromOrigin()));
  }

  void OnDrawn(const gfx::Point& position,
               PaintPreviewCompositor::BitmapStatus status,
               const SkBitmap& bitmap) {
    if (status != PaintPreviewCompositor::BitmapStatus::kSuccess) {
      Answer(base::unexpected(kCaptureFailedError));
      return;
    }
    Encode(position, bitmap);
  }

  void Encode(const gfx::Point& position, const SkBitmap& drawn) {
    base::ThreadPool::PostTaskAndReplyWithResult(
        FROM_HERE, {base::TaskPriority::USER_VISIBLE},
        base::BindOnce(&EncodeImage, drawn, position, size_, blur_, format_,
                       quality_),
        base::BindOnce(&TabCapture::Answer, this));
  }

  void Answer(FirefoxTabCapture capture) {
    if (process_) {
      base::SequencedTaskRunner::GetCurrentDefault()->PostDelayedTask(
          FROM_HERE, base::DoNothingWithBoundArgs(process_), kCompositorLinger);
    }
    std::move(callback_).Run(std::move(capture));
  }

  base::OnceCallback<void(FirefoxTabCapture)> callback_;
  // Whether the add-on may not read the page.
  bool blur_;
  ImageFormat format_ = ImageFormat::kPng;
  int quality_ = kDefaultJpegQuality;
  std::optional<double> scale_;

  // The page that is captured from the screen, and whether it has been.
  std::optional<base::UnguessableToken> page_;
  bool copied_ = false;

  // The area of the page to capture instead of what the tab shows: in CSS
  // pixels at first, then in the image's pixels.
  std::optional<gfx::RectF> rect_;
  // The image's size, and its area on the page in the image's pixels.
  gfx::Size size_;
  gfx::Rect area_;
  // The image's pixels per pixel of the recording.
  float drawing_scale_ = 1;

  base::ScopedClosureRunner capturing_;
  scoped_refptr<CompositorProcess> process_;
  std::unique_ptr<paint_preview::PaintPreviewCompositorClient,
                  base::OnTaskRunnerDeleter>
      compositor_;
};

bool HasAccessToAllSites(const Extension& extension) {
  return std::ranges::any_of(
      extension.permissions_data()->active_permissions().explicit_hosts(),
      &URLPattern::match_all_urls);
}

// Whether `extension`, which may capture the tab of `contents`, may also read
// the page in it.
bool CanReadPage(const Extension& extension, content::WebContents& contents) {
  // A data: page or about:blank that belongs to no site: Chromium asks for
  // activeTab, Firefox doesn't. One that a page opened shows what that page put
  // there, so the add-on needs access to that page.
  GURL url = contents.GetLastCommittedURL();
  const url::Origin& origin =
      contents.GetPrimaryMainFrame()->GetLastCommittedOrigin();
  if (HasAccessToAllSites(extension) && origin.opaque() &&
      (url.SchemeIs(url::kDataScheme) || url.IsAboutBlank())) {
    const url::SchemeHostPort& opener =
        origin.GetTupleOrPrecursorTupleIfOpaque();
    if (!opener.IsValid()) {
      return true;
    }
    url = opener.GetURL();
  }
  return extension.permissions_data()->CanCaptureVisiblePage(
      url, sessions::SessionTabHelper::IdForTab(&contents).id(),
      /*error=*/nullptr, CaptureRequirement::kActiveTabOrAllUrls);
}

// Waits for the first page of a new tab: tabs.create() answers before it is
// there.
class FirstPageWaiter : public content::WebContentsObserver {
 public:
  // Runs `callback` with `contents` at once if it has a page already, and with
  // null if it goes away first.
  static void Wait(content::WebContents& contents,
                   base::OnceCallback<void(content::WebContents*)> callback) {
    if (contents.GetPrimaryMainFrame()->GetEmbeddingToken() ||
        !contents.IsLoading()) {
      std::move(callback).Run(&contents);
      return;
    }
    new FirstPageWaiter(contents, std::move(callback));
  }

 private:
  FirstPageWaiter(content::WebContents& contents,
                  base::OnceCallback<void(content::WebContents*)> callback)
      : content::WebContentsObserver(&contents),
        callback_(std::move(callback)) {}

  // content::WebContentsObserver:
  void DidFinishNavigation(content::NavigationHandle* navigation) override {
    if (navigation->IsInPrimaryMainFrame() && navigation->HasCommitted()) {
      Finish(web_contents());
    }
  }
  void DidStopLoading() override { Finish(web_contents()); }
  void WebContentsDestroyed() override { Finish(nullptr); }

  void Finish(content::WebContents* contents) {
    auto callback = std::move(callback_);
    delete this;
    std::move(callback).Run(contents);
  }

  base::OnceCallback<void(content::WebContents*)> callback_;
};

void CapturePage(scoped_refptr<const Extension> extension,
                 std::optional<ImageDetails> details,
                 base::OnceCallback<void(FirefoxTabCapture)> callback,
                 content::WebContents* contents) {
  if (!contents) {
    std::move(callback).Run(base::unexpected(kFirefoxInvisibleTabError));
    return;
  }
  if (!ExtensionsBrowserClient::Get()
           ->IsScreenshotRestricted(contents)
           .has_value()) {
    std::move(callback).Run(
        base::unexpected(tabs_constants::kScreenshotsDisabled));
    return;
  }
  base::MakeRefCounted<TabCapture>(
      details, /*blur=*/!CanReadPage(*extension, *contents),
      std::move(callback))
      ->Start(*contents);
}

}  // namespace

bool CanFirefoxAddOnCapture(const Extension& extension,
                            content::WebContents& contents,
                            bool active_tab_suffices,
                            std::string* error) {
  if (HasAccessToAllSites(extension)) {
    return true;
  }
  // Only activeTab's own access counts: HasAPIPermissionForTab() is also true
  // for the "tabs" permission.
  const PermissionsData::TabPermissionsMap& tabs =
      extension.permissions_data()->tab_specific_permissions();
  const auto tab =
      tabs.find(sessions::SessionTabHelper::IdForTab(&contents).id());
  if (active_tab_suffices && tab != tabs.end() &&
      tab->second->HasAPIPermission(mojom::APIPermissionID::kTab)) {
    return true;
  }
  *error = "Missing activeTab permission";
  return false;
}

void CaptureFirefoxTab(const Extension& extension,
                       content::WebContents& contents,
                       std::optional<ImageDetails> details,
                       base::OnceCallback<void(FirefoxTabCapture)> callback) {
  FirstPageWaiter::Wait(
      contents, base::BindOnce(&CapturePage, base::WrapRefCounted(&extension),
                               std::move(details), std::move(callback)));
}

}  // namespace extensions
