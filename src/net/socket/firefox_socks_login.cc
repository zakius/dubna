// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#include "net/socket/firefox_socks_login.h"

#include <utility>

#include "base/containers/span.h"
#include "base/functional/bind.h"
#include "base/memory/ptr_util.h"
#include "base/numerics/byte_conversions.h"
#include "base/numerics/safe_conversions.h"
#include "net/base/firefox_proxy_options.h"
#include "net/base/io_buffer.h"
#include "net/base/net_errors.h"
#include "net/log/net_log_event_type.h"
#include "net/log/net_log_with_source.h"
#include "net/socket/stream_socket.h"

namespace net {

namespace {

// The version of the login, not of SOCKS.
constexpr uint8_t kLoginVersion = 0x01;
constexpr uint8_t kLoginAccepted = 0x00;
// The version and the status.
constexpr int kReplySize = 2;

void Append(std::vector<uint8_t>& bytes, const std::string& text) {
  bytes.insert(bytes.end(), text.begin(), text.end());
}

}  // namespace

// static
std::unique_ptr<FirefoxSocks5Login> FirefoxSocks5Login::Create(
    const ProxyChain& proxy_chain) {
  const FirefoxProxyOptions options = GetFirefoxProxyOptions(proxy_chain);
  if (options.username.empty()) {
    return nullptr;
  }
  return base::WrapUnique(
      new FirefoxSocks5Login(options.username, options.password));
}

FirefoxSocks5Login::FirefoxSocks5Login(const std::string& username,
                                       const std::string& password)
    : reply_(base::MakeRefCounted<GrowableIOBuffer>()) {
  // AreFirefoxProxyOptionsValid() has checked both lengths.
  std::vector<uint8_t> request{kLoginVersion};
  request.push_back(base::checked_cast<uint8_t>(username.size()));
  Append(request, username);
  request.push_back(base::checked_cast<uint8_t>(password.size()));
  Append(request, password);
  const size_t size = request.size();
  request_ = base::MakeRefCounted<DrainableIOBuffer>(
      base::MakeRefCounted<VectorIOBuffer>(std::move(request)), size);
  reply_->SetCapacity(kReplySize);
}

FirefoxSocks5Login::~FirefoxSocks5Login() = default;

int FirefoxSocks5Login::Start(
    StreamSocket* socket,
    const NetworkTrafficAnnotationTag& traffic_annotation,
    CompletionOnceCallback callback) {
  socket_ = socket;
  traffic_annotation_ = MutableNetworkTrafficAnnotationTag(traffic_annotation);
  const int rv = DoLoop(DoIO());
  if (rv == ERR_IO_PENDING) {
    callback_ = std::move(callback);
  }
  return rv;
}

int FirefoxSocks5Login::DoIO() {
  auto done =
      base::BindOnce(&FirefoxSocks5Login::OnIOComplete, base::Unretained(this));
  if (request_->BytesRemaining() > 0) {
    return socket_->Write(request_.get(), request_->BytesRemaining(),
                          std::move(done),
                          NetworkTrafficAnnotationTag(traffic_annotation_));
  }
  return socket_->Read(reply_.get(), reply_->RemainingCapacity(),
                       std::move(done));
}

int FirefoxSocks5Login::DoLoop(int result) {
  while (result >= 0) {
    if (request_->BytesRemaining() > 0) {
      // As in SOCKS5ClientSocket, a write of nothing isn't an error.
      request_->DidConsume(result);
    } else if (result == 0) {
      socket_->NetLog().AddEvent(
          NetLogEventType::SOCKS_UNEXPECTEDLY_CLOSED_DURING_GREETING);
      return ERR_SOCKS_CONNECTION_FAILED;
    } else {
      reply_->set_offset(reply_->offset() + result);
      if (reply_->RemainingCapacity() == 0) {
        break;
      }
    }
    result = DoIO();
  }
  if (result < 0) {
    return result;
  }
  base::span<const uint8_t> reply = reply_->span_before_offset();
  if (reply[0] != kLoginVersion || reply[1] != kLoginAccepted) {
    socket_->NetLog().AddEventWithIntParams(NetLogEventType::SOCKS_SERVER_ERROR,
                                            "error_code", reply[1]);
    return ERR_SOCKS_CONNECTION_FAILED;
  }
  return OK;
}

void FirefoxSocks5Login::OnIOComplete(int result) {
  const int rv = DoLoop(result);
  if (rv != ERR_IO_PENDING) {
    std::move(callback_).Run(rv);
  }
}

std::vector<uint8_t> FirefoxSocks4aRequest(const std::string& user_id,
                                           const HostPortPair& destination) {
  // Version 4, connect.
  std::vector<uint8_t> request{0x04, 0x01};
  const auto port = base::U16ToBigEndian(destination.port());
  request.insert(request.end(), port.begin(), port.end());
  // 0.0.0.1, an address that can't be: the host's name follows.
  request.insert(request.end(), {0, 0, 0, 1});
  Append(request, user_id);
  request.push_back(0);
  Append(request, destination.host());
  request.push_back(0);
  return request;
}

}  // namespace net
