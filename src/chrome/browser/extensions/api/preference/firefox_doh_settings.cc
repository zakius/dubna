// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#include "chrome/browser/extensions/api/preference/firefox_doh_settings.h"

#include <algorithm>
#include <array>
#include <functional>
#include <optional>
#include <utility>
#include <vector>

#include "base/check.h"
#include "base/files/file_path.h"
#include "base/functional/bind.h"
#include "base/json/json_writer.h"
#include "base/strings/strcat.h"
#include "base/strings/string_number_conversions.h"
#include "base/strings/string_util.h"
#include "chrome/browser/browser_process.h"
#include "chrome/browser/extensions/api/preference/firefox_stored_settings.h"
#include "chrome/browser/net/secure_dns_config.h"
#include "chrome/browser/profiles/profile.h"
#include "chrome/browser/profiles/profile_attributes_storage.h"
#include "chrome/browser/profiles/profile_manager.h"
#include "chrome/common/pref_names.h"
#include "components/prefs/pref_service.h"
#include "extensions/browser/extension_util.h"
#include "net/base/ip_address.h"
#include "net/dns/public/dns_over_https_config.h"
#include "net/dns/public/dns_over_https_server_config.h"
#include "net/dns/public/doh_provider_entry.h"
#include "url/gurl.h"
#include "url/url_constants.h"

namespace extensions {

namespace {

// DoHConfig's properties.
constexpr char kMode[] = "mode";
constexpr char kUrl[] = "url";
constexpr char kBootstrapAddress[] = "bootstrapAddress";
constexpr char kExcludedDomains[] = "excludedDomains";
constexpr std::string_view kProperties[] = {kMode, kUrl, kBootstrapAddress,
                                            kExcludedDomains};

constexpr char kDefault[] = "default";
constexpr char kOff[] = "off";
constexpr char kDohFirst[] = "doh-first";
constexpr char kDohOnly[] = "doh-only";

// Secure DNS in Local State. The servers come first, so that secure mode
// doesn't start without one.
constexpr const char* kSecureDnsPrefs[] = {prefs::kDnsOverHttpsTemplates,
                                           prefs::kDnsOverHttpsMode};

// kFirefoxDohState's keys: the folder of the profile whose add-on's value is
// there, the values of kSecureDnsPrefs that it wrote and that the user had,
// without the ones that aren't set, and its excludedDomains, if it has any.
constexpr char kProfile[] = "profile";
constexpr char kWritten[] = "written";
constexpr char kUser[] = "user";
constexpr char kExcluded[] = "excluded";

PrefService& LocalState() {
  return *g_browser_process->local_state();
}

bool IsManaged() {
  return std::ranges::any_of(kSecureDnsPrefs, [](const char* pref) {
    return LocalState().IsManagedPreference(pref);
  });
}

std::string ProfileFolder(const Profile& profile) {
  return profile.GetBaseName().AsUTF8Unsafe();
}

// Whether an add-on's value is in Local State, from `profile`.
bool HasSecureDns(const Profile& profile) {
  const std::string* folder =
      LocalState().GetDict(kFirefoxDohState).FindString(kProfile);
  return folder && *folder == ProfileFolder(profile);
}

// The same, from another profile that the user hasn't deleted.
bool AnotherProfileHasSecureDns(const Profile& profile) {
  const std::string* folder =
      LocalState().GetDict(kFirefoxDohState).FindString(kProfile);
  ProfileManager* manager = g_browser_process->profile_manager();
  return folder && *folder != ProfileFolder(profile) &&
         manager->GetProfileAttributesStorage().GetProfileAttributesWithPath(
             manager->user_data_dir().Append(
                 base::FilePath::FromUTF8Unsafe(*folder)));
}

base::DictValue ReadSecureDns() {
  base::DictValue values;
  for (const char* pref : kSecureDnsPrefs) {
    if (const base::Value* value = LocalState().GetUserPrefValue(pref)) {
      values.Set(pref, value->Clone());
    }
  }
  return values;
}

void WriteSecureDns(const base::DictValue& values) {
  for (const char* pref : kSecureDnsPrefs) {
    if (const base::Value* value = values.Find(pref)) {
      LocalState().Set(pref, *value);
    } else {
      LocalState().ClearPref(pref);
    }
  }
}

// Whether secure DNS is still as an add-on set it: the user hasn't changed it.
bool IsAsWritten() {
  const base::DictValue* written =
      LocalState().GetDict(kFirefoxDohState).FindDict(kWritten);
  return written && *written == ReadSecureDns();
}

// The server for an add-on's config without a url: Firefox's own default.
const std::string& DefaultServer() {
  const net::DohProviderEntry::List& providers =
      net::DohProviderEntry::GetList();
  const auto provider =
      std::ranges::find(providers, "Cloudflare",
                        [](const auto& entry) { return entry->provider; });
  CHECK(provider != providers.end());
  return (*provider)->doh_server_config.server_template();
}

// The values of kSecureDnsPrefs for an add-on's config.
base::DictValue SecureDnsFor(const base::DictValue& config) {
  base::DictValue values;
  const std::string* mode = config.FindString(kMode);
  if (!mode || *mode == kDefault) {
    return values;
  }
  if (*mode == kOff) {
    values.Set(prefs::kDnsOverHttpsMode, SecureDnsConfig::kModeOff);
    return values;
  }
  values.Set(prefs::kDnsOverHttpsMode, *mode == kDohOnly
                                           ? SecureDnsConfig::kModeSecure
                                           : SecureDnsConfig::kModeAutomatic);
  net::DnsOverHttpsServerConfig::Endpoints endpoints;
  if (const std::string* text = config.FindString(kBootstrapAddress)) {
    net::IPAddress address;
    CHECK(address.AssignFromIPLiteral(*text));
    endpoints.push_back({address});
  }
  const std::string* url = config.FindString(kUrl);
  std::optional<net::DnsOverHttpsServerConfig> server =
      net::DnsOverHttpsServerConfig::FromString(url ? *url : DefaultServer(),
                                                std::move(endpoints));
  CHECK(server);
  values.Set(prefs::kDnsOverHttpsTemplates,
             net::DnsOverHttpsConfig({std::move(*server)}).ToString());
  return values;
}

// Whether an add-on of the profile sets dns.dohSettings.
bool IsControlled(const Profile& profile) {
  return profile.GetPrefs()
      ->FindPreference(kFirefoxDohSettings)
      ->IsExtensionControlled();
}

// Brings the profile's pref to Local State. `is_set`: for a set(), after which
// the add-on's value wins over the user's and another profile's.
void Update(Profile& profile, bool is_set) {
  const bool mine = HasSecureDns(profile);
  const bool as_written = IsAsWritten();
  const base::DictValue state = LocalState().GetDict(kFirefoxDohState).Clone();
  const bool others = AnotherProfileHasSecureDns(profile);

  if (!IsControlled(profile)) {
    if (!others && !state.empty()) {
      LocalState().ClearPref(kFirefoxDohState);
      if (as_written) {
        WriteSecureDns(*state.FindDict(kUser));
        // Another open profile's add-on may have set a value too, which this
        // one covered. A closed profile brings its own once it opens.
        for (Profile* open :
             g_browser_process->profile_manager()->GetLoadedProfiles()) {
          if (IsControlled(*open)) {
            Update(*open, /*is_set=*/false);
            break;
          }
        }
      }
    }
    return;
  }

  if (!is_set && (others || (mine && !as_written))) {
    return;
  }
  const base::DictValue& config =
      profile.GetPrefs()->GetDict(kFirefoxDohSettings);
  base::DictValue written = SecureDnsFor(config);
  auto new_state = base::DictValue()
                       .Set(kProfile, ProfileFolder(profile))
                       .Set(kWritten, written.Clone())
                       .Set(kUser, as_written ? state.FindDict(kUser)->Clone()
                                              : ReadSecureDns());
  if (const base::ListValue* domains = config.FindList(kExcludedDomains)) {
    new_state.Set(kExcluded, domains->Clone());
  }
  LocalState().SetDict(kFirefoxDohState, std::move(new_state));
  WriteSecureDns(written);
}

// Firefox's words for a value of the wrong type.
std::string WrongType(std::string_view expected, const base::Value& value) {
  return base::StrCat({"Expected ", expected, " instead of ",
                       base::WriteJson(value).value_or("")});
}

// Firefox's error for a value that isn't a DoHConfig of its schema.
std::optional<std::string> SchemaError(const base::Value& value) {
  if (!value.is_dict()) {
    return WrongType("object", value);
  }
  const base::DictValue& config = value.GetDict();
  const auto error = [](std::string_view path, std::string text) {
    return base::StrCat({"Error processing ", path, ": ", text});
  };
  for (const char* name : {kMode, kUrl, kBootstrapAddress}) {
    const base::Value* property = config.Find(name);
    if (property && !property->is_none() && !property->is_string()) {
      return error(name, WrongType("string", *property));
    }
    if (name == kMode && property && property->is_string() &&
        !std::ranges::contains(std::to_array<std::string_view>(
                                   {kDefault, kOff, kDohFirst, kDohOnly}),
                               property->GetString())) {
      return error(name, base::StrCat({"Invalid enumeration value ",
                                       base::WriteJson(*property).value()}));
    }
  }
  if (const base::Value* domains = config.Find(kExcludedDomains);
      domains && !domains->is_none()) {
    if (!domains->is_list()) {
      return error(kExcludedDomains, WrongType("array", *domains));
    }
    for (size_t i = 0; i < domains->GetList().size(); ++i) {
      const base::Value& domain = domains->GetList()[i];
      if (!domain.is_string()) {
        return error(
            base::StrCat({kExcludedDomains, ".", base::NumberToString(i)}),
            WrongType("string", domain));
      }
    }
  }
  std::vector<std::string_view> unexpected;
  for (const auto [name, property] : config) {
    if (!std::ranges::contains(kProperties, name)) {
      unexpected.push_back(name);
    }
  }
  if (unexpected.size() == 1) {
    return base::StrCat({"Unexpected property \"", unexpected.front(), "\""});
  }
  if (!unexpected.empty()) {
    return base::StrCat(
        {"Unexpected properties: ", base::JoinString(unexpected, ", ")});
  }
  return std::nullopt;
}

// Firefox's error for a url; none for one that is right.
std::optional<std::string> UrlError(const std::string& url) {
  const std::string invalid = base::StrCat({url, " is not a valid url."});
  const GURL parsed(url);
  // Local State separates servers by white space.
  if (!parsed.is_valid() || !parsed.has_host() ||
      std::ranges::any_of(url, base::IsAsciiWhitespace<char>)) {
    return invalid;
  }
  if (!parsed.SchemeIs(url::kHttpsScheme)) {
    return "dns.dohSettings url must use https.";
  }
  if (!net::DnsOverHttpsServerConfig::FromString(url)) {
    return invalid;
  }
  return std::nullopt;
}

// An address as Firefox takes it: AssignFromIPLiteral() also reads
// "127.0.0.1." and "0x7f.0.0.1".
bool IsAddress(const std::string& text) {
  net::IPAddress address;
  return address.AssignFromIPLiteral(text) &&
         (address.IsIPv6() || address.ToString() == text);
}

}  // namespace

FirefoxDohSettings::FirefoxDohSettings(Profile& profile) {
  registrar_.Init(profile.GetPrefs());
  registrar_.Add(kFirefoxDohSettings,
                 base::BindRepeating(&Update, std::ref(profile),
                                     /*is_set=*/false));
  // An add-on may have gone, or come, while the profile was closed.
  Update(profile, /*is_set=*/false);
}

FirefoxDohSettings::~FirefoxDohSettings() = default;

base::expected<base::DictValue, std::string> FirefoxDohConfig(
    Profile& profile,
    const ExtensionId& extension_id,
    const base::Value& value) {
  if (!util::IsIncognitoEnabled(extension_id, &profile)) {
    return base::unexpected(
        "dns.dohSettings requires private browsing permission.");
  }
  if (IsManaged()) {
    return base::unexpected(
        "DNS over HTTPS settings are being managed by the Policies manager.");
  }
  if (std::optional<std::string> error = SchemaError(value)) {
    return base::unexpected(
        base::StrCat({"Invalid dns.dohSettings value: ", *error}));
  }

  // Without the properties that say nothing.
  base::DictValue config;
  for (const auto [name, property] : value.GetDict()) {
    if (!property.is_none() &&
        (!property.is_string() || !property.GetString().empty())) {
      config.Set(name, property.Clone());
    }
  }
  const std::string* url = config.FindString(kUrl);
  if (url) {
    if (std::optional<std::string> error = UrlError(*url)) {
      return base::unexpected(std::move(*error));
    }
  }
  const std::string* address = config.FindString(kBootstrapAddress);
  if (address && !IsAddress(*address)) {
    return base::unexpected(base::StrCat(
        {*address, " is not a valid IP address for bootstrapAddress."}));
  }
  if (base::ListValue* domains = config.FindList(kExcludedDomains)) {
    for (base::Value& domain : *domains) {
      const std::string& name = domain.GetString();
      if (name.empty() || std::ranges::any_of(name, [](char c) {
            return c == ',' || base::IsAsciiWhitespace(c);
          })) {
        return base::unexpected(base::StrCat(
            {"\"", name, "\" is not a valid domain for excludedDomains."}));
      }
      domain = base::Value(base::ToLowerASCII(name));
    }
  }
  const std::string* mode = config.FindString(kMode);
  if (!mode || (*mode != kDohFirst && *mode != kDohOnly)) {
    for (const char* name : {kUrl, kBootstrapAddress}) {
      if (config.contains(name)) {
        return base::unexpected(
            base::StrCat({"dns.dohSettings ", name,
                          " requires the doh-first or doh-only mode."}));
      }
    }
  }
  return config;
}

void ApplyFirefoxDohSettings(Profile& profile) {
  Update(profile, /*is_set=*/true);
}

base::DictValue CurrentFirefoxDohSettings(Profile& profile) {
  auto value = base::DictValue()
                   .Set(kMode, kDefault)
                   .Set(kUrl, "")
                   .Set(kBootstrapAddress, "")
                   .Set(kExcludedDomains, base::ListValue());
  if (HasSecureDns(profile) && IsAsWritten() && !IsManaged()) {
    value.Merge(profile.GetPrefs()->GetDict(kFirefoxDohSettings).Clone());
    return value;
  }

  if (!LocalState()
           .FindPreference(prefs::kDnsOverHttpsMode)
           ->IsDefaultValue()) {
    const std::string& mode = LocalState().GetString(prefs::kDnsOverHttpsMode);
    value.Set(kMode, mode == SecureDnsConfig::kModeSecure      ? kDohOnly
                     : mode == SecureDnsConfig::kModeAutomatic ? kDohFirst
                                                               : kOff);
  }
  const net::DnsOverHttpsConfig servers =
      net::DnsOverHttpsConfig::FromStringLax(
          LocalState().GetString(prefs::kDnsOverHttpsTemplates));
  if (!servers.servers().empty()) {
    const net::DnsOverHttpsServerConfig& server = servers.servers().front();
    value.Set(kUrl, server.server_template());
    if (!server.endpoints().empty() && !server.endpoints().front().empty()) {
      value.Set(kBootstrapAddress,
                server.endpoints().front().front().ToString());
    }
  }
  return value;
}

std::string FirefoxDohLevelOfControl(Profile& profile, std::string level) {
  if (IsManaged()) {
    return "not_controllable";
  }
  if (level == "controlled_by_this_extension" &&
      AnotherProfileHasSecureDns(profile)) {
    return "controlled_by_other_extensions";
  }
  return level;
}

std::vector<std::string> FirefoxDohExcludedDomains() {
  std::vector<std::string> domains;
  const base::ListValue* excluded =
      LocalState().GetDict(kFirefoxDohState).FindList(kExcluded);
  if (excluded && IsAsWritten() && !IsManaged()) {
    for (const base::Value& domain : *excluded) {
      if (domain.is_string()) {
        domains.push_back(domain.GetString());
      }
    }
  }
  return domains;
}

}  // namespace extensions
