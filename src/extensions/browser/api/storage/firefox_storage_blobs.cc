// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#include <stdint.h>

#include <deque>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "base/base64.h"
#include "base/containers/span.h"
#include "base/functional/bind.h"
#include "base/functional/callback.h"
#include "base/memory/raw_ptr.h"
#include "base/supports_user_data.h"
#include "base/values.h"
#include "content/public/browser/browser_context.h"
#include "extensions/browser/api/storage/firefox_storage_errors.h"
#include "extensions/browser/api/storage/storage_api.h"
#include "extensions/browser/api/storage/storage_area_namespace.h"
#include "extensions/browser/extension_registry.h"
#include "extensions/common/extension.h"
#include "extensions/common/extension_id.h"
#include "extensions/common/extension_set.h"
#include "extensions/common/firefox_add_on.h"
#include "extensions/common/firefox_storage_clone.h"
#include "mojo/public/cpp/bindings/pending_remote.h"
#include "mojo/public/cpp/bindings/receiver.h"
#include "mojo/public/cpp/bindings/remote.h"
#include "mojo/public/cpp/system/data_pipe.h"
#include "mojo/public/cpp/system/data_pipe_drainer.h"
#include "net/base/net_errors.h"
#include "third_party/blink/public/mojom/blob/blob.mojom.h"

// Firefox add-ons (dubna's webextensions/README.md): storage.local and
// storage.session keep the content of the Blobs in a value, as Firefox does
// (firefox_storage_clone.h).
//
// The browser reads it, not the add-on's page, so that a popup may close right
// after its set(). Reading takes time, and Firefox runs an area's calls in the
// order they were made, so the add-on's later calls on the area wait for such a
// set(). Without one before it, a call runs at once.

namespace extensions {

namespace {

// The most bytes that the Blobs of one set() hold together. Firefox has no
// limit, but this content passes through the browser's memory as base64, and
// goes to each listener of onChanged beside the old value's.
constexpr size_t kMaxBlobBytes = 64 * 1024 * 1024;

// An error that FirefoxStorageError() turns into Firefox's.
constexpr char kTooLargeError[] = "Blob quota exceeded";
// ExtensionStorageIDB.sys.mjs has it for what it has no text for, such as a
// File that was deleted from the disk.
constexpr char kUnexpectedError[] = "An unexpected error occurred";

// Reads the Blobs of one set(), one after another, and puts the content of
// each in its dictionary.
class BlobsReader : public blink::mojom::BlobReaderClient,
                    public mojo::DataPipeDrainer::Client {
 public:
  struct Blob {
    // In the function's arguments, which its call in WaitingCalls keeps.
    raw_ptr<base::DictValue> stored;
    mojo::PendingRemote<blink::mojom::Blob> remote;
  };
  // Gets the error, empty when all were read. Runs once, as the reader's last
  // step, so it may delete the reader.
  using DoneCallback = base::OnceCallback<void(std::string error)>;

  BlobsReader(std::vector<Blob> blobs, DoneCallback done)
      : done_(std::move(done)), blobs_(std::move(blobs)) {}
  BlobsReader(const BlobsReader&) = delete;
  BlobsReader& operator=(const BlobsReader&) = delete;
  ~BlobsReader() override = default;

  void ReadNext() {
    if (next_ == blobs_.size()) {
      Finish(std::string());
      return;
    }
    content_.clear();
    length_.reset();
    pipe_ended_ = false;
    mojo::ScopedDataPipeProducerHandle producer;
    mojo::ScopedDataPipeConsumerHandle consumer;
    if (mojo::CreateDataPipe(nullptr, producer, consumer) != MOJO_RESULT_OK) {
      Finish(kUnexpectedError);
      return;
    }
    remote_.reset();
    remote_.Bind(std::move(blobs_[next_].remote));
    receiver_.reset();
    remote_->ReadAll(std::move(producer), receiver_.BindNewPipeAndPassRemote());
    receiver_.set_disconnect_handler(base::BindOnce(
        &BlobsReader::OnClientDisconnected, base::Unretained(this)));
    drainer_ =
        std::make_unique<mojo::DataPipeDrainer>(this, std::move(consumer));
  }

 private:
  // blink::mojom::BlobReaderClient:
  void OnCalculatedSize(uint64_t total_size,
                        uint64_t expected_content_size) override {
    if (expected_content_size > kMaxBlobBytes - read_bytes_) {
      Finish(kTooLargeError);
    }
  }
  void OnComplete(int32_t status, uint64_t data_length) override {
    if (status != net::OK) {
      Finish(kUnexpectedError);
      return;
    }
    length_ = data_length;
    StoreIfRead();
  }

  // mojo::DataPipeDrainer::Client:
  void OnDataAvailable(base::span<const uint8_t> data) override {
    content_.insert(content_.end(), data.begin(), data.end());
  }
  void OnDataComplete() override {
    pipe_ended_ = true;
    StoreIfRead();
  }

  void Finish(std::string error) {
    // `done_` lets go of what they point into.
    blobs_.clear();
    std::move(done_).Run(std::move(error));
  }

  // Without OnComplete(), the browser doesn't know the Blob.
  void OnClientDisconnected() {
    if (!length_) {
      Finish(kUnexpectedError);
    }
  }

  // The content and OnComplete() come through two pipes, in either order.
  void StoreIfRead() {
    if (!pipe_ended_ || !length_) {
      return;
    }
    if (content_.size() != *length_) {
      Finish(kUnexpectedError);
      return;
    }
    read_bytes_ += content_.size();
    base::DictValue& stored = *blobs_[next_].stored;
    stored.Remove(kFirefoxStorageBlobUuid);
    stored.Set(kFirefoxStorageBlobData, base::Base64Encode(content_));
    ++next_;
    ReadNext();
  }

  DoneCallback done_;
  std::vector<Blob> blobs_;
  size_t next_ = 0;
  size_t read_bytes_ = 0;

  // The Blob that is being read.
  std::vector<uint8_t> content_;
  std::optional<uint64_t> length_;
  bool pipe_ended_ = false;
  mojo::Remote<blink::mojom::Blob> remote_;
  mojo::Receiver<blink::mojom::BlobReaderClient> receiver_{this};
  std::unique_ptr<mojo::DataPipeDrainer> drainer_;
};

// The calls of one add-on on one area, from a set() with Blobs on: each runs
// when those before it have run and its Blobs are read.
class WaitingCalls {
 public:
  // Gets the error that reading the call's Blobs gave, or an empty string.
  using RunCallback = base::OnceCallback<void(std::string error)>;

  bool empty() const { return calls_.empty(); }

  void Add(std::vector<BlobsReader::Blob> blobs, RunCallback run) {
    calls_.push_back({std::move(run), std::move(blobs)});
    if (calls_.size() == 1) {
      RunCalls();
    }
  }

 private:
  struct Call {
    // Before `blobs`, which point into what it keeps.
    RunCallback run;
    std::vector<BlobsReader::Blob> blobs;
  };

  // Runs the calls up to the first one that has Blobs to read.
  void RunCalls() {
    while (!calls_.empty()) {
      if (!calls_.front().blobs.empty()) {
        reader_ = std::make_unique<BlobsReader>(
            std::move(calls_.front().blobs),
            base::BindOnce(&WaitingCalls::OnBlobsRead, base::Unretained(this)));
        reader_->ReadNext();
        return;
      }
      RunFirst(std::string());
    }
  }

  void OnBlobsRead(std::string error) {
    // It called this, and is deleted when this returns.
    std::unique_ptr<BlobsReader> reader = std::move(reader_);
    RunFirst(std::move(error));
    RunCalls();
  }

  void RunFirst(std::string error) {
    std::move(calls_.front().run).Run(std::move(error));
    calls_.pop_front();
  }

  std::deque<Call> calls_;
  std::unique_ptr<BlobsReader> reader_;
};

// Those of a browser context. A private window's Blobs are in its own context.
struct ContextCalls : public base::SupportsUserData::Data {
  static WaitingCalls& Get(content::BrowserContext& context,
                           const ExtensionId& extension_id,
                           StorageAreaNamespace area) {
    static constexpr char kUserDataKey[] = "dubna-firefox-storage-blobs";
    auto* calls = static_cast<ContextCalls*>(context.GetUserData(kUserDataKey));
    if (!calls) {
      auto created = std::make_unique<ContextCalls>();
      calls = created.get();
      context.SetUserData(kUserDataKey, std::move(created));
    }
    return calls->by_area[{extension_id, area}];
  }

  std::map<std::pair<ExtensionId, StorageAreaNamespace>, WaitingCalls> by_area;
};

// The Blobs in the arguments of a storage call that are to be read: the items
// of set() hold them.
//
// The UUIDs come from the renderer. It can name only a Blob of its own browser
// context, and only one it has got a handle of: the browser makes the UUIDs at
// random and tells them to those that hold the Blob.
std::vector<BlobsReader::Blob> FindBlobs(content::BrowserContext& context,
                                         base::ListValue& args) {
  std::vector<BlobsReader::Blob> found;
  if (args.size() < 2 || !args[1].is_dict()) {
    return found;
  }
  for (auto [key, value] : args[1].GetDict()) {
    base::ListValue* blobs =
        FindFirefoxStorageClone(value)
            ? value.GetDict().FindList(kFirefoxStorageBlobsKey)
            : nullptr;
    if (!blobs) {
      continue;
    }
    for (base::Value& blob : *blobs) {
      const std::string* uuid =
          blob.is_dict() ? blob.GetDict().FindString(kFirefoxStorageBlobUuid)
                         : nullptr;
      if (uuid) {
        found.push_back({&blob.GetDict(), context.GetBlobRemote(*uuid)});
      }
    }
  }
  return found;
}

// The area that the arguments of a storage call name first.
StorageAreaNamespace AreaOf(const base::ListValue& args) {
  return !args.empty() && args[0].is_string()
             ? StorageAreaFromString(args[0].GetString())
             : StorageAreaNamespace::kInvalid;
}

}  // namespace

ExtensionFunction::ResponseAction SettingsFunction::RunWithValidation() {
  // The other areas keep JSON, in which a Blob is {}.
  const StorageAreaNamespace area = AreaOf(args());
  if (!extension() || !IsFirefoxAddOn(*extension()) ||
      (area != StorageAreaNamespace::kLocal &&
       area != StorageAreaNamespace::kSession)) {
    return ExtensionFunction::RunWithValidation();
  }

  // Taken now, also for a call that waits: the page may be gone, and its Blobs
  // with it, when the call's turn comes.
  std::vector<BlobsReader::Blob> blobs =
      FindBlobs(*browser_context(), GetMutableArgs());
  WaitingCalls& calls =
      ContextCalls::Get(*browser_context(), extension_id(), area);
  if (blobs.empty() && calls.empty()) {
    return ExtensionFunction::RunWithValidation();
  }
  calls.Add(std::move(blobs),
            base::BindOnce(&SettingsFunction::RunAfterFirefoxBlobs, this));
  return RespondLater();
}

void SettingsFunction::RunAfterFirefoxBlobs(std::string error) {
  // The browser context is going away.
  if (!browser_context()) {
    return;
  }
  // An add-on that was removed or turned off meanwhile stores nothing more.
  if (!ExtensionRegistry::Get(browser_context())
           ->enabled_extensions()
           .Contains(extension_id())) {
    error = kUnexpectedError;
  }
  if (!error.empty()) {
    Respond(Error(FirefoxStorageError(extension(), AreaOf(args()), error)));
    return;
  }
  ExtensionFunction::RunWithValidation().Execute();
}

}  // namespace extensions
