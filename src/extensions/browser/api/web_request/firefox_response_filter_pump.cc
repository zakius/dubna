// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#include "extensions/browser/api/web_request/firefox_response_filter_pump.h"

#include <algorithm>
#include <utility>

#include "base/containers/span.h"
#include "base/containers/to_vector.h"
#include "base/functional/bind.h"
#include "base/functional/callback_helpers.h"
#include "base/location.h"

namespace extensions {

namespace {

// The most that waits for the add-on, and for the output, before the pump stops
// reading the input. A data pipe holds as much.
constexpr size_t kMaxWaiting = 512 * 1024;

// The most that one `data` event gets: what a BigBuffer sends without shared
// memory.
constexpr size_t kMaxPiece = mojo_base::BigBuffer::kMaxInlineBytes;

}  // namespace

// static
void FirefoxResponseFilterPump::Start(
    mojo::PendingRemote<mojom::FirefoxResponseFilter> filter,
    mojo::PendingReceiver<mojom::FirefoxResponseFilterHost> host,
    mojo::ScopedDataPipeConsumerHandle input,
    mojo::ScopedDataPipeProducerHandle output,
    DoneCallback done) {
  auto* pump = new FirefoxResponseFilterPump(
      std::move(filter), std::move(host), std::move(input), std::move(output),
      std::move(done));
  // May delete the pump.
  pump->Advance();
}

FirefoxResponseFilterPump::FirefoxResponseFilterPump(
    mojo::PendingRemote<mojom::FirefoxResponseFilter> filter,
    mojo::PendingReceiver<mojom::FirefoxResponseFilterHost> host,
    mojo::ScopedDataPipeConsumerHandle input,
    mojo::ScopedDataPipeProducerHandle output,
    DoneCallback done)
    : filter_(std::move(filter)),
      receiver_(this, std::move(host)),
      input_(std::move(input)),
      input_watcher_(FROM_HERE, mojo::SimpleWatcher::ArmingPolicy::MANUAL),
      output_(std::move(output)),
      output_watcher_(FROM_HERE, mojo::SimpleWatcher::ArmingPolicy::MANUAL),
      done_(std::move(done)) {
  // The add-on's page went away.
  receiver_.set_disconnect_handler(base::BindOnce(
      &FirefoxResponseFilterPump::Disconnect, base::Unretained(this)));
  // Advance() finds out itself what happened to a pipe. It may delete the pump,
  // and with it the watchers.
  const auto advance = base::IgnoreArgs<MojoResult>(base::BindRepeating(
      &FirefoxResponseFilterPump::Advance, base::Unretained(this)));
  input_watcher_.Watch(input_.get(), MOJO_HANDLE_SIGNAL_READABLE, advance);
  output_watcher_.Watch(output_.get(), MOJO_HANDLE_SIGNAL_WRITABLE, advance);
  filter_->OnStart();
}

FirefoxResponseFilterPump::~FirefoxResponseFilterPump() = default;

void FirefoxResponseFilterPump::DataReceived() {
  if (state_ != State::kFiltering) {
    return;
  }
  if (sent_.empty()) {
    receiver_.ReportBadMessage("DataReceived() without data");
    Disconnect();
    return;
  }
  sent_size_ -= sent_.front().size();
  sent_.pop_front();
  Advance();
}

void FirefoxResponseFilterPump::Write(mojo_base::BigBuffer data) {
  if (state_ != State::kFiltering) {
    return;
  }
  Queue(base::ToVector(base::span<const uint8_t>(data)));
  Advance();
}

void FirefoxResponseFilterPump::Close() {
  if (state_ != State::kFiltering) {
    return;
  }
  state_ = State::kClosed;
  sent_.clear();
  CloseInput();
  LeaveAddOn();
  Advance();
}

void FirefoxResponseFilterPump::Disconnect() {
  if (state_ != State::kFiltering) {
    return;
  }
  state_ = State::kPassingThrough;
  while (!sent_.empty()) {
    Queue(std::move(sent_.front()));
    sent_.pop_front();
  }
  LeaveAddOn();
  Advance();
}

void FirefoxResponseFilterPump::Advance() {
  do {
    const bool has_reader = WriteQueue();
    const bool ended = queue_.empty() && state_ != State::kFiltering && !input_;
    if (!has_reader || ended) {
      // The page gave the response up: Firefox's filter gets its stop event.
      if (state_ == State::kFiltering && input_) {
        filter_->OnStop();
      }
      CloseInput();
      output_watcher_.Cancel();
      output_.reset();
      std::move(done_).Run(state_ == State::kClosed, output_size_);
      delete this;
      return;
    }
  } while (ReadPiece());
}

bool FirefoxResponseFilterPump::ReadPiece() {
  if (!input_ || queue_size_ >= kMaxWaiting || sent_size_ >= kMaxWaiting) {
    return false;
  }
  base::span<const uint8_t> available;
  const MojoResult result =
      input_->BeginReadData(MOJO_READ_DATA_FLAG_NONE, available);
  if (result == MOJO_RESULT_SHOULD_WAIT) {
    input_watcher_.ArmOrNotify();
    return false;
  }
  if (result != MOJO_RESULT_OK) {
    CloseInput();
    if (state_ == State::kFiltering) {
      filter_->OnStop();
    }
    return true;
  }
  std::vector<uint8_t> piece =
      base::ToVector(available.first(std::min(available.size(), kMaxPiece)));
  input_->EndReadData(piece.size());
  if (state_ == State::kFiltering) {
    filter_->OnData(mojo_base::BigBuffer(piece));
    sent_size_ += piece.size();
    sent_.push_back(std::move(piece));
  } else {
    Queue(std::move(piece));
  }
  return true;
}

bool FirefoxResponseFilterPump::WriteQueue() {
  while (!queue_.empty()) {
    const std::vector<uint8_t>& first = queue_.front();
    size_t written = 0;
    const MojoResult result =
        output_->WriteData(base::span(first).subspan(written_of_first_),
                           MOJO_WRITE_DATA_FLAG_NONE, written);
    if (result == MOJO_RESULT_SHOULD_WAIT) {
      output_watcher_.ArmOrNotify();
      return true;
    }
    if (result != MOJO_RESULT_OK) {
      return false;
    }
    output_size_ += written;
    queue_size_ -= written;
    written_of_first_ += written;
    if (written_of_first_ == first.size()) {
      queue_.pop_front();
      written_of_first_ = 0;
    }
  }
  return true;
}

void FirefoxResponseFilterPump::Queue(std::vector<uint8_t> piece) {
  // A data pipe takes no empty write.
  if (piece.empty()) {
    return;
  }
  queue_size_ += piece.size();
  queue_.push_back(std::move(piece));
}

void FirefoxResponseFilterPump::CloseInput() {
  input_watcher_.Cancel();
  input_.reset();
}

void FirefoxResponseFilterPump::LeaveAddOn() {
  sent_size_ = 0;
  receiver_.reset();
  filter_.reset();
}

}  // namespace extensions
