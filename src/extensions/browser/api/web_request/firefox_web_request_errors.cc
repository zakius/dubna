// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#include "extensions/browser/api/web_request/firefox_web_request_errors.h"

#include <algorithm>
#include <string>

#include "extensions/browser/api/web_request/permission_helper.h"
#include "extensions/browser/api/web_request/web_request_api_constants.h"
#include "extensions/browser/api/web_request/web_request_info.h"
#include "extensions/browser/extension_registry.h"
#include "extensions/common/extension.h"
#include "extensions/common/extension_set.h"
#include "extensions/common/firefox_add_on.h"
#include "net/base/net_errors.h"
#include "services/network/public/cpp/data_element.h"
#include "services/network/public/cpp/resource_request.h"
#include "services/network/public/cpp/resource_request_body.h"

namespace keys = extension_web_request_api_constants;

namespace extensions {

namespace {

struct FirefoxError {
  net::Error error;
  const char* name;
};

// What ChannelWrapper::GetErrorString() gives in Firefox. The first two are by
// far the most common.
constexpr FirefoxError kFirefoxErrors[] = {
    // Cancelled by an extension, and by the page or the user.
    {net::ERR_BLOCKED_BY_CLIENT, "NS_ERROR_ABORT"},
    {net::ERR_ABORTED, "NS_BINDING_ABORTED"},

    // The connection. Gecko has one error for each group
    // (ErrorAccordingToNSPR() in nsSocketTransport2.cpp).
    {net::ERR_CONNECTION_REFUSED, "NS_ERROR_CONNECTION_REFUSED"},
    {net::ERR_ADDRESS_UNREACHABLE, "NS_ERROR_CONNECTION_REFUSED"},
    {net::ERR_CONNECTION_RESET, "NS_ERROR_NET_RESET"},
    {net::ERR_CONNECTION_CLOSED, "NS_ERROR_NET_RESET"},
    {net::ERR_CONNECTION_ABORTED, "NS_ERROR_NET_RESET"},
    {net::ERR_EMPTY_RESPONSE, "NS_ERROR_NET_RESET"},
    {net::ERR_CONNECTION_TIMED_OUT, "NS_ERROR_NET_TIMEOUT"},
    {net::ERR_TIMED_OUT, "NS_ERROR_NET_TIMEOUT"},
    {net::ERR_CONTENT_LENGTH_MISMATCH, "NS_ERROR_NET_PARTIAL_TRANSFER"},
    {net::ERR_INCOMPLETE_CHUNKED_ENCODING, "NS_ERROR_NET_PARTIAL_TRANSFER"},
    {net::ERR_NAME_NOT_RESOLVED, "NS_ERROR_UNKNOWN_HOST"},
    {net::ERR_NAME_RESOLUTION_FAILED, "NS_ERROR_UNKNOWN_HOST"},
    {net::ERR_INTERNET_DISCONNECTED, "NS_ERROR_OFFLINE"},

    // The proxy. ERR_TUNNEL_CONNECTION_FAILED isn't here: Gecko has an error
    // for each status the proxy may answer with, and Chromium doesn't say
    // which it was.
    {net::ERR_PROXY_CONNECTION_FAILED, "NS_ERROR_PROXY_CONNECTION_REFUSED"},
    {net::ERR_SOCKS_CONNECTION_FAILED, "NS_ERROR_PROXY_CONNECTION_REFUSED"},

    // The request.
    {net::ERR_TOO_MANY_REDIRECTS, "NS_ERROR_REDIRECT_LOOP"},
    {net::ERR_UNSAFE_PORT, "NS_ERROR_PORT_ACCESS_NOT_ALLOWED"},
    {net::ERR_CACHE_MISS, "NS_ERROR_DOCUMENT_NOT_CACHED"},
    {net::ERR_UPLOAD_STREAM_REWIND_NOT_SUPPORTED,
     "NS_ERROR_NET_BODY_NOT_REPLAYABLE"},

    // Certificates, for which Gecko gives a sentence in Firefox's language
    // (nsserrors.ftl), not a name. Always English here.
    {net::ERR_CERT_COMMON_NAME_INVALID,
     "Unable to communicate securely with peer: requested domain name does not "
     "match the server\u2019s certificate."},
    {net::ERR_CERT_DATE_INVALID, "Peer\u2019s Certificate has expired."},
    {net::ERR_CERT_AUTHORITY_INVALID,
     "Peer\u2019s Certificate issuer is not recognized."},
    {net::ERR_CERT_REVOKED, "Peer\u2019s Certificate has been revoked."},
    {net::ERR_CERT_WEAK_SIGNATURE_ALGORITHM,
     "The certificate was signed using a signature algorithm that is disabled "
     "because it is not secure."},
    {net::ERR_CERT_WEAK_KEY,
     "The server presented a certificate with a key size that is too small to "
     "establish a secure connection."},
};

bool IsFirefoxAddOnId(const PermissionHelper* permission_helper,
                      const ExtensionId& extension_id) {
  const Extension* extension =
      permission_helper->extension_registry()->enabled_extensions().GetByID(
          extension_id);
  return extension && IsFirefoxAddOn(*extension);
}

}  // namespace

bool HasStreamedBody(const network::ResourceRequest& request) {
  return request.request_body &&
         std::ranges::any_of(
             *request.request_body->elements(),
             [](const network::DataElement& element) {
               return element.type() ==
                      network::DataElement::Tag::kChunkedDataPipe;
             });
}

void SetFirefoxWebRequestErrors(bool has_streamed_body,
                                bool has_response,
                                const PermissionHelper* permission_helper,
                                const ExtensionId& extension_id,
                                base::DictValue& details) {
  const std::string* error = details.FindString(keys::kErrorKey);
  base::DictValue* request_body =
      has_streamed_body ? details.FindDict(keys::kRequestBodyKey) : nullptr;
  if ((!error && !request_body) ||
      !IsFirefoxAddOnId(permission_helper, extension_id)) {
    return;
  }
  if (request_body) {
    // WebRequestUpload.sys.mjs.
    request_body->Set(keys::kRequestBodyErrorKey,
                      "The request body is streamed and cannot be read");
  }
  if (error && has_response && *error == net::ErrorToString(net::ERR_FAILED)) {
    details.Set(keys::kErrorKey, "NS_BINDING_ABORTED");
  } else if (error) {
    for (const FirefoxError& firefox_error : kFirefoxErrors) {
      if (*error == net::ErrorToString(firefox_error.error)) {
        details.Set(keys::kErrorKey, firefox_error.name);
        break;
      }
    }
  }
}

bool NoteFirefoxRedirect(const PermissionHelper* permission_helper,
                         const ExtensionId& extension_id,
                         const WebRequestInfo& request) {
  if (!IsFirefoxAddOnId(permission_helper, extension_id)) {
    return false;
  }
  if (request.firefox_streamed_body) {
    request.firefox_redirect_refused = true;
  }
  return true;
}

bool IsFirefoxRedirectRefused(const WebRequestInfo& request) {
  return request.firefox_redirect_refused;
}

}  // namespace extensions
