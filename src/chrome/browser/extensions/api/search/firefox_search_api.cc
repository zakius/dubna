// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#include "chrome/browser/extensions/api/search/firefox_search_api.h"

#include <optional>
#include <string>
#include <utility>

#include "base/base64.h"
#include "base/functional/bind.h"
#include "base/memory/ref_counted_memory.h"
#include "base/strings/strcat.h"
#include "base/strings/utf_string_conversions.h"
#include "chrome/browser/favicon/favicon_service_factory.h"
#include "chrome/browser/profiles/profile.h"
#include "chrome/browser/search_engines/template_url_service_factory.h"
#include "components/favicon/core/favicon_service.h"
#include "components/keyed_service/core/service_access_type.h"
#include "components/search_engines/firefox_add_on_engine.h"
#include "components/search_engines/template_url.h"
#include "components/search_engines/template_url_service.h"
#include "url/gurl.h"

namespace extensions {

namespace {

constexpr int kIconSize = 32;

// The engines the user can pick: those that the settings offer as the default,
// and the others that search from the address bar. Not the browser's own
// shortcuts, such as @history, nor an extension's omnibox keyword. An add-on's
// engine is there also when it doesn't take the search's words, as in Firefox.
std::vector<const TemplateURL*> Engines(TemplateURLService& service) {
  std::vector<const TemplateURL*> engines;
  for (const TemplateURL* engine : service.GetTemplateURLs()) {
    if (engine->type() != TemplateURL::OMNIBOX_API_EXTENSION &&
        engine->starter_pack_id() ==
            template_url_starter_pack_data::StarterPackId::kNone &&
        (engine->SupportsReplacement(service.search_terms_data()) ||
         !AddOnOfFirefoxEngine(engine->sync_guid()).empty()) &&
        (service.ShowInDefaultList(engine) ||
         engine->type() == TemplateURL::NORMAL_CONTROLLED_BY_EXTENSION ||
         engine->is_active() == TemplateURLData::ActiveStatus::kTrue)) {
      engines.push_back(engine);
    }
  }
  return engines;
}

}  // namespace

SearchQueryFunction::SearchQueryFunction() = default;

SearchQueryFunction::~SearchQueryFunction() = default;

SearchGetFunction::SearchGetFunction() = default;

SearchGetFunction::~SearchGetFunction() = default;

SearchSearchFunction::SearchSearchFunction() = default;

SearchSearchFunction::~SearchSearchFunction() = default;

ExtensionFunction::ResponseAction SearchGetFunction::Run() {
  Profile* profile = Profile::FromBrowserContext(browser_context());
  TemplateURLService& service =
      *TemplateURLServiceFactory::GetForProfile(profile);
  // The engines load when something first needs them, after the start.
  if (!service.loaded()) {
    engines_loaded_ = service.RegisterOnLoadedCallback(
        base::BindOnce(&SearchGetFunction::OnEnginesLoaded, this));
    service.Load();
    return RespondLater();
  }
  favicon::FaviconService* favicons = FaviconServiceFactory::GetForProfile(
      profile, ServiceAccessType::EXPLICIT_ACCESS);
  std::vector<GURL> icons;
  for (const TemplateURL* engine : Engines(service)) {
    api::search::SearchEngine result;
    result.name = base::UTF16ToUTF8(engine->short_name());
    result.is_default = engine == service.GetDefaultSearchProvider();
    if (!engine->keyword().empty()) {
      result.alias = base::UTF16ToUTF8(engine->keyword());
    }
    if (engine->favicon_url().SchemeIsHTTPOrHTTPS() ||
        (engine->favicon_url().is_valid() &&
         AddOnOfFirefoxEngine(engine->sync_guid()) == extension_id())) {
      result.fav_icon_url = engine->favicon_url().spec();
    }
    icons.push_back(engine->favicon_url());
    engines_.push_back(std::move(result));
  }
  if (!favicons || engines_.empty()) {
    return RespondNow(
        ArgumentList(api::search::Get::Results::Create(engines_)));
  }
  left_ = icons.size();
  for (size_t i = 0; i < icons.size(); ++i) {
    favicons->GetRawFavicon(
        icons[i], favicon_base::IconType::kFavicon, kIconSize,
        base::BindOnce(&SearchGetFunction::OnIcon, this, i), &tracker_);
  }
  return RespondLater();
}

void SearchGetFunction::OnEnginesLoaded() {
  Run().Execute();
}

void SearchGetFunction::OnIcon(
    size_t index,
    const favicon_base::FaviconRawBitmapResult& icon) {
  const std::string address = engines_[index].fav_icon_url.value_or("");
  if (icon.is_valid() && !address.starts_with(extension()->url().spec())) {
    engines_[index].fav_icon_url = base::StrCat(
        {"data:image/png;base64,", base::Base64Encode(*icon.bitmap_data)});
  }
  if (--left_ == 0) {
    Respond(ArgumentList(api::search::Get::Results::Create(engines_)));
  }
}

ExtensionFunction::ResponseAction SearchSearchFunction::Run() {
  std::optional<api::search::Search::Params> params =
      api::search::Search::Params::Create(args());
  EXTENSION_FUNCTION_VALIDATE(params);
  const api::search::SearchProperties& properties = params->search_properties;

  if (properties.engine) {
    TemplateURLService& service = *TemplateURLServiceFactory::GetForProfile(
        Profile::FromBrowserContext(browser_context()));
    if (!service.loaded()) {
      engines_loaded_ = service.RegisterOnLoadedCallback(
          base::BindOnce(&SearchSearchFunction::OnEnginesLoaded, this));
      service.Load();
      return RespondLater();
    }
    const std::u16string name = base::UTF8ToUTF16(*properties.engine);
    for (const TemplateURL* engine : Engines(service)) {
      if (engine->short_name() == name) {
        firefox_search_url_ = GURL(engine->url_ref().ReplaceSearchTerms(
            TemplateURLRef::SearchTermsArgs(
                base::UTF8ToUTF16(properties.query)),
            service.search_terms_data()));
        break;
      }
    }
    if (!firefox_search_url_.is_valid()) {
      return RespondNow(
          Error(base::StrCat({*properties.engine, " was not found"})));
    }
  }

  api::search::QueryInfo query;
  query.text = properties.query;
  query.tab_id = properties.tab_id;
  query.disposition = properties.disposition;
  if (!query.tab_id && query.disposition == api::search::Disposition::kNone) {
    query.disposition = api::search::Disposition::kNewTab;
  }
  firefox_args_ = base::ListValue().Append(query.ToValue());
  return SearchQueryFunction::Run();
}

void SearchSearchFunction::OnEnginesLoaded() {
  Run().Execute();
}

}  // namespace extensions
