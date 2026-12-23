// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#ifndef EXTENSIONS_BROWSER_API_WEB_REQUEST_FIREFOX_RESPONSE_FILTER_PUMP_H_
#define EXTENSIONS_BROWSER_API_WEB_REQUEST_FIREFOX_RESPONSE_FILTER_PUMP_H_

#include <stddef.h>
#include <stdint.h>

#include <vector>

#include "base/containers/circular_deque.h"
#include "base/functional/callback.h"
#include "extensions/common/mojom/firefox_response_filter.mojom.h"
#include "mojo/public/cpp/base/big_buffer.h"
#include "mojo/public/cpp/bindings/pending_receiver.h"
#include "mojo/public/cpp/bindings/pending_remote.h"
#include "mojo/public/cpp/bindings/receiver.h"
#include "mojo/public/cpp/bindings/remote.h"
#include "mojo/public/cpp/system/data_pipe.h"
#include "mojo/public/cpp/system/simple_watcher.h"

namespace extensions {

// Moves a response's body through one filter (firefox_response_filters.h): from
// `input` to the add-on's page, and what the page writes to `output`. When the
// add-on disconnects the filter, or its page goes away, the rest of `input`
// goes to `output` as it is. Lives on one sequence and deletes itself at the
// end of `output`.
class FirefoxResponseFilterPump : public mojom::FirefoxResponseFilterHost {
 public:
  // Runs after `output` is closed. `closed`: the add-on ended the response.
  // `size`: how many bytes `output` got.
  using DoneCallback = base::OnceCallback<void(bool closed, uint64_t size)>;

  static void Start(
      mojo::PendingRemote<mojom::FirefoxResponseFilter> filter,
      mojo::PendingReceiver<mojom::FirefoxResponseFilterHost> host,
      mojo::ScopedDataPipeConsumerHandle input,
      mojo::ScopedDataPipeProducerHandle output,
      DoneCallback done);

  FirefoxResponseFilterPump(const FirefoxResponseFilterPump&) = delete;
  FirefoxResponseFilterPump& operator=(const FirefoxResponseFilterPump&) =
      delete;

 private:
  enum class State {
    // The add-on writes the output.
    kFiltering,
    // The input is the output.
    kPassingThrough,
    // The add-on ended the output.
    kClosed,
  };

  FirefoxResponseFilterPump(
      mojo::PendingRemote<mojom::FirefoxResponseFilter> filter,
      mojo::PendingReceiver<mojom::FirefoxResponseFilterHost> host,
      mojo::ScopedDataPipeConsumerHandle input,
      mojo::ScopedDataPipeProducerHandle output,
      DoneCallback done);
  ~FirefoxResponseFilterPump() override;

  // mojom::FirefoxResponseFilterHost:
  void DataReceived() override;
  void Write(mojo_base::BigBuffer data) override;
  void Close() override;
  void Disconnect() override;

  // Moves what can move now. May delete this object.
  void Advance();
  // Reads one piece of the input, or its end. Returns false when there is
  // nothing to read now.
  bool ReadPiece();
  // Writes the queue until the output is full. Returns false when nobody reads
  // the output any more.
  bool WriteQueue();
  void Queue(std::vector<uint8_t> piece);
  void CloseInput();
  void LeaveAddOn();

  State state_ = State::kFiltering;
  mojo::Remote<mojom::FirefoxResponseFilter> filter_;
  mojo::Receiver<mojom::FirefoxResponseFilterHost> receiver_;

  // Invalid after its end.
  mojo::ScopedDataPipeConsumerHandle input_;
  mojo::SimpleWatcher input_watcher_;
  mojo::ScopedDataPipeProducerHandle output_;
  mojo::SimpleWatcher output_watcher_;

  // What the add-on was sent and didn't take yet.
  base::circular_deque<std::vector<uint8_t>> sent_;
  size_t sent_size_ = 0;

  // What goes to the output next, without the first `written_of_first_` bytes.
  base::circular_deque<std::vector<uint8_t>> queue_;
  size_t queue_size_ = 0;
  size_t written_of_first_ = 0;
  uint64_t output_size_ = 0;

  DoneCallback done_;
};

}  // namespace extensions

#endif  // EXTENSIONS_BROWSER_API_WEB_REQUEST_FIREFOX_RESPONSE_FILTER_PUMP_H_
