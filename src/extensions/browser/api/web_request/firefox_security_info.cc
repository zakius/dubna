// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#include "extensions/browser/api/web_request/firefox_security_info.h"

#include <stdint.h>

#include <algorithm>
#include <memory>
#include <optional>
#include <string_view>
#include <utility>

#include "base/base64.h"
#include "base/containers/adapters.h"
#include "base/containers/span.h"
#include "base/functional/bind.h"
#include "base/hash/sha1.h"
#include "base/memory/scoped_refptr.h"
#include "base/no_destructor.h"
#include "base/strings/strcat.h"
#include "base/strings/string_number_conversions.h"
#include "base/time/time.h"
#include "content/public/browser/browser_context.h"
#include "content/public/browser/render_process_host.h"
#include "content/public/browser/storage_partition.h"
#include "content/public/browser/web_contents.h"
#include "crypto/hash.h"
#include "extensions/browser/api/web_request/extension_web_request_event_router.h"
#include "extensions/browser/api/web_request/permission_helper.h"
#include "extensions/browser/api/web_request/web_request_api_constants.h"
#include "extensions/browser/api/web_request/web_request_api_helpers.h"
#include "extensions/browser/api/web_request/web_request_info.h"
#include "extensions/browser/api/web_request/web_request_permissions.h"
#include "extensions/browser/extension_registry.h"
#include "extensions/common/api/web_request.h"
#include "extensions/common/api/web_request/web_request_resource_type.h"
#include "extensions/common/extension.h"
#include "extensions/common/firefox_add_on.h"
#include "extensions/common/mojom/api_permission_id.mojom.h"
#include "extensions/common/permissions/permissions_data.h"
#include "mojo/public/cpp/bindings/callback_helpers.h"
#include "net/cert/cert_status_flags.h"
#include "net/cert/ct_policy_status.h"
#include "net/cert/key_pinning_state_chrome.h"
#include "net/cert/time_conversions.h"
#include "net/cert/x509_certificate.h"
#include "net/cert/x509_util.h"
#include "net/ssl/ssl_connection_status_flags.h"
#include "net/ssl/ssl_info.h"
#include "services/network/public/cpp/resource_request.h"
#include "services/network/public/mojom/network_context.mojom.h"
#include "services/network/public/mojom/url_loader_factory.mojom.h"
#include "services/network/public/mojom/url_response_head.mojom.h"
#include "third_party/boringssl/src/include/openssl/bytestring.h"
#include "third_party/boringssl/src/include/openssl/mem.h"
#include "third_party/boringssl/src/include/openssl/pool.h"
#include "third_party/boringssl/src/include/openssl/ssl.h"
#include "third_party/boringssl/src/pki/parse_name.h"
#include "third_party/boringssl/src/pki/parsed_certificate.h"

namespace extensions {

namespace {

namespace keys = extension_web_request_api_constants;

struct Name {
  uint16_t value;
  const char* name;
};

// getKeaGroupName() in Firefox's nsNSSCallbacks.cpp.
constexpr Name kKeyExchangeGroups[] = {
    {SSL_GROUP_SECP256R1, "P256"},
    {SSL_GROUP_SECP384R1, "P384"},
    {SSL_GROUP_SECP521R1, "P521"},
    {SSL_GROUP_X25519, "x25519"},
    {SSL_GROUP_X25519_MLKEM768, "mlkem768x25519"},
    {SSL_GROUP_MLKEM1024, "mlkem1024"},
};

// Firefox's EnabledSignatureSchemes.h.
constexpr Name kSignatureSchemes[] = {
    {SSL_SIGN_ML_DSA_44, "ML-DSA-44"},
    {SSL_SIGN_ML_DSA_65, "ML-DSA-65"},
    {SSL_SIGN_ML_DSA_87, "ML-DSA-87"},
    {SSL_SIGN_ECDSA_SECP256R1_SHA256, "ECDSA-P256-SHA256"},
    {SSL_SIGN_ECDSA_SECP384R1_SHA384, "ECDSA-P384-SHA384"},
    {SSL_SIGN_ECDSA_SECP521R1_SHA512, "ECDSA-P521-SHA512"},
    {SSL_SIGN_RSA_PSS_RSAE_SHA256, "RSA-PSS-SHA256"},
    {SSL_SIGN_RSA_PSS_RSAE_SHA384, "RSA-PSS-SHA384"},
    {SSL_SIGN_RSA_PSS_RSAE_SHA512, "RSA-PSS-SHA512"},
    {SSL_SIGN_RSA_PKCS1_SHA256, "RSA-PKCS1-SHA256"},
    {SSL_SIGN_RSA_PKCS1_SHA384, "RSA-PKCS1-SHA384"},
    {SSL_SIGN_RSA_PKCS1_SHA512, "RSA-PKCS1-SHA512"},
    {SSL_SIGN_ECDSA_SHA1, "ECDSA-SHA1"},
    {SSL_SIGN_RSA_PKCS1_SHA1, "RSA-PKCS1-SHA1"},
};

// The names that NSS gives a certificate name's attributes (alg1485.c), by
// their object identifiers.
struct AttributeName {
  std::string_view oid;
  std::string_view name;
};
constexpr AttributeName kAttributeNames[] = {
    {"2.5.4.3", "CN"},
    {"2.5.4.8", "ST"},
    {"2.5.4.10", "O"},
    {"2.5.4.11", "OU"},
    {"2.5.4.46", "dnQualifier"},
    {"2.5.4.6", "C"},
    {"2.5.4.5", "serialNumber"},
    {"2.5.4.7", "L"},
    {"2.5.4.12", "title"},
    {"2.5.4.4", "SN"},
    {"2.5.4.42", "givenName"},
    {"2.5.4.43", "initials"},
    {"2.5.4.44", "generationQualifier"},
    {"0.9.2342.19200300.100.1.25", "DC"},
    {"0.9.2342.19200300.100.1.3", "MAIL"},
    {"0.9.2342.19200300.100.1.1", "UID"},
    {"2.5.4.16", "postalAddress"},
    {"2.5.4.17", "postalCode"},
    {"2.5.4.18", "postOfficeBox"},
    {"2.5.4.51", "houseIdentifier"},
    {"1.2.840.113549.1.9.1", "E"},
    {"2.5.4.9", "STREET"},
    {"2.5.4.65", "pseudonym"},
    {"1.3.6.1.4.1.311.60.2.1.1", "incorporationLocality"},
    {"1.3.6.1.4.1.311.60.2.1.2", "incorporationState"},
    {"1.3.6.1.4.1.311.60.2.1.3", "incorporationCountry"},
    {"2.5.4.15", "businessCategory"},
    {"2.5.4.41", "name"},
};

// `bytes` as Firefox shows a fingerprint or a serial number: 0A:1B.
std::string ColonHex(base::span<const uint8_t> bytes) {
  std::string hex;
  for (uint8_t byte : bytes) {
    if (!hex.empty()) {
      hex += ':';
    }
    base::AppendHexEncodedByte(byte, hex);
  }
  return hex;
}

// NSS's escapeAndQuote(): a value with a special character goes in quotes.
std::string EscapeAndQuote(std::string_view value) {
  std::string escaped;
  for (char c : value) {
    if (static_cast<uint8_t>(c) < 0x20 || c == 0x7f) {
      escaped += '\\';
      escaped += base::HexEncodeLower(std::string_view(&c, 1u));
      continue;
    }
    if (c == '"' || c == '\\') {
      escaped += '\\';
    }
    escaped += c;
  }
  const bool needs_quotes =
      value.find_first_of(",=\"\r\n+<>#;\\") != std::string_view::npos ||
      value.find("  ") != std::string_view::npos || value.starts_with(' ') ||
      value.ends_with(' ');
  return needs_quotes ? base::StrCat({"\"", escaped, "\""}) : escaped;
}

std::string AttributeTypeName(bssl::der::Input type) {
  CBS cbs;
  CBS_init(&cbs, type.data(), type.size());
  bssl::UniquePtr<char> text(CBS_asn1_oid_to_text(&cbs));
  if (!text) {
    return std::string();
  }
  const std::string_view oid(text.get());
  for (const AttributeName& attribute : kAttributeNames) {
    if (attribute.oid == oid) {
      return std::string(attribute.name);
    }
  }
  return base::StrCat({"OID.", oid});
}

// A certificate's subject or issuer as NSS writes it, the most specific part
// first: CN=example.com,O="Example, Inc.",C=US.
std::string NameToString(bssl::der::Input name_tlv) {
  bssl::RDNSequence rdns;
  std::string result;
  if (!bssl::ParseName(name_tlv, &rdns)) {
    return result;
  }
  for (const bssl::RelativeDistinguishedName& rdn : base::Reversed(rdns)) {
    std::string_view separator = result.empty() ? "" : ",";
    for (const bssl::X509NameAttribute& attribute : rdn) {
      std::string value;
      if (!attribute.ValueAsString(&value)) {
        value = base::StrCat({"#", base::HexEncodeLower(attribute.value)});
      } else {
        value = EscapeAndQuote(value);
      }
      base::StrAppend(
          &result, {separator, AttributeTypeName(attribute.type), "=", value});
      separator = "+";
    }
  }
  return result;
}

double ToMilliseconds(const bssl::der::GeneralizedTime& time) {
  base::Time result;
  // Firefox gives 0 for a time that it can't tell.
  return net::GeneralizedTimeToTime(time, &result)
             ? result.InMillisecondsFSinceUnixEpoch()
             : 0;
}

// Firefox's CertificateInfo.
base::DictValue DescribeCertificate(CRYPTO_BUFFER* buffer,
                                    bool is_built_in_root,
                                    bool raw_der) {
  const base::span<const uint8_t> der =
      net::x509_util::CryptoBufferAsSpan(buffer);
  base::DictValue certificate;
  if (std::shared_ptr<const bssl::ParsedCertificate> parsed =
          bssl::ParsedCertificate::Create(
              bssl::UpRef(buffer),
              net::x509_util::DefaultParseCertificateOptions(),
              /*errors=*/nullptr)) {
    const bssl::ParsedTbsCertificate& tbs = parsed->tbs();
    certificate.Set("subject", NameToString(tbs.subject_tlv));
    certificate.Set("issuer", NameToString(tbs.issuer_tlv));
    certificate.Set("validity",
                    base::DictValue()
                        .Set("start", ToMilliseconds(tbs.validity_not_before))
                        .Set("end", ToMilliseconds(tbs.validity_not_after)));
    certificate.Set("serialNumber", ColonHex(tbs.serial_number));
    certificate.Set(
        "subjectPublicKeyInfoDigest",
        base::DictValue().Set(
            "sha256", base::Base64Encode(crypto::hash::Sha256(tbs.spki_tlv))));
  }
  certificate.Set("fingerprint",
                  base::DictValue()
                      .Set("sha1", ColonHex(base::SHA1Hash(der)))
                      .Set("sha256", ColonHex(crypto::hash::Sha256(der))));
  certificate.Set("isBuiltInRoot", is_built_in_root);
  if (raw_der) {
    base::ListValue bytes;
    bytes.reserve(der.size());
    for (uint8_t byte : der) {
      bytes.Append(byte);
    }
    certificate.Set("rawDER", std::move(bytes));
  }
  return certificate;
}

// Leaves `key` out for a value without a name: 0 is unknown.
template <size_t N>
void SetName(const Name (&names)[N],
             uint16_t value,
             std::string_view key,
             base::DictValue& result) {
  for (const Name& name : names) {
    if (name.value == value) {
      result.Set(key, name.name);
      return;
    }
  }
}

void SetProtocolAndCipher(int connection_status, base::DictValue& result) {
  switch (net::SSLConnectionStatusToVersion(connection_status)) {
    case net::SSL_CONNECTION_VERSION_TLS1_2:
      result.Set("protocolVersion", "TLSv1.2");
      break;
    case net::SSL_CONNECTION_VERSION_TLS1_3:
    // QUIC's handshake is TLS 1.3, and Firefox calls it that.
    case net::SSL_CONNECTION_VERSION_QUIC:
      result.Set("protocolVersion", "TLSv1.3");
      break;
    default:
      result.Set("protocolVersion", "unknown");
  }
  if (const SSL_CIPHER* cipher = SSL_get_cipher_by_value(
          net::SSLConnectionStatusToCipherSuite(connection_status))) {
    result.Set("cipherSuite", SSL_CIPHER_standard_name(cipher));
    result.Set("secretKeyLength", SSL_CIPHER_get_bits(cipher, nullptr));
  }
}

// The certificate error that the user, or a command line switch, let pass.
// Firefox names one, in this order.
void SetOverriddenError(net::CertStatus status, base::DictValue& result) {
  const net::CertStatus errors = status & net::CERT_STATUS_ALL_ERRORS;
  if (!errors) {
    return;
  }
  if (errors &
      ~(net::CERT_STATUS_COMMON_NAME_INVALID | net::CERT_STATUS_DATE_INVALID)) {
    result.Set("overridableErrorCategory", "trust_error");
    result.Set("isUntrusted", true);
  } else if (errors & net::CERT_STATUS_COMMON_NAME_INVALID) {
    result.Set("overridableErrorCategory", "domain_mismatch");
    result.Set("isDomainMismatch", true);
  } else {
    result.Set("overridableErrorCategory", "expired_or_not_yet_valid");
    result.Set("isNotValidAtThisTime", true);
  }
}

void SetCertificateTransparency(const net::SSLInfo& ssl_info,
                                base::DictValue& result) {
  const char* status = nullptr;
  if (!ssl_info.is_issued_by_known_root) {
    // The policy is for the roots that the browser ships.
    status = "not_applicable";
  } else {
    switch (ssl_info.ct_policy_compliance) {
      case net::ct::CTPolicyCompliance::CT_POLICY_COMPLIES_VIA_SCTS:
        status = "policy_compliant";
        break;
      case net::ct::CTPolicyCompliance::CT_POLICY_NOT_ENOUGH_SCTS:
        status = "policy_not_enough_scts";
        break;
      case net::ct::CTPolicyCompliance::CT_POLICY_NOT_DIVERSE_SCTS:
        status = "policy_not_diverse_scts";
        break;
      default:
        return;
    }
  }
  result.Set("certificateTransparencyStatus", status);
}

// Whether the browser's own list pins the keys of `host`, which the network
// service checks too. Chromium's component updater could replace that list, but
// these browsers don't ask Google for components.
bool HasPinnedKeys(const std::string& host) {
  static const base::NoDestructor<scoped_refptr<net::KeyPinningStateChrome>>
      pins(net::KeyPinningStateChrome::CreateForCompiledIn());
  return (*pins)->HasPublicKeyPins(host);
}

// Firefox's SecurityInfo (SecurityInfo.sys.mjs) of a connection, without hsts
// and hpkp, which are its host's.
base::DictValue DescribeConnection(const net::SSLInfo& ssl_info,
                                   bool certificate_chain,
                                   bool raw_der) {
  base::DictValue result;
  // Firefox's "broken" is a connection that failed, which never gets to
  // onHeadersReceived. Its "weak" is TLS 1.1 and older, which Chromium doesn't
  // speak. A certificate error that the user let pass stays "secure".
  result.Set("state", "secure");
  SetProtocolAndCipher(ssl_info.connection_status, result);
  SetName(kKeyExchangeGroups, ssl_info.key_exchange_group, "keaGroupName",
          result);
  SetName(kSignatureSchemes, ssl_info.peer_signature_algorithm,
          "signatureSchemeName", result);
  SetOverriddenError(ssl_info.cert_status, result);
  result.Set("isExtendedValidation",
             !!(ssl_info.cert_status & net::CERT_STATUS_IS_EV));
  SetCertificateTransparency(ssl_info, result);
  result.Set("usedEch", ssl_info.encrypted_client_hello);
  // Chromium doesn't offer them.
  result.Set("usedDelegatedCredentials", false);
  // With the flag, it may have asked for OCSP or for a CRL.
  if (!(ssl_info.cert_status & net::CERT_STATUS_REV_CHECKING_ENABLED)) {
    result.Set("usedOcsp", false);
  }

  base::ListValue certificates;
  certificates.Append(DescribeCertificate(ssl_info.cert->cert_buffer(),
                                          /*is_built_in_root=*/false, raw_der));
  if (certificate_chain) {
    const auto issuers = ssl_info.cert->intermediate_buffers();
    for (size_t i = 0; i < issuers.size(); ++i) {
      // A verified chain ends with its root.
      const bool is_built_in_root =
          ssl_info.is_issued_by_known_root && i + 1 == issuers.size();
      certificates.Append(
          DescribeCertificate(issuers[i].get(), is_built_in_root, raw_der));
    }
  }
  result.Set("certificates", std::move(certificates));
  return result;
}

bool MaySeeRequest(const WebRequestInfo& request,
                   content::BrowserContext* request_context,
                   const Extension& extension,
                   content::BrowserContext* extension_context) {
  PermissionHelper* helper = PermissionHelper::Get(request_context);
  // Only a <webview>'s embedder sees its requests.
  return !request.is_web_view &&
         !WebRequestPermissions::HideRequest(helper, request) &&
         WebRequestPermissions::CanExtensionAccessURL(
             helper, extension.id(), request.url, request.frame_data.tab_id,
             /*crosses_incognito=*/extension_context != request_context,
             WebRequestPermissions::
                 REQUIRE_HOST_PERMISSION_FOR_URL_AND_INITIATOR,
             request.initiator,
             request.web_request_type) == PermissionsData::PageAccess::kAllowed;
}

// The partition whose network context made `request`: a container has its own,
// with its own HSTS hosts.
content::StoragePartition* PartitionOf(const WebRequestInfo& request,
                                       content::BrowserContext* context) {
  if (content::WebContents* contents =
          content::WebContents::FromFrameTreeNodeId(
              request.navigation_frame_tree_node_id)) {
    return context->GetStoragePartition(contents->GetSiteInstance());
  }
  if (content::RenderProcessHost* process =
          content::RenderProcessHost::FromID(request.global_id.child_id)) {
    return process->GetStoragePartition();
  }
  return context->GetDefaultStoragePartition();
}

}  // namespace

bool MayAskFirefoxSecurityInfo(content::BrowserContext* context,
                               const ExtensionId& extension_id,
                               const std::string& event_name,
                               bool is_blocking) {
  if (!is_blocking || event_name != keys::kOnHeadersReceivedEvent) {
    return false;
  }
  const Extension* extension =
      ExtensionRegistry::Get(context)->GetInstalledExtension(extension_id);
  return extension && IsFirefoxAddOn(*extension);
}

bool WebRequestEventRouter::HasSecurityInfoOptionListener(
    content::BrowserContext* browser_context) {
  for (content::BrowserContext* context :
       {browser_context, GetCrossBrowserContext(browser_context)}) {
    const auto data = data_.find(GetBrowserContextID(context));
    if (data == data_.end()) {
      continue;
    }
    for (const ListenerMap* map :
         {&data->second.active_listeners, &data->second.inactive_listeners}) {
      for (const auto& [event_name, listeners] : *map) {
        if (std::ranges::any_of(listeners, [](const auto& listener) {
              return listener->extra_info_spec &
                     extension_web_request_api_helpers::ExtraInfoSpec::
                         SECURITY_INFO;
            })) {
          return true;
        }
      }
    }
  }
  return false;
}

void TakeFirefoxSecurityInfo(content::BrowserContext* context,
                             const network::ResourceRequest& request,
                             uint32_t options,
                             network::mojom::URLResponseHead& response,
                             WebRequestInfo& info) {
  if (!response.ssl_info) {
    return;
  }
  if (WebRequestEventRouter::Get(context)->HasSecurityInfoListenerForRequest(
          context, &info)) {
    info.AddSslInfo(response.ssl_info);
  }
  // PopulateOptions() and BuildResponseHead() in the network service.
  const bool client_has_it =
      (options & network::mojom::kURLLoadOptionSendSSLInfoWithResponse) ||
      request.devtools_request_id ||
      ((options &
        network::mojom::kURLLoadOptionSendSSLInfoForCertificateError) &&
       net::IsCertStatusError(response.cert_status));
  if (!client_has_it) {
    response.ssl_info.reset();
  }
}

ExtensionFunction::ResponseAction WebRequestGetSecurityInfoFunction::Run() {
  EXTENSION_FUNCTION_VALIDATE(extension() && IsFirefoxAddOn(*extension()));
  std::optional<api::web_request::GetSecurityInfo::Params> params =
      api::web_request::GetSecurityInfo::Params::Create(args());
  EXTENSION_FUNCTION_VALIDATE(params);

  uint64_t request_id = 0;
  if (!extension()->permissions_data()->HasAPIPermission(
          mojom::APIPermissionID::kWebRequestBlocking) ||
      !base::StringToUint64(params->request_id, &request_id)) {
    return RespondNow(NoArguments());
  }
  const WebRequestEventRouter::FirefoxHeldResponse held =
      WebRequestEventRouter::Get(browser_context())
          ->GetFirefoxHeldResponse(request_id, extension_id());
  if (!held.request || !MaySeeRequest(*held.request, held.browser_context,
                                      *extension(), browser_context())) {
    return RespondNow(NoArguments());
  }

  const WebRequestInfo& request = *held.request;
  if (!request.url.SchemeIsCryptographic()) {
    return RespondNow(
        WithArguments(base::DictValue().Set("state", "insecure")));
  }
  // Not known: no listener of a Firefox add-on matched the request when its
  // headers came, or the response isn't from the network service.
  if (!request.ssl_info || !request.ssl_info->is_valid()) {
    return RespondNow(NoArguments());
  }

  const bool certificate_chain =
      params->options && params->options->certificate_chain.value_or(false);
  const bool raw_der =
      params->options && params->options->raw_der.value_or(false);
  base::DictValue security_info =
      DescribeConnection(*request.ssl_info, certificate_chain, raw_der);
  security_info.Set("hpkp", HasPinnedKeys(request.url.GetHost()));
  PartitionOf(request, held.browser_context)
      ->GetNetworkContext()
      ->IsHSTSActiveForHost(
          request.url.GetHost(),
          request.web_request_type == WebRequestResourceType::MAIN_FRAME,
          mojo::WrapCallbackWithDefaultInvokeIfNotRun(
              base::BindOnce(&WebRequestGetSecurityInfoFunction::OnHstsKnown,
                             this, std::move(security_info)),
              false));
  return RespondLater();
}

void WebRequestGetSecurityInfoFunction::OnHstsKnown(
    base::DictValue security_info,
    bool is_hsts) {
  security_info.Set("hsts", is_hsts);
  Respond(WithArguments(std::move(security_info)));
}

}  // namespace extensions
