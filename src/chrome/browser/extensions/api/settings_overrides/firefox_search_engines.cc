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
#include "components/favicon/core/favicon_service.h"
#include "components/favicon_base/favicon_types.h"
#include "components/keyed_service/core/service_access_type.h"
#include "components/prefs/pref_service.h"
#include "components/search_engines/default_search_manager.h"
#include "components/search_engines/firefox_add_on_engine.h"
#include "components/search_engines/template_url.h"
#include "components/search_engines/template_url_data.h"
#include "components/search_engines/template_url_data_util.h"
#include "components/search_engines/template_url_service.h"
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
#include "third_party/skia/include/core/SkBitmap.h"
#include "ui/gfx/geometry/size.h"
#include "ui/gfx/image/image.h"
#include "url/url_constants.h"

namespace extensions {

namespace {

constexpr int kIconSize = 32;
constexpr size_t kMaxIconFileSize = 1024 * 1024;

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

// Chromium separates POST parameters with commas, and takes none without "=".
std::string PostParams(std::string_view params) {
  std::vector<std::string_view> pairs = base::SplitStringPiece(
      params, "&", base::TRIM_WHITESPACE, base::SPLIT_WANT_NONEMPTY);
  std::erase_if(pairs,
                [](std::string_view pair) { return !pair.contains('='); });
  return base::JoinString(pairs, ",");
}

// The engine's icon, else the add-on's own, as in Firefox.
GURL IconOf(const Extension& extension, const base::DictValue& provider) {
  std::string_view icon = StringOf(provider, "favicon_url");
  if (!icon.empty()) {
    GURL web_address(icon);
    return web_address.SchemeIsHTTPOrHTTPS()
               ? web_address
               : extension.ResolveExtensionURL(icon);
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
    : profile_(profile), service_(service) {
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
  if (!service_->loaded()) {
    return;
  }
  // An update or a reload brings the add-on back at once, and its engine may be
  // the user's default. An update that needs the user's consent disables it.
  DisableReasonSet disabled =
      ExtensionPrefs::Get(profile_)->GetDisableReasons(extension->id());
  disabled.erase(disable_reason::DISABLE_RELOAD);
  if (disabled.empty() && reason != UnloadedExtensionReason::UNINSTALL &&
      reason != UnloadedExtensionReason::BLOCKLIST) {
    return;
  }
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
  const ExtensionSet& enabled =
      ExtensionRegistry::Get(profile_)->enabled_extensions();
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
  TemplateURL* engine =
      service_->GetTemplateURLForGUID(FirefoxAddOnEngineGuid(extension.id()));
  std::optional<TemplateURLData> data = EngineOf(extension);
  if (!data) {
    // An update can take the engine away.
    if (engine) {
      Remove(engine);
    }
    return;
  }

  if (engine && !engine->last_modified().is_null()) {
    // The user has given it another shortcut in Settings.
    data->SetKeyword(engine->keyword());
    data->last_modified = engine->last_modified();
  } else {
    data->SetKeyword(FreeKeyword(*service_, data->keyword(), engine));
  }

  if (!engine ||
      !TemplateURL::MatchesData(engine, &*data,
                                service_->search_terms_data()) ||
      // The browser gives an engine its site's icon once the user has searched.
      (engine->favicon_url().SchemeIs(kExtensionScheme) &&
       engine->favicon_url() != data->favicon_url)) {
    bool was_picked = false;
    if (engine) {
      data->is_active = engine->is_active();
      was_picked = IsPicked(*engine);
      Remove(engine);
    }
    engine = service_->Add(std::make_unique<TemplateURL>(*data));
    // Not CanMakeDefault(): while a policy or an extension sets the default,
    // the pick waits behind it.
    if (was_picked &&
        engine->SupportsReplacement(service_->search_terms_data())) {
      service_->SetUserSelectedDefaultSearchProvider(engine);
    }
  }

  if (data->favicon_url.SchemeIs(kExtensionScheme)) {
    LoadIcon(extension.id(), data->favicon_url);
  }
}

bool FirefoxSearchEngines::IsPicked(const TemplateURL& engine) const {
  if (&engine == service_->GetDefaultSearchProvider()) {
    return true;
  }
  const base::Value* picked = profile_->GetPrefs()->GetUserPrefValue(
      DefaultSearchManager::kDefaultSearchProviderDataPrefName);
  std::unique_ptr<TemplateURLData> data =
      picked ? TemplateURLDataFromDictionary(picked->GetDict()) : nullptr;
  return data && data->sync_guid == engine.sync_guid();
}

void FirefoxSearchEngines::Remove(TemplateURL* engine) {
  // A pick left behind would bring the engine back.
  if (IsPicked(*engine)) {
    DefaultSearchManager& manager = *service_->GetDefaultSearchManager();
    const bool dialog = manager.GetUnacknowledgedDefaultSearchEngineReset();
    service_->SetUserSelectedDefaultSearchProvider(nullptr);
    // Clearing the pick makes Chromium warn that something tampered with it.
    manager.SetUnacknowledgedDefaultSearchEngineReset(dialog);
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
      base::BindOnce(&FirefoxSearchEngines::OnIconFileRead,
                     weak_factory_.GetWeakPtr(), extension_id, icon_url));
}

void FirefoxSearchEngines::OnIconFileRead(const ExtensionId& extension_id,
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
