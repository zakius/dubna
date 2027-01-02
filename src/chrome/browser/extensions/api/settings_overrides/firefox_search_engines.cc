// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#include "chrome/browser/extensions/api/settings_overrides/firefox_search_engines.h"

#include <algorithm>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "base/base64.h"
#include "base/files/file_path.h"
#include "base/files/file_util.h"
#include "base/functional/bind.h"
#include "base/location.h"
#include "base/one_shot_event.h"
#include "base/strings/strcat.h"
#include "base/strings/string_number_conversions.h"
#include "base/strings/string_split.h"
#include "base/strings/string_util.h"
#include "base/strings/utf_string_conversions.h"
#include "base/task/thread_pool.h"
#include "base/time/time.h"
#include "base/values.h"
#include "chrome/browser/favicon/favicon_service_factory.h"
#include "chrome/browser/profiles/profile.h"
#include "chrome/browser/search_engines/template_url_prepopulate_data_resolver_factory.h"
#include "components/favicon/core/favicon_service.h"
#include "components/favicon_base/favicon_types.h"
#include "components/keyed_service/core/service_access_type.h"
#include "components/search_engines/firefox_add_on_engine.h"
#include "components/search_engines/template_url.h"
#include "components/search_engines/template_url_data.h"
#include "components/search_engines/template_url_prepopulate_data_resolver.h"
#include "components/search_engines/template_url_service.h"
#include "content/public/browser/storage_partition.h"
#include "extensions/browser/disable_reason.h"
#include "extensions/browser/extension_prefs.h"
#include "extensions/browser/extension_system.h"
#include "extensions/browser/firefox_svg_images.h"
#include "extensions/browser/image_loader.h"
#include "extensions/browser/unloaded_extension_reason.h"
#include "extensions/common/constants.h"
#include "extensions/common/extension.h"
#include "extensions/common/extension_resource.h"
#include "extensions/common/extension_set.h"
#include "extensions/common/file_util.h"
#include "extensions/common/firefox_add_on.h"
#include "extensions/common/icons/extension_icon_set.h"
#include "extensions/common/manifest.h"
#include "extensions/common/manifest_handlers/icons_handler.h"
#include "net/traffic_annotation/network_traffic_annotation.h"
#include "services/network/public/cpp/resource_request.h"
#include "services/network/public/cpp/shared_url_loader_factory.h"
#include "services/network/public/cpp/simple_url_loader.h"
#include "services/network/public/mojom/fetch_api.mojom-shared.h"
#include "third_party/skia/include/core/SkBitmap.h"
#include "ui/gfx/geometry/size.h"
#include "ui/gfx/image/image.h"
#include "url/url_constants.h"

namespace extensions {

namespace {

// In the extension prefs of an add-on that the user turned off.
constexpr char kTurnedOffPref[] = "firefox_search_turned_off";

constexpr int kIconSize = 32;
constexpr size_t kMaxIconFileSize = 1024 * 1024;
constexpr base::TimeDelta kIconTimeout = base::Seconds(30);

constexpr net::NetworkTrafficAnnotationTag kIconTrafficAnnotation =
    net::DefineNetworkTrafficAnnotation("firefox_add_on_search_icon", R"(
        semantics {
          sender: "Search engine of a Firefox add-on"
          description:
            "Downloads the icon of the search engine that a Firefox add-on "
            "brings, from the address in the add-on's manifest."
          trigger: "The add-on starts and the browser has no such icon yet."
          data: "None."
          destination: WEBSITE
        }
        policy {
          cookies_allowed: NO
          setting: "Remove the add-on, or turn it off."
          policy_exception_justification: "Not implemented."
        })");

// The key as the add-on wrote it, with its messages filled in. The parsed one
// (settings_overrides_handler.h) is Chromium's, stricter than Firefox's, and
// Chromium has none on Linux.
const base::DictValue* SearchProvider(const Extension& extension) {
  return extension.manifest()->value()->FindDictByDottedPath(
      "chrome_settings_overrides.search_provider");
}

std::string_view StringOf(const base::DictValue& dict, std::string_view key) {
  const std::string* value = dict.FindString(key);
  return value ? base::TrimWhitespaceASCII(*value, base::TRIM_ALL)
               : std::string_view();
}

// `keyword` is a string or a list, whose first one Firefox shows and Chromium's
// engines have room for.
std::string_view KeywordOf(const base::DictValue& provider) {
  const base::ListValue* list = provider.FindList("keyword");
  if (!list) {
    return StringOf(provider, "keyword");
  }
  for (const base::Value& item : *list) {
    if (!item.is_string()) {
      continue;
    }
    std::string_view keyword =
        base::TrimWhitespaceASCII(item.GetString(), base::TRIM_ALL);
    if (!keyword.empty()) {
      return keyword;
    }
  }
  return std::string_view();
}

// The addresses that Firefox's schema takes: https, or http on this computer.
bool IsAllowed(const GURL& url) {
  return url.SchemeIs(url::kHttpsScheme) ||
         (url.SchemeIs(url::kHttpScheme) &&
          (url.host() == "localhost" || url.host() == "127.0.0.1" ||
           url.host() == "[::1]"));
}

// `url` with the parameters `params` ("a=b&c=d") after its own.
std::string WithParams(std::string_view url, std::string_view params) {
  if (params.empty()) {
    return std::string(url);
  }
  size_t end = std::min(url.find('#'), url.size());
  std::string_view separator = url.substr(0, end).contains('?') ? "&" : "?";
  return base::StrCat({url.substr(0, end), separator, params, url.substr(end)});
}

// Chromium separates POST parameters with commas, and takes none without one
// "=", so those in a value are encoded.
std::string PostParams(std::string_view params) {
  std::vector<std::string> pairs;
  for (std::string_view pair : base::SplitStringPiece(
           params, "&", base::TRIM_WHITESPACE, base::SPLIT_WANT_NONEMPTY)) {
    const auto [name, text] = base::SplitStringOnce(pair, '=').value_or(
        std::make_pair(pair, std::string_view()));
    if (name.empty()) {
      continue;
    }
    std::string value(text);
    base::ReplaceSubstringsAfterOffset(&value, 0, "=", "%3D");
    pairs.push_back(base::StrCat({name, "=", value}));
    base::ReplaceSubstringsAfterOffset(&pairs.back(), 0, ",", "%2C");
  }
  return base::JoinString(pairs, ",");
}

// The engine's icon, else the add-on's own, as in Firefox. Only Manifest V2
// has one on the web.
GURL IconOf(const Extension& extension, const base::DictValue& provider) {
  std::string_view icon = StringOf(provider, "favicon_url");
  const GURL web_address(icon);
  if (!icon.empty() && !web_address.SchemeIsHTTPOrHTTPS()) {
    return extension.ResolveExtensionURL(icon);
  }
  if (web_address.is_valid() && extension.manifest_version() < 3) {
    return web_address;
  }
  const ExtensionIconSet& icons = IconsInfo::GetIcons(&extension);
  std::string path = icons.Get(kIconSize, ExtensionIconSet::Match::kBigger);
  if (path.empty()) {
    path = icons.Get(kIconSize, ExtensionIconSet::Match::kSmaller);
  }
  return path.empty() ? GURL() : extension.ResolveExtensionURL(path);
}

// The add-on's engine, or nothing if it has none that Firefox would take.
std::optional<TemplateURLData> EngineOf(const Extension& extension) {
  const base::DictValue* provider = SearchProvider(extension);
  if (!provider) {
    return std::nullopt;
  }
  std::string_view name = StringOf(*provider, "name");
  std::string_view search_url = StringOf(*provider, "search_url");
  if (name.empty() || !IsAllowed(GURL(search_url))) {
    return std::nullopt;
  }

  TemplateURLData data;
  data.sync_guid = FirefoxAddOnEngineGuid(extension.id());
  data.SetShortName(base::UTF8ToUTF16(name));
  data.SetURL(
      WithParams(search_url, StringOf(*provider, "search_url_get_params")));
  data.search_url_post_params =
      PostParams(StringOf(*provider, "search_url_post_params"));

  std::string_view suggest_url = StringOf(*provider, "suggest_url");
  if (IsAllowed(GURL(suggest_url))) {
    data.suggestions_url =
        WithParams(suggest_url, StringOf(*provider, "suggest_url_get_params"));
    data.suggestions_url_post_params =
        PostParams(StringOf(*provider, "suggest_url_post_params"));
  }

  std::string_view keyword = KeywordOf(*provider);
  // Chromium's engines always have a keyword: here the site's name, as for the
  // engines of visited sites.
  data.SetKeyword(keyword.empty()
                      ? TemplateURL::GenerateKeyword(GURL(search_url))
                      : base::UTF8ToUTF16(keyword));

  std::string_view encoding = StringOf(*provider, "encoding");
  if (!encoding.empty()) {
    data.input_encodings.emplace_back(encoding);
  }
  data.favicon_url = IconOf(extension, *provider);
  // Settings shows engines that are active.
  data.is_active = TemplateURLData::ActiveStatus::kTrue;
  // Tells whether the user has edited the engine.
  data.last_modified = base::Time();
  data.date_created = base::Time();
  return data;
}

// `keyword`, with a number after it when another engine has it: only one of the
// two would be in Settings. An engine that Chromium made for a visited site
// gives way instead.
std::u16string FreeKeyword(TemplateURLService& service,
                           const std::u16string& keyword,
                           const TemplateURL* own) {
  std::u16string free = keyword;
  for (int number = 2;; ++number) {
    const TemplateURL* other = service.GetTemplateURLForKeyword(free);
    if (!other || other == own ||
        (other->safe_for_autoreplace() && other->prepopulate_id() == 0 &&
         other->starter_pack_id() ==
             template_url_starter_pack_data::StarterPackId::kNone)) {
      return free;
    }
    free = base::StrCat({keyword, base::NumberToString16(number)});
  }
}

// The browser's own engine of that name in the user's list, null if none.
TemplateURL* BrowsersOwnEngine(TemplateURLService& service,
                               const std::u16string& name) {
  for (TemplateURL* engine : service.GetTemplateURLs()) {
    if (engine->prepopulate_id() != 0 && engine->short_name() == name) {
      return engine;
    }
  }
  return nullptr;
}

// Whether `name`, which isn't in the user's list, is one of the browser's own.
bool WasRemovedByUser(Profile& profile, const std::u16string& name) {
  const TemplateURLPrepopulateData::Resolver& resolver =
      *TemplateURLPrepopulateData::ResolverFactory::GetForProfile(&profile);
  return std::ranges::any_of(
      resolver.GetPrepopulatedEngines(),
      [&](const auto& engine) { return engine->short_name() == name; });
}

std::string ReadIconFile(const ExtensionResource& file) {
  std::string bytes;
  if (!base::ReadFileToStringWithMaxSize(file.GetFilePath(), &bytes,
                                         kMaxIconFileSize)) {
    return std::string();
  }
  return bytes;
}

}  // namespace

FirefoxSearchEngines::FirefoxSearchEngines(Profile* profile,
                                           TemplateURLService* service)
    : profile_(profile), service_(service), default_search_(profile, service) {
  if (!service_) {
    return;
  }
  registry_observation_.Observe(ExtensionRegistry::Get(profile_));
  if (service_->loaded()) {
    OnServiceLoaded();
  } else {
    service_loaded_ = service_->RegisterOnLoadedCallback(base::BindOnce(
        &FirefoxSearchEngines::OnServiceLoaded, base::Unretained(this)));
  }
}

FirefoxSearchEngines::~FirefoxSearchEngines() = default;

void FirefoxSearchEngines::OnExtensionWillBeInstalled(
    content::BrowserContext* browser_context,
    const Extension* extension,
    bool is_update,
    const std::string& old_name) {
  if (!is_update && IsFirefoxAddOn(*extension) && SearchProvider(*extension)) {
    just_installed_.insert(extension->id());
  }
}

void FirefoxSearchEngines::OnExtensionLoaded(
    content::BrowserContext* browser_context,
    const Extension* extension) {
  if (!IsFirefoxAddOn(*extension)) {
    return;
  }
  if (service_->loaded()) {
    Register(*extension);
  } else if (SearchProvider(*extension)) {
    // RegisterAll() registers it.
    service_->Load();
  }
}

void FirefoxSearchEngines::OnExtensionUnloaded(
    content::BrowserContext* browser_context,
    const Extension* extension,
    UnloadedExtensionReason reason) {
  if (!IsFirefoxAddOn(*extension) || !SearchProvider(*extension) ||
      reason == UnloadedExtensionReason::PROFILE_SHUTDOWN) {
    return;
  }
  // The icon goes too: an update may have another one in the same file.
  if (favicon::FaviconService* favicons = FaviconServiceFactory::GetForProfile(
          profile_, ServiceAccessType::EXPLICIT_ACCESS)) {
    favicons->DeleteFaviconMappings({extension->url()},
                                    favicon_base::IconType::kFavicon);
  }
  // An update or a reload brings the add-on back at once, and its engine may be
  // the user's default. An update that needs the user's consent disables it.
  ExtensionPrefs& prefs = *ExtensionPrefs::Get(profile_);
  DisableReasonSet disabled = prefs.GetDisableReasons(extension->id());
  disabled.erase(disable_reason::DISABLE_RELOAD);
  if (disabled.empty() && reason != UnloadedExtensionReason::UNINSTALL &&
      reason != UnloadedExtensionReason::BLOCKLIST) {
    return;
  }
  if (reason != UnloadedExtensionReason::UNINSTALL) {
    prefs.UpdateExtensionPref(extension->id(), kTurnedOffPref,
                              base::Value(true));
  }
  if (!service_->loaded()) {
    return;
  }
  default_search_.OnStopped(extension->id());
  TemplateURL* engine =
      service_->GetTemplateURLForGUID(FirefoxAddOnEngineGuid(extension->id()));
  if (engine) {
    Remove(engine);
  }
}

void FirefoxSearchEngines::OnServiceLoaded() {
  ExtensionSystem& system = *ExtensionSystem::Get(profile_);
  if (system.is_ready()) {
    // At once: a search.get() may wait for the list, too.
    RegisterAll();
  } else {
    system.ready().Post(FROM_HERE,
                        base::BindOnce(&FirefoxSearchEngines::RegisterAll,
                                       weak_factory_.GetWeakPtr()));
  }
}

void FirefoxSearchEngines::RegisterAll() {
  const ExtensionRegistry& registry = *ExtensionRegistry::Get(profile_);
  const ExtensionSet& enabled = registry.enabled_extensions();
  for (const auto& extension : registry.GenerateInstalledExtensionsSet()) {
    if (IsFirefoxAddOn(*extension) && !enabled.Contains(extension->id())) {
      default_search_.OnStopped(extension->id());
    }
  }
  // A copy: Remove() changes the service's list.
  for (TemplateURL* engine : service_->GetTemplateURLs()) {
    std::string_view add_on = AddOnOfFirefoxEngine(engine->sync_guid());
    if (!add_on.empty() && !enabled.Contains(ExtensionId(add_on))) {
      Remove(engine);
    }
  }
  for (const auto& extension : enabled) {
    if (IsFirefoxAddOn(*extension)) {
      Register(*extension);
    }
  }
}

void FirefoxSearchEngines::Register(const Extension& extension) {
  const FirefoxDefaultSearch::Start start = TakeStart(extension.id());
  std::optional<TemplateURLData> data = EngineOf(extension);
  TemplateURL* engine = nullptr;
  bool is_own = false;
  if (data) {
    engine = BrowsersOwnEngine(*service_, data->short_name());
    is_own = !engine && !WasRemovedByUser(*profile_, data->short_name());
    if (is_own) {
      engine = AddOrUpdate(extension, *std::move(data));
    }
  }

  const bool asks_for_default =
      engine &&
      SearchProvider(extension)->FindBool("is_default").value_or(false);
  default_search_.OnStarted(extension, asks_for_default ? engine : nullptr,
                            start);
  if (is_own) {
    return;
  }
  // An update can take the engine away.
  if (TemplateURL* old = service_->GetTemplateURLForGUID(
          FirefoxAddOnEngineGuid(extension.id()))) {
    Remove(old);
  }
}

FirefoxDefaultSearch::Start FirefoxSearchEngines::TakeStart(
    const ExtensionId& extension_id) {
  ExtensionPrefs& prefs = *ExtensionPrefs::Get(profile_);
  bool turned_off = false;
  prefs.ReadPrefAsBoolean(extension_id, kTurnedOffPref, &turned_off);
  if (turned_off) {
    prefs.UpdateExtensionPref(extension_id, kTurnedOffPref, std::nullopt);
  }
  if (just_installed_.erase(extension_id)) {
    return FirefoxDefaultSearch::Start::kInstall;
  }
  return turned_off ? FirefoxDefaultSearch::Start::kEnable
                    : FirefoxDefaultSearch::Start::kOther;
}

TemplateURL* FirefoxSearchEngines::AddOrUpdate(const Extension& extension,
                                               TemplateURLData data) {
  TemplateURL* engine = service_->GetTemplateURLForGUID(data.sync_guid);
  if (engine && !engine->last_modified().is_null()) {
    // The user has given it another shortcut in Settings.
    data.SetKeyword(engine->keyword());
    data.last_modified = engine->last_modified();
  } else {
    data.SetKeyword(FreeKeyword(*service_, data.keyword(), engine));
  }

  if (!engine ||
      !TemplateURL::MatchesData(engine, &data, service_->search_terms_data()) ||
      // One without an icon gets its site's once the user has searched.
      (data.favicon_url.is_valid() &&
       engine->favicon_url() != data.favicon_url)) {
    bool was_picked = false;
    if (engine) {
      data.is_active = engine->is_active();
      was_picked = default_search_.IsPicked(*engine);
      Remove(engine);
    }
    engine = service_->Add(std::make_unique<TemplateURL>(data));
    // Not CanMakeDefault(): while a policy or an extension sets the default,
    // the pick waits behind it.
    if (was_picked &&
        engine->SupportsReplacement(service_->search_terms_data())) {
      default_search_.Pick(engine);
    }
  }

  if (data.favicon_url.is_valid()) {
    LoadIcon(extension.id(), data.favicon_url);
  }
  return engine;
}

void FirefoxSearchEngines::Remove(TemplateURL* engine) {
  // A pick left behind would bring the engine back.
  if (default_search_.IsPicked(*engine)) {
    default_search_.Pick(nullptr);
  }
  service_->Remove(engine);
}

void FirefoxSearchEngines::LoadIcon(const ExtensionId& extension_id,
                                    const GURL& icon_url) {
  favicon::FaviconService* favicons = FaviconServiceFactory::GetForProfile(
      profile_, ServiceAccessType::EXPLICIT_ACCESS);
  if (favicons) {
    favicons->GetRawFavicon(
        icon_url, favicon_base::IconType::kFavicon, kIconSize,
        base::BindOnce(&FirefoxSearchEngines::OnStoredIcon,
                       base::Unretained(this), extension_id, icon_url),
        &icon_tracker_);
  }
}

void FirefoxSearchEngines::OnStoredIcon(
    const ExtensionId& extension_id,
    const GURL& icon_url,
    const favicon_base::FaviconRawBitmapResult& stored) {
  const Extension* extension =
      ExtensionRegistry::Get(profile_)->enabled_extensions().GetByID(
          extension_id);
  if (stored.is_valid() || !extension) {
    return;
  }
  if (icon_url.SchemeIsHTTPOrHTTPS()) {
    auto request = std::make_unique<network::ResourceRequest>();
    request->url = icon_url;
    request->credentials_mode = network::mojom::CredentialsMode::kOmit;
    std::unique_ptr<network::SimpleURLLoader>& loader =
        icon_loaders_[extension_id];
    loader = network::SimpleURLLoader::Create(std::move(request),
                                              kIconTrafficAnnotation);
    loader->SetTimeoutDuration(kIconTimeout);
    // `loader` is this object's, and drops the callback as it goes.
    loader->DownloadToString(
        profile_->GetDefaultStoragePartition()
            ->GetURLLoaderFactoryForBrowserProcess()
            .get(),
        base::BindOnce(&FirefoxSearchEngines::OnIconDownloaded,
                       base::Unretained(this), extension_id, icon_url),
        kMaxIconFileSize);
    return;
  }
  // A renderer decodes the icon, which comes from the add-on.
  ExtensionResource file = extension->GetResource(
      file_util::ExtensionURLToRelativeFilePath(icon_url));
  if (file.relative_path().MatchesExtension(FILE_PATH_LITERAL(".svg"))) {
    ImageLoader::Get(profile_)->firefox_svg_images()->LoadFile(
        file, gfx::Size(kIconSize, kIconSize),
        base::BindOnce(&FirefoxSearchEngines::OnIcon,
                       weak_factory_.GetWeakPtr(), extension_id, icon_url));
    return;
  }
  base::ThreadPool::PostTaskAndReplyWithResult(
      FROM_HERE, {base::MayBlock()}, base::BindOnce(&ReadIconFile, file),
      base::BindOnce(&FirefoxSearchEngines::DecodeIcon,
                     weak_factory_.GetWeakPtr(), extension_id, icon_url));
}

void FirefoxSearchEngines::DecodeIcon(const ExtensionId& extension_id,
                                      const GURL& icon_url,
                                      std::string bytes) {
  // The renderer looks at the bytes for the kind of image, not at this type.
  ImageLoader::Get(profile_)->firefox_svg_images()->LoadDataUrl(
      extension_id,
      GURL(base::StrCat({"data:image/png;base64,", base::Base64Encode(bytes)})),
      gfx::Size(kIconSize, kIconSize),
      base::BindOnce(&FirefoxSearchEngines::OnIcon, weak_factory_.GetWeakPtr(),
                     extension_id, icon_url));
}

void FirefoxSearchEngines::OnIconDownloaded(const ExtensionId& extension_id,
                                            const GURL& icon_url,
                                            std::optional<std::string> bytes) {
  icon_loaders_.erase(extension_id);
  if (bytes) {
    DecodeIcon(extension_id, icon_url, *std::move(bytes));
  }
}

void FirefoxSearchEngines::OnIcon(const ExtensionId& extension_id,
                                  const GURL& icon_url,
                                  const SkBitmap& icon) {
  favicon::FaviconService* favicons = FaviconServiceFactory::GetForProfile(
      profile_, ServiceAccessType::EXPLICIT_ACCESS);
  if (icon.drawsNothing() || !favicons ||
      !ExtensionRegistry::Get(profile_)->enabled_extensions().Contains(
          extension_id)) {
    return;
  }
  // The database keeps an icon as long as a page has it: the add-on's own.
  favicons->SetFavicons({Extension::GetBaseURLFromExtensionId(extension_id)},
                        icon_url, favicon_base::IconType::kFavicon,
                        gfx::Image::CreateFrom1xBitmap(icon));
}

}  // namespace extensions
