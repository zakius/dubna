// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#ifndef NET_SOCKET_FIREFOX_SOCKS_LOGIN_H_
#define NET_SOCKET_FIREFOX_SOCKS_LOGIN_H_

#include <stdint.h>

#include <array>
#include <memory>
#include <string>
#include <vector>

#include "base/memory/raw_ptr.h"
#include "base/memory/scoped_refptr.h"
#include "net/base/completion_once_callback.h"
#include "net/base/host_port_pair.h"
#include "net/base/proxy_chain.h"
#include "net/traffic_annotation/network_traffic_annotation.h"

// Firefox add-ons (dubna's webextensions/README.md): what Chromium's SOCKS
// clients lack for the proxies of proxy.onRequest (firefox_proxy_options.h).
namespace net {

class DrainableIOBuffer;
class GrowableIOBuffer;
class StreamSocket;

// SOCKS 5's number for a login by username and password.
inline constexpr uint8_t kFirefoxSocks5LoginMethod = 0x02;

// The greeting to a proxy with a login. As in Firefox, it offers nothing else,
// so a proxy that takes no login refuses the connection.
inline constexpr std::array<uint8_t, 3> kFirefoxSocks5LoginGreeting{
    0x05, 0x01, kFirefoxSocks5LoginMethod};

// The login to a SOCKS 5 proxy (RFC 1929), between the greeting and the
// request.
class FirefoxSocks5Login {
 public:
  // Null for a proxy without a username.
  static std::unique_ptr<FirefoxSocks5Login> Create(
      const ProxyChain& proxy_chain);

  FirefoxSocks5Login(const FirefoxSocks5Login&) = delete;
  FirefoxSocks5Login& operator=(const FirefoxSocks5Login&) = delete;
  ~FirefoxSocks5Login();

  // Logs in over `socket`, which must outlive this. OK once the proxy took the
  // login, a net error, or ERR_IO_PENDING, after which `callback` gets one of
  // these; it may delete this.
  int Start(StreamSocket* socket,
            const NetworkTrafficAnnotationTag& traffic_annotation,
            CompletionOnceCallback callback);

 private:
  FirefoxSocks5Login(const std::string& username, const std::string& password);

  // Writes what is left of the request, then reads what is left of the reply.
  int DoIO();
  int DoLoop(int result);
  void OnIOComplete(int result);

  scoped_refptr<DrainableIOBuffer> request_;
  scoped_refptr<GrowableIOBuffer> reply_;
  raw_ptr<StreamSocket> socket_ = nullptr;
  MutableNetworkTrafficAnnotationTag traffic_annotation_;
  CompletionOnceCallback callback_;
};

// The request to a SOCKS 4a proxy, which looks up the host of `destination`
// itself, with the username `user_id`.
std::vector<uint8_t> FirefoxSocks4aRequest(const std::string& user_id,
                                           const HostPortPair& destination);

}  // namespace net

#endif  // NET_SOCKET_FIREFOX_SOCKS_LOGIN_H_
