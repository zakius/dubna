// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#include "chrome/browser/extensions/api/downloads/firefox_save_dialog.h"

#include <memory>
#include <utility>

#include "base/functional/callback.h"
#include "base/memory/raw_ref.h"
#include "base/scoped_observation.h"
#include "base/supports_user_data.h"
#include "chrome/browser/download/download_prefs.h"
#include "components/download/public/common/download_item.h"
#include "content/public/browser/browser_context.h"
#include "content/public/browser/download_item_utils.h"

namespace extensions {

namespace {

using download::DownloadItem;

constexpr char kCanceled[] = "Download canceled by the user";

const char kWaitKey = 0;

// DownloadItem user data: a Firefox add-on's download() waits for the save
// dialog of `item`, which owns this.
class SaveDialogWait : public base::SupportsUserData::Data,
                       public DownloadItem::Observer {
 public:
  SaveDialogWait(DownloadItem& item,
                 base::OnceCallback<void(std::string)> callback)
      : item_(item), callback_(std::move(callback)) {
    observation_.Observe(&item);
  }

  // Destroys `this`.
  void Finish(std::string error) {
    base::OnceCallback<void(std::string)> callback = std::move(callback_);
    item_->RemoveUserData(&kWaitKey);
    std::move(callback).Run(std::move(error));
  }

  // DownloadItem::Observer:
  void OnDownloadUpdated(DownloadItem* item) override {
    // A cancelled dialog cancels the download, which has no path yet.
    if (!item->GetTargetFilePath().empty()) {
      Finish(std::string());
    } else if (item->GetState() == DownloadItem::CANCELLED) {
      Finish(kCanceled);
    } else if (item->GetState() != DownloadItem::IN_PROGRESS) {
      // It failed before the dialog opened.
      Finish(std::string());
    }
  }
  void OnDownloadDestroyed(DownloadItem* item) override { Finish(kCanceled); }

 private:
  const raw_ref<DownloadItem> item_;
  base::OnceCallback<void(std::string)> callback_;
  base::ScopedObservation<DownloadItem, DownloadItem::Observer> observation_{
      this};
};

}  // namespace

void WaitForFirefoxSaveDialog(DownloadItem& item,
                              base::OnceCallback<void(std::string)> callback) {
  // Chromium asks in a private window whatever the add-on and the user chose.
  // The add-on didn't ask for that dialog, so it doesn't wait for it.
  content::BrowserContext* context =
      content::DownloadItemUtils::GetBrowserContext(&item);
  bool asks =
      item.GetTargetDisposition() == DownloadItem::TARGET_DISPOSITION_PROMPT ||
      (!context->IsOffTheRecord() &&
       DownloadPrefs::FromBrowserContext(context)->PromptForDownload());
  if (!asks || item.GetState() != DownloadItem::IN_PROGRESS) {
    std::move(callback).Run(std::string());
    return;
  }
  item.SetUserData(&kWaitKey,
                   std::make_unique<SaveDialogWait>(item, std::move(callback)));
}

void OnFirefoxSaveDialogAccepted(DownloadItem& item) {
  if (auto* wait = static_cast<SaveDialogWait*>(item.GetUserData(&kWaitKey))) {
    wait->Finish(std::string());
  }
}

}  // namespace extensions
