// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#include "chrome/browser/hardening/hardening.h"

#include <array>
#include <memory>
#include <utility>

#include "base/allocator/partition_alloc_features.h"
#include "base/cpu.h"
#include "base/feature_list.h"
#include "base/metrics/field_trial.h"
#include "base/metrics/field_trial_params.h"
#include "build/build_config.h"
#include "chrome/browser/browser_features.h"
#include "chrome/browser/browser_process.h"
#include "chrome/browser/content_settings/host_content_settings_map_factory.h"
#include "chrome/browser/content_settings/javascript_optimizer_jit.h"
#include "chrome/browser/profiles/profile.h"
#include "chrome/common/chrome_features.h"
#include "chrome/grit/oganesson_strings.h"
#include "components/content_settings/core/browser/host_content_settings_map.h"
#include "components/prefs/pref_registry_simple.h"
#include "components/prefs/pref_service.h"
#include "content/public/browser/render_frame_host.h"
#include "content/public/common/content_features.h"
#include "gpu/config/gpu_finch_features.h"
#include "mojo/public/cpp/bindings/binder_map.h"
#include "mojo/public/cpp/bindings/self_owned_receiver.h"
#include "net/base/features.h"
#include "services/device/public/mojom/battery_monitor.mojom.h"
#include "services/device/public/mojom/battery_status.mojom.h"
#include "services/device/public/mojom/sensor_provider.mojom.h"
#include "services/network/public/cpp/features.h"
#include "third_party/blink/public/mojom/sensor/web_sensor_provider.mojom.h"
#include "ui/base/l10n/l10n_util.h"
#include "url/gurl.h"

#if BUILDFLAG(IS_ANDROID)
#include "components/site_isolation/features.h"
#endif

namespace hardening {

namespace {

constexpr size_t kItemCount = 6;

// What RegisterFeatureOverrides() registered, by item.
std::array<bool, kItemCount> g_in_use = {};

// The Local State pref of each item but JIT.
const char* PrefName(Item item) {
  switch (item) {
    case Item::kSiteIsolation:
      return "hardening.site_isolation";
    case Item::kPartitioning:
      return "hardening.partitioning";
    case Item::kAttackSurface:
      return "hardening.attack_surface";
    case Item::kHttps:
      return "hardening.https";
    case Item::kJit:
      return nullptr;
    case Item::kMemoryTagging:
      return "hardening.memory_tagging";
  }
}

std::vector<base::FeatureList::FeatureOverrideInfo> Overrides(Item item) {
  using enum base::FeatureList::OverrideState;
  switch (item) {
    case Item::kSiteIsolation:
      return {
          {std::cref(features::kSitePerProcess), OVERRIDE_ENABLE_FEATURE},
          {std::cref(features::kStrictOriginIsolation),
           OVERRIDE_ENABLE_FEATURE},
#if BUILDFLAG(IS_ANDROID)
          // Isolated however little memory the device has.
          {std::cref(site_isolation::features::
                         kSiteIsolationEnableMemoryThresholdAndroid),
           OVERRIDE_DISABLE_FEATURE},
#endif
      };
    case Item::kPartitioning:
      return {
          {std::cref(net::features::kSplitCacheByNetworkIsolationKey),
           OVERRIDE_ENABLE_FEATURE},
          {std::cref(net::features::kSplitCacheByIncludeCredentials),
           OVERRIDE_ENABLE_FEATURE},
          {std::cref(net::features::kSplitCodeCacheByNetworkIsolationKey),
           OVERRIDE_ENABLE_FEATURE},
          {std::cref(net::features::kPartitionConnectionsByNetworkIsolationKey),
           OVERRIDE_ENABLE_FEATURE},
          {std::cref(network::features::kSplitAuthCacheByNetworkIsolationKey),
           OVERRIDE_ENABLE_FEATURE},
      };
    case Item::kAttackSurface:
      // The sensors and the battery are binders (PopulateFrameBinders).
      return {
          {std::cref(features::kWebPayments), OVERRIDE_DISABLE_FEATURE},
          {std::cref(features::kWebGPUService), OVERRIDE_DISABLE_FEATURE},
      };
    case Item::kHttps:
      return {
          {std::cref(net::features::kHstsTopLevelNavigationsOnly),
           OVERRIDE_ENABLE_FEATURE},
          {std::cref(features::kCertificateTransparencyAskBeforeEnabling),
           OVERRIDE_ENABLE_FEATURE},
      };
    case Item::kJit:
      return {};
    case Item::kMemoryTagging:
      // Not permissive: a tag fault stops the process instead of turning
      // tagging off in it. Every process's tagging is a feature param, below.
      return {
          {std::cref(base::features::kPartitionAllocPermissiveMte),
           OVERRIDE_DISABLE_FEATURE},
      };
  }
}

// PartitionAlloc's memory tagging in every process: its "enabled-processes"
// param, which only a field trial can give.
void RegisterMemoryTaggingTrial(base::FeatureList* feature_list) {
  static constexpr char kTrial[] = "HardeningMemoryTagging";
  static constexpr char kGroup[] = "AllProcesses";
  base::AssociateFieldTrialParams(
      kTrial, kGroup,
      {{base::features::kMemoryTaggingEnabledProcessesParam.name,
        "all-processes"}});
  base::FieldTrial* trial =
      base::FieldTrialList::CreateFieldTrial(kTrial, kGroup);
  if (trial) {
    feature_list->RegisterFieldTrialOverride(
        base::features::kPartitionAllocMemoryTagging.name,
        base::FeatureList::OVERRIDE_ENABLE_FEATURE, trial);
  }
}

// Full and charging, as BatteryStatus's defaults are. The first query gets
// it; the later ones wait for a change that never comes, as the device
// service's would.
class FullBattery : public device::mojom::BatteryMonitor {
 public:
  void QueryNextStatus(QueryNextStatusCallback callback) override {
    if (answered_) {
      waiting_ = std::move(callback);
      return;
    }
    answered_ = true;
    std::move(callback).Run(device::mojom::BatteryStatus::New());
  }

 private:
  bool answered_ = false;
  QueryNextStatusCallback waiting_;
};

void BindFullBattery(
    content::RenderFrameHost* render_frame_host,
    mojo::PendingReceiver<device::mojom::BatteryMonitor> receiver) {
  mojo::MakeSelfOwnedReceiver(std::make_unique<FullBattery>(),
                              std::move(receiver));
}

// Every motion sensor (and the device motion and orientation events, which
// read them) refused, as when the permission is denied.
class NoSensors : public blink::mojom::WebSensorProvider {
 public:
  void GetSensor(device::mojom::SensorType type,
                 bool user_gesture,
                 GetSensorCallback callback) override {
    std::move(callback).Run(
        device::mojom::SensorCreationResult::ERROR_NOT_ALLOWED, nullptr);
  }
};

void BindNoSensors(
    content::RenderFrameHost* render_frame_host,
    mojo::PendingReceiver<blink::mojom::WebSensorProvider> receiver) {
  mojo::MakeSelfOwnedReceiver(std::make_unique<NoSensors>(),
                              std::move(receiver));
}

HostContentSettingsMap* SettingsMap(Profile* profile) {
  return HostContentSettingsMapFactory::GetForProfile(profile);
}

}  // namespace

std::vector<Item> ShownItems() {
  std::vector<Item> items = {Item::kSiteIsolation, Item::kPartitioning,
                             Item::kAttackSurface, Item::kHttps, Item::kJit};
#if BUILDFLAG(IS_ANDROID)
  items.push_back(Item::kMemoryTagging);
#endif
  return items;
}

std::u16string Title(Item item) {
  switch (item) {
    case Item::kSiteIsolation:
      return l10n_util::GetStringUTF16(IDS_HARDENING_SITE_ISOLATION);
    case Item::kPartitioning:
      return l10n_util::GetStringUTF16(IDS_HARDENING_PARTITIONING);
    case Item::kAttackSurface:
      return l10n_util::GetStringUTF16(IDS_HARDENING_ATTACK_SURFACE);
    case Item::kHttps:
      return l10n_util::GetStringUTF16(IDS_HARDENING_HTTPS);
    case Item::kJit:
      return l10n_util::GetStringUTF16(IDS_HARDENING_JIT);
    case Item::kMemoryTagging:
      return l10n_util::GetStringUTF16(IDS_HARDENING_MEMORY_TAGGING);
  }
}

std::u16string Description(Item item) {
  switch (item) {
    case Item::kSiteIsolation:
      return l10n_util::GetStringUTF16(
          IDS_HARDENING_SITE_ISOLATION_DESCRIPTION);
    case Item::kPartitioning:
      return l10n_util::GetStringUTF16(IDS_HARDENING_PARTITIONING_DESCRIPTION);
    case Item::kAttackSurface:
      return l10n_util::GetStringUTF16(
          IDS_HARDENING_ATTACK_SURFACE_DESCRIPTION);
    case Item::kHttps:
      return l10n_util::GetStringUTF16(IDS_HARDENING_HTTPS_DESCRIPTION);
    case Item::kJit:
      return l10n_util::GetStringUTF16(IDS_HARDENING_JIT_DESCRIPTION);
    case Item::kMemoryTagging:
      return l10n_util::GetStringUTF16(
          base::CPU::GetInstanceNoAllocation().has_mte()
              ? IDS_HARDENING_MEMORY_TAGGING_DESCRIPTION
              : IDS_HARDENING_MEMORY_TAGGING_UNAVAILABLE_DESCRIPTION);
  }
}

void RegisterLocalStatePrefs(PrefRegistrySimple* registry) {
  for (size_t i = 0; i < kItemCount; ++i) {
    if (const char* pref = PrefName(static_cast<Item>(i))) {
      registry->RegisterBooleanPref(pref, false);
    }
  }
}

void RegisterFeatureOverrides(PrefService* local_state,
                              base::FeatureList* feature_list) {
  if (!local_state) {
    return;
  }
  for (Item item : ShownItems()) {
    const char* pref = PrefName(item);
    if (!pref || !local_state->GetBoolean(pref)) {
      continue;
    }
    g_in_use[static_cast<size_t>(item)] = true;
    // Replacing a "use default" override, as variations::FeatureOverrides
    // does, but not a command line's enable or disable.
    feature_list->RegisterExtraFeatureOverrides(
        Overrides(item), /*replace_use_default_overrides=*/true);
    if (item == Item::kMemoryTagging) {
      RegisterMemoryTaggingTrial(feature_list);
    }
  }
}

bool IsAvailable(Item item) {
  return item != Item::kMemoryTagging ||
         base::CPU::GetInstanceNoAllocation().has_mte();
}

bool IsOn(Item item, Profile* profile) {
  if (item == Item::kJit) {
    // The default the user chose: not one a policy sets.
    return javascript_optimizer_jit::IsJitOffForSite(SettingsMap(profile),
                                                     GURL());
  }
  return g_browser_process->local_state()->GetBoolean(PrefName(item));
}

void SetOn(Item item, bool on, Profile* profile) {
  if (item == Item::kJit) {
    // Off puts the setting back to its default.
    SettingsMap(profile)->SetDefaultContentSetting(
        ContentSettingsType::JAVASCRIPT_OPTIMIZER,
        on ? CONTENT_SETTING_BLOCK : CONTENT_SETTING_DEFAULT);
    return;
  }
  g_browser_process->local_state()->SetBoolean(PrefName(item), on);
}

bool NeedsRestart(Item item) {
  if (item == Item::kJit || !IsAvailable(item)) {
    return false;
  }
  return g_browser_process->local_state()->GetBoolean(PrefName(item)) !=
         g_in_use[static_cast<size_t>(item)];
}

bool AnyNeedsRestart() {
  for (Item item : ShownItems()) {
    if (NeedsRestart(item)) {
      return true;
    }
  }
  return false;
}

void SetAll(bool on, Profile* profile) {
  for (Item item : ShownItems()) {
    // Paranoid mode leaves out what would do nothing here.
    if (!on || IsAvailable(item)) {
      SetOn(item, on, profile);
    }
  }
}

void PopulateFrameBinders(
    content::RenderFrameHost* render_frame_host,
    mojo::BinderMapWithContext<content::RenderFrameHost*>* map) {
  if (g_in_use[static_cast<size_t>(Item::kAttackSurface)]) {
    map->Add<device::mojom::BatteryMonitor>(&BindFullBattery);
    map->Add<blink::mojom::WebSensorProvider>(&BindNoSensors);
  }
}

}  // namespace hardening
