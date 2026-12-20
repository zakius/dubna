// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#include "chrome/browser/extensions/api/downloads/firefox_remove_file.h"

#include <stdint.h>

#include <memory>
#include <utility>

#include "base/files/file_path.h"
#include "base/files/file_util.h"
#include "base/functional/bind.h"
#include "base/functional/callback_helpers.h"
#include "base/location.h"
#include "base/memory/raw_ref.h"
#include "base/memory/weak_ptr.h"
#include "base/strings/strcat.h"
#include "base/strings/string_number_conversions.h"
#include "base/supports_user_data.h"
#include "base/task/sequenced_task_runner.h"
#include "components/download/public/common/download_item.h"
#include "components/download/public/common/download_task_runner.h"

namespace extensions {

namespace {

const char kRemoveFileKey = 0;

// DownloadItem user data: downloads.removeFile() was called for `item`, and
// `removed` unless it failed. `item` owns this, so a WeakPtr to it tells
// whether the item is still there.
struct RemoveFileData : public base::SupportsUserData::Data {
  explicit RemoveFileData(download::DownloadItem& item) : item(item) {}

  const raw_ref<download::DownloadItem> item;
  bool removed = true;
  base::WeakPtrFactory<RemoveFileData> weak_factory{this};
};

base::WeakPtr<RemoveFileData> SetRemoveFileData(download::DownloadItem& item) {
  auto data = std::make_unique<RemoveFileData>(item);
  base::WeakPtr<RemoveFileData> weak_data = data->weak_factory.GetWeakPtr();
  item.SetUserData(&kRemoveFileKey, std::move(data));
  return weak_data;
}

enum class Removal { kRemoved, kNotFound, kFailed };

Removal RemoveFile(const base::FilePath& path) {
  // base::DeleteFile() also removes an empty directory, and succeeds without a
  // file. In a directory that can't be read, a file doesn't seem to exist
  // either, but there it fails.
  bool exists = base::PathExists(path);
  if (base::DirectoryExists(path) || !base::DeleteFile(path)) {
    return Removal::kFailed;
  }
  return exists ? Removal::kRemoved : Removal::kNotFound;
}

void OnFileRemoved(base::WeakPtr<RemoveFileData> data,
                   uint32_t id,
                   base::OnceCallback<void(std::string)> callback,
                   Removal removal) {
  if (data && removal != Removal::kRemoved) {
    data->removed = false;
  }
  if (removal == Removal::kFailed) {
    // Firefox keeps the reason from the add-on.
    std::move(callback).Run("An unexpected error occurred");
    return;
  }

  std::string error;
  if (removal == Removal::kNotFound) {
    error = base::StrCat({"Could not remove download id ",
                          base::NumberToString(id),
                          " because the file doesn't exist"});
  }
  if (!data) {
    std::move(callback).Run(std::move(error));
    return;
  }
  // Without a file, this only tells the item and its observers that the file
  // is gone.
  data->item->DeleteFile(base::IgnoreArgs<bool>(
      base::BindOnce(std::move(callback), std::move(error))));
}

// After Chromium's own DownloadItem::DeleteFile().
void OnFileDeleted(base::WeakPtr<RemoveFileData> data,
                   base::OnceCallback<void(bool)> callback,
                   bool success) {
  if (data && !success) {
    data->removed = false;
  }
  std::move(callback).Run(success);
}

}  // namespace

void RemoveFirefoxDownloadFile(
    download::DownloadItem& item,
    base::OnceCallback<void(std::string)> callback) {
  download::GetDownloadTaskRunner()->PostTaskAndReplyWithResult(
      FROM_HERE, base::BindOnce(&RemoveFile, item.GetFullPath()),
      base::BindOnce(&OnFileRemoved, SetRemoveFileData(item), item.GetId(),
                     std::move(callback)));
}

base::OnceCallback<void(bool)> NoteFirefoxRemoveFile(
    download::DownloadItem& item,
    base::OnceCallback<void(bool)> callback) {
  return base::BindOnce(&OnFileDeleted, SetRemoveFileData(item),
                        std::move(callback));
}

bool IsFirefoxRemovedFile(const download::DownloadItem& item) {
  const auto* data =
      static_cast<const RemoveFileData*>(item.GetUserData(&kRemoveFileKey));
  return data && data->removed;
}

}  // namespace extensions
