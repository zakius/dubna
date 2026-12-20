// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#include "extensions/browser/api/cookies/firefox_cookie_errors.h"

#include <optional>
#include <string>
#include <string_view>

#include "base/json/json_writer.h"
#include "base/strings/strcat.h"
#include "extensions/common/error_utils.h"
#include "net/cookies/parsed_cookie.h"
#include "url/origin.h"

namespace extensions::firefox_cookie_errors {

namespace {

using ExclusionReason = net::CookieInclusionStatus::ExclusionReason;

// Firefox's limits (CookieValidation.cpp's kMaxBytesPerCookie and
// kMaxBytesPerPath).
constexpr size_t kMaxNameAndValueSize = 4096;
constexpr size_t kMaxPathSize = 1024;

// Firefox's messages (netwerk/locales/en-US/necko.properties), with "*" for
// the cookie's name.
constexpr char kEmptyNameAndValueError[] =
    "Cookie with an empty name and an empty value has been rejected.";
constexpr char kOversizeError[] =
    "Cookie “*” is invalid because its size is too big. Max size "
    "is 4096 B.";
constexpr char kInvalidNameError[] =
    "Cookie “*” has been rejected for invalid characters in the "
    "name.";
constexpr char kInvalidValueError[] =
    "Cookie “*” has been rejected for invalid characters in the "
    "value.";
constexpr char kPathOversizeError[] =
    "Cookie “*” has been rejected because its path attribute is "
    "too big.";
constexpr char kInvalidPathError[] =
    "Cookie “*” has been rejected for invalid path.";
constexpr char kInvalidPrefixError[] =
    "Cookie “*” has been rejected for invalid prefix.";
constexpr char kSameSiteNoneError[] =
    "Cookie “*” rejected because it has the “SameSite=None” "
    "attribute but is missing the “secure” attribute.";
constexpr char kPartitionedError[] =
    "Cookie “*” has been rejected because it has the “Partitioned” "
    "attribute but is missing the “secure” attribute.";
// ext-cookies.js's, for a cookie's host that isn't valid.
constexpr char kInvalidDomainError[] = "Invalid domain: \"*\"";
// ext-cookies.js's, for a URL whose host has no base domain.
constexpr char kInvalidDomainUrlError[] = "Invalid domain url: \"*\"";
// Chromium's own, for a reason Firefox has no text for.
constexpr char kChromiumError[] = "Failed to parse or set cookie named \"*\".";

bool IsValidName(const std::string& name) {
  return net::ParsedCookie::ParseTokenString(name) == name &&
         net::ParsedCookie::IsValidCookieName(name);
}

bool IsValidValue(const std::string& value) {
  return net::ParsedCookie::ParseValueString(value) == value &&
         net::ParsedCookie::IsValidCookieValue(value);
}

// Whether `url`'s host has an empty label, so that Firefox finds no base
// domain for it.
bool HasEmptyLabel(const GURL& url) {
  return url.host().find("..") != std::string_view::npos;
}

}  // namespace

std::string PermissionDenied(const base::Value& details) {
  std::optional<std::string> json = base::WriteJson(details);
  return base::StrCat(
      {"Permission denied to set cookie ", json.value_or("{}")});
}

std::string InvalidHost(const api::cookies::Set::Params::Details& details,
                        const GURL& url) {
  if (!details.domain.value_or(std::string()).empty() || !HasEmptyLabel(url)) {
    return std::string();
  }
  return ErrorUtils::FormatErrorMessage(kInvalidDomainError, url.host());
}

std::string Rejected(const api::cookies::Set::Params::Details& details,
                     const base::Value& given,
                     const GURL& url,
                     const net::CookieInclusionStatus& status) {
  std::string name = details.name.value_or(std::string());
  std::string value = details.value.value_or(std::string());
  std::string domain = details.domain.value_or(std::string());
  std::string path = details.path.value_or(std::string());

  // Firefox checks the domain with the add-on's permission, before the
  // cookie. A domain that isn't the URL's host needs the host's base domain,
  // which a host with an empty label ("example..com") doesn't have.
  if (status.HasExclusionReason(ExclusionReason::EXCLUDE_INVALID_DOMAIN)) {
    if (!domain.empty() && HasEmptyLabel(url)) {
      return ErrorUtils::FormatErrorMessage(
          kInvalidDomainUrlError, url::Origin::Create(url).Serialize());
    }
    return PermissionDenied(given);
  }

  // Then the cookie, in the order of Firefox's CookieValidation.
  if (name.empty() && value.empty()) {
    return kEmptyNameAndValueError;
  }
  if (name.size() + value.size() > kMaxNameAndValueSize) {
    return ErrorUtils::FormatErrorMessage(kOversizeError, name);
  }
  if (!IsValidName(name)) {
    return ErrorUtils::FormatErrorMessage(kInvalidNameError, name);
  }
  if (!IsValidValue(value)) {
    return ErrorUtils::FormatErrorMessage(kInvalidValueError, name);
  }
  if (path.size() > kMaxPathSize) {
    return ErrorUtils::FormatErrorMessage(kPathOversizeError, name);
  }
  if (status.HasExclusionReason(ExclusionReason::EXCLUDE_INVALID_PATH)) {
    return ErrorUtils::FormatErrorMessage(kInvalidPathError, name);
  }
  if (status.HasExclusionReason(ExclusionReason::EXCLUDE_INVALID_PREFIX)) {
    return ErrorUtils::FormatErrorMessage(kInvalidPrefixError, name);
  }
  if (status.HasExclusionReason(
          ExclusionReason::EXCLUDE_SAMESITE_NONE_INSECURE)) {
    return ErrorUtils::FormatErrorMessage(kSameSiteNoneError, name);
  }
  // Firefox's cookie service asks this of a page's cookie, not of an add-on's;
  // Chromium's stores no partitioned cookie without it.
  if (status.HasExclusionReason(ExclusionReason::EXCLUDE_INVALID_PARTITIONED)) {
    return ErrorUtils::FormatErrorMessage(kPartitionedError, name);
  }
  return ErrorUtils::FormatErrorMessage(kChromiumError, name);
}

}  // namespace extensions::firefox_cookie_errors
