// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#ifndef EXTENSIONS_BROWSER_FIREFOX_SVG_IMAGES_H_
#define EXTENSIONS_BROWSER_FIREFOX_SVG_IMAGES_H_

#include <memory>
#include <vector>

#include "base/containers/circular_deque.h"
#include "base/files/file_path.h"
#include "base/functional/callback.h"
#include "base/memory/raw_ptr.h"
#include "base/memory/scoped_refptr.h"
#include "base/memory/weak_ptr.h"
#include "base/scoped_observation.h"
#include "base/timer/timer.h"
#include "extensions/browser/extension_registry.h"
#include "extensions/browser/extension_registry_observer.h"
#include "extensions/browser/image_loader.h"
#include "extensions/common/extension_id.h"
#include "extensions/common/extension_resource.h"
#include "third_party/skia/include/core/SkBitmap.h"
#include "ui/gfx/geometry/size.h"
#include "url/gurl.h"

namespace base {
class SequencedTaskRunner;
}

namespace content {
class BrowserContext;
class WebContents;
}  // namespace content

namespace extensions {

class Extension;

// Firefox add-ons (dubna's webextensions/README.md): the browser's images of a
// Firefox add-on's SVG files, which Firefox draws wherever it shows an image.
// ImageLoader, which owns this, gets them here, so an SVG shows wherever the
// browser loads an icon with it.
//
// An SVG comes from the add-on, so the browser process only reads its bytes. A
// sandboxed renderer draws it, in an empty hidden page: the page's
// WebContents::DownloadImage() takes it as a data: URL and gives a bitmap back,
// as Chromium draws websites' SVG favicons and apps' SVG icons
// (SvgIconTranscoder). An SVG that is an image runs no script and loads nothing
// from elsewhere.
//
// The drawing of an installed add-on's file is kept in the profile, by the hash
// of the SVG, so the renderer starts only for an SVG that has not been shown
// yet at that size, and never before the browser has started.
class FirefoxSvgImages : public ExtensionRegistryObserver {
 public:
  using ImageCallback = base::OnceCallback<void(const SkBitmap&)>;
  using ImagesCallback = base::OnceCallback<void(std::vector<SkBitmap>)>;

  explicit FirefoxSvgImages(content::BrowserContext* context);
  FirefoxSvgImages(const FirefoxSvgImages&) = delete;
  FirefoxSvgImages& operator=(const FirefoxSvgImages&) = delete;
  ~FirefoxSvgImages() override;

  // Whether `extension` is a Firefox add-on and an SVG file is among `images`.
  static bool HasSvgFile(
      const Extension& extension,
      const std::vector<ImageLoader::ImageRepresentation>& images);

  // Gives a bitmap for each of `images`, a null one for each that isn't an SVG
  // file or can't be drawn.
  void LoadFiles(const std::vector<ImageLoader::ImageRepresentation>& images,
                 ImagesCallback callback);

  // Gives the SVG `file` drawn at `size`, keeping its aspect ratio, or at its
  // own size when `size` is empty; a null bitmap if it can't be drawn.
  void LoadFile(const ExtensionResource& file,
                const gfx::Size& size,
                ImageCallback callback);

  // The same for the image in the data: URL `url` of the add-on
  // `extension_id`. A raster image comes at its own size, or smaller to fit
  // in `size`. Not kept, since an add-on can make any number of them.
  void LoadDataUrl(const ExtensionId& extension_id,
                   const GURL& url,
                   const gfx::Size& size,
                   ImageCallback callback);

 private:
  struct File;

  struct Drawing {
    ExtensionId extension_id;
    GURL url;
    gfx::Size size;
    // Where to keep the drawing, without the ending that names its colour
    // scheme. Empty when it isn't kept.
    base::FilePath kept;
    ImageCallback callback;
  };

  // ExtensionRegistryObserver:
  void OnExtensionWillBeInstalled(content::BrowserContext* browser_context,
                                  const Extension* extension,
                                  bool is_update,
                                  const std::string& old_name) override;
  void OnExtensionUninstalled(content::BrowserContext* browser_context,
                              const Extension* extension,
                              UninstallReason reason) override;
  void OnShutdown(ExtensionRegistry* registry) override;

  void DeleteKept(const Extension& extension);

  static File ReadFile(const ExtensionResource& file,
                       const gfx::Size& size,
                       const base::FilePath& folder,
                       bool dark);
  void OnFileRead(const ExtensionId& extension_id,
                  const gfx::Size& size,
                  ImageCallback callback,
                  File file);

  void Queue(Drawing drawing);
  void ScheduleNext();
  void DrawNext();
  void OnDrawn(int id,
               int http_status_code,
               const GURL& image_url,
               const std::vector<SkBitmap>& bitmaps,
               const std::vector<gfx::Size>& sizes);
  void OnTimeout();
  // Gives `image` to the first drawing in the queue and goes on.
  void Finish(SkBitmap image);

  const raw_ptr<content::BrowserContext> context_;
  // Has a folder for each add-on.
  const base::FilePath folder_;
  const scoped_refptr<base::SequencedTaskRunner> file_task_runner_;

  // The drawings to make. The first one is being made once DrawNext() has run.
  base::circular_deque<Drawing> queue_;
  // Whether DrawNext() is scheduled or a drawing is being made.
  bool busy_ = false;
  // The page that draws, only while there is something to draw, and for one
  // add-on only: an SVG that takes over its renderer gets at no other add-on's
  // icons.
  std::unique_ptr<content::WebContents> web_contents_;
  ExtensionId web_contents_extension_id_;
  // An SVG can take forever to draw, and an install prompt waits for it.
  base::OneShotTimer timer_;

  base::ScopedObservation<ExtensionRegistry, ExtensionRegistryObserver>
      registry_observation_{this};
  base::WeakPtrFactory<FirefoxSvgImages> weak_factory_{this};
};

}  // namespace extensions

#endif  // EXTENSIONS_BROWSER_FIREFOX_SVG_IMAGES_H_
