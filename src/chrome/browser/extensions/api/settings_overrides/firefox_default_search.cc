// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#include "chrome/browser/extensions/api/settings_overrides/firefox_default_search.h"

#include <memory>
#include <string_view>
#include <utility>

#include "base/functional/bind.h"
#include "base/location.h"
#include "base/task/single_thread_task_runner.h"
#include "base/time/time.h"
#include "base/values.h"
#include "build/build_config.h"
#include "chrome/browser/profiles/profile.h"
#include "components/prefs/pref_service.h"
#include "components/search_engines/default_search_manager.h"
#include "components/search_engines/firefox_add_on_engine.h"
#include "components/search_engines/template_url.h"
#include "components/search_engines/template_url_data.h"
#include "components/search_engines/template_url_data_util.h"
#include "components/search_engines/template_url_service.h"
#include "extensions/browser/extension_prefs.h"
#include "extensions/browser/extension_registry.h"
#include "extensions/browser/install_prefs_helper.h"
#include "extensions/common/extension.h"

#if !BUILDFLAG(IS_ANDROID)
#include "chrome/browser/ui/extensions/firefox_search_prompt.h"
#endif

namespace extensions {

namespace {

constexpr char kPref[] = "firefox_default_search";
// The GUID of the engine that the add-on made the default. Not there while the
// add-on is off or the user has refused.
constexpr char kEngine[] = "engine";
// The GUID of the user's pick before that, empty if there was none.
constexpr char kBefore[] = "before";
// The user has picked another engine since, which the add-on doesn't undo
// without a question.
constexpr char kOverruled[] = "overruled";

base::DictValue ReadRecord(const ExtensionPrefs& prefs,
                           const ExtensionId& extension_id) {
  const base::DictValue* record = prefs.ReadPrefAsDict(extension_id, kPref);
  return record ? record->Clone() : base::DictValue();
}

std::string StringOf(const base::DictValue& record, std::string_view key) {
  const std::string* value = record.FindString(key);
  return value ? *value : std::string();
}

void WriteRecord(ExtensionPrefs& prefs,
                 const ExtensionId& extension_id,
                 base::DictValue record) {
  prefs.UpdateExtensionPref(extension_id, kPref,
                            base::Value(std::move(record)));
}

}  // namespace

FirefoxDefaultSearch::FirefoxDefaultSearch(Profile* profile,
                                           TemplateURLService* service)
    : profile_(profile), service_(service) {}

FirefoxDefaultSearch::~FirefoxDefaultSearch() = default;

void FirefoxDefaultSearch::OnStarted(const Extension& extension,
                                     TemplateURL* engine,
                                     Start start) {
// Firefox for Android has no chrome_settings_overrides.
#if !BUILDFLAG(IS_ANDROID)
  ExtensionPrefs& prefs = *ExtensionPrefs::Get(profile_);
  const base::DictValue record = ReadRecord(prefs, extension.id());
  const std::string made_default = StringOf(record, kEngine);
  if (engine && engine->sync_guid() == made_default) {
    return;
  }
  if (!made_default.empty()) {
    // An update no longer asks for that engine.
    GiveBack(extension.id());
    return;
  }
  if (!engine || start == Start::kOther || !service_->CanMakeDefault(engine)) {
    return;
  }
  const Extension* last = LastInControl(extension.id());
  if (last && GetFirstInstallTime(&prefs, last->id()) >
                  GetFirstInstallTime(&prefs, extension.id())) {
    return;
  }
  if (AddOnOfFirefoxEngine(engine->sync_guid()).empty()) {
    if (!record.FindBool(kOverruled).value_or(false)) {
      MakeDefault(extension, engine);
    }
    return;
  }
  // Not in the middle of the add-on's start.
  base::SingleThreadTaskRunner::GetCurrentDefault()->PostTask(
      FROM_HERE,
      base::BindOnce(&FirefoxDefaultSearch::Ask, weak_factory_.GetWeakPtr(),
                     extension.id(), engine->sync_guid()));
#endif
}

void FirefoxDefaultSearch::OnStopped(const ExtensionId& extension_id) {
  GiveBack(extension_id);
}

bool FirefoxDefaultSearch::IsPicked(const TemplateURL& engine) const {
  return &engine == service_->GetDefaultSearchProvider() ||
         engine.sync_guid() == PickedGuid();
}

void FirefoxDefaultSearch::Pick(TemplateURL* engine) {
  if (engine) {
    service_->SetUserSelectedDefaultSearchProvider(engine);
    return;
  }
  DefaultSearchManager& manager = *service_->GetDefaultSearchManager();
  const bool dialog = manager.GetUnacknowledgedDefaultSearchEngineReset();
  service_->SetUserSelectedDefaultSearchProvider(nullptr);
  // Clearing the pick makes Chromium warn that something tampered with it.
  manager.SetUnacknowledgedDefaultSearchEngineReset(dialog);
}

std::string FirefoxDefaultSearch::PickedGuid() const {
  const base::Value* picked = profile_->GetPrefs()->GetUserPrefValue(
      DefaultSearchManager::kDefaultSearchProviderDataPrefName);
  std::unique_ptr<TemplateURLData> data =
      picked ? TemplateURLDataFromDictionary(picked->GetDict()) : nullptr;
  return data ? data->sync_guid : std::string();
}

const Extension* FirefoxDefaultSearch::LastInControl(
    const ExtensionId& except) const {
  const ExtensionPrefs& prefs = *ExtensionPrefs::Get(profile_);
  const Extension* last = nullptr;
  base::Time last_installed;
  for (const auto& extension :
       ExtensionRegistry::Get(profile_)->enabled_extensions()) {
    if (extension->id() == except ||
        StringOf(ReadRecord(prefs, extension->id()), kEngine).empty()) {
      continue;
    }
    const base::Time installed = GetFirstInstallTime(&prefs, extension->id());
    if (!last || installed > last_installed) {
      last = extension.get();
      last_installed = installed;
    }
  }
  return last;
}

void FirefoxDefaultSearch::GiveBack(const ExtensionId& extension_id) {
  ExtensionPrefs& prefs = *ExtensionPrefs::Get(profile_);
  const base::DictValue record = ReadRecord(prefs, extension_id);
  const std::string engine = StringOf(record, kEngine);
  if (engine.empty()) {
    return;
  }
  const Extension* last = LastInControl(extension_id);
  const std::string next =
      last ? StringOf(ReadRecord(prefs, last->id()), kEngine) : std::string();
  const std::string picked = PickedGuid();
  base::DictValue new_record;
  if (picked == engine) {
    Pick(service_->GetTemplateURLForGUID(last ? next
                                              : StringOf(record, kBefore)));
  } else if (picked != next) {
    new_record.Set(kOverruled, true);
  }
  WriteRecord(prefs, extension_id, std::move(new_record));
}

void FirefoxDefaultSearch::MakeDefault(const Extension& extension,
                                       TemplateURL* engine) {
  ExtensionPrefs& prefs = *ExtensionPrefs::Get(profile_);
  std::string before = PickedGuid();
  // Another add-on's pick isn't the user's.
  while (const Extension* last = LastInControl(extension.id())) {
    const base::DictValue record = ReadRecord(prefs, last->id());
    if (StringOf(record, kEngine) == before) {
      before = StringOf(record, kBefore);
      break;
    }
    // The user has picked another engine since that add-on's.
    base::DictValue overruled;
    overruled.Set(kOverruled, true);
    WriteRecord(prefs, last->id(), std::move(overruled));
  }
  base::DictValue record;
  record.Set(kEngine, engine->sync_guid());
  record.Set(kBefore, before);
  WriteRecord(prefs, extension.id(), std::move(record));
  Pick(engine);
}

void FirefoxDefaultSearch::Ask(const ExtensionId& extension_id,
                               const std::string& engine_guid) {
#if !BUILDFLAG(IS_ANDROID)
  const Extension* extension =
      ExtensionRegistry::Get(profile_)->enabled_extensions().GetByID(
          extension_id);
  const TemplateURL* engine = service_->GetTemplateURLForGUID(engine_guid);
  const TemplateURL* current = service_->GetDefaultSearchProvider();
  if (!extension || !engine || !current) {
    return;
  }
  ShowFirefoxSearchPrompt(
      *profile_, *extension, current->short_name(), engine->short_name(),
      base::BindOnce(&FirefoxDefaultSearch::OnAgreed,
                     weak_factory_.GetWeakPtr(), extension_id, engine_guid));
#endif
}

void FirefoxDefaultSearch::OnAgreed(const ExtensionId& extension_id,
                                    const std::string& engine_guid) {
  // The add-on may have gone since the question.
  const Extension* extension =
      ExtensionRegistry::Get(profile_)->enabled_extensions().GetByID(
          extension_id);
  TemplateURL* engine = service_->GetTemplateURLForGUID(engine_guid);
  if (extension && engine && service_->CanMakeDefault(engine)) {
    MakeDefault(*extension, engine);
  }
}

}  // namespace extensions
