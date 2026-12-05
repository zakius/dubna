// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#ifndef CHROME_BROWSER_HARDENING_HARDENING_H_
#define CHROME_BROWSER_HARDENING_HARDENING_H_

#include <string>
#include <vector>

class PrefRegistrySimple;
class PrefService;
class Profile;

namespace base {
class FeatureList;
}

namespace content {
class RenderFrameHost;
}

namespace mojo {
template <typename ContextType>
class BinderMapWithContext;
}

// The hardening opt-ins: off by default, offered on setup's hardening page and
// turned on by its Paranoid mode, and in Settings afterwards. Each browser
// shows them as its own UI does, with the titles and descriptions given here.
// Most of them set Chromium's own features from Local State at startup, so a
// change applies after a restart. The JIT one is the default of Chromium's
// JavaScript optimizer site setting, whose Block runs a site without JIT
// (javascript_optimizer_jit.h); it applies to the pages loaded after it
// changes.
namespace hardening {

// In the order the pages show them. The values are the ids each browser's UI
// passes back (tennessine's HardeningBridge has them too).
enum class Item {
  // Every site, and every origin, in a process of its own.
  kSiteIsolation = 0,
  // Caches, connections and HTTP sign-ins kept per top-level site.
  kPartitioning = 1,
  // No motion sensors, payments, WebGPU or battery status.
  kAttackSurface = 2,
  // HSTS for top-level navigations only, and Certificate Transparency.
  kHttps = 3,
  // The JavaScript optimizer setting's default is Block: no JIT.
  kJit = 4,
  // Memory tagging (MTE) in every process, where the device has it.
  kMemoryTagging = 5,
};

// The items this platform has, in their order: memory tagging is Android's.
std::vector<Item> ShownItems();

std::u16string Title(Item item);
// The description, with when a change applies, and for memory tagging whether
// this device has it.
std::u16string Description(Item item);

void RegisterLocalStatePrefs(PrefRegistrySimple* registry);

// Before Chromium's own overrides, from the browser's field trials setup:
// the features of the items Local State turns on. A feature the command line
// sets keeps its setting. What it registers is in use until the next start.
void RegisterFeatureOverrides(PrefService* local_state,
                              base::FeatureList* feature_list);

// The JIT item is the profile's, as the user set it (a policy's setting
// doesn't count); the rest are the browser's, in Local State.
bool IsOn(Item item, Profile* profile);
void SetOn(Item item, bool on, Profile* profile);
// Whether the item can do anything here: memory tagging needs a CPU with MTE.
// Setup's Paranoid mode leaves an unavailable item off, and the UI disables it.
bool IsAvailable(Item item);
// Whether the item's setting differs from the one in use until a restart.
bool NeedsRestart(Item item);
bool AnyNeedsRestart();

// Setup's Paranoid mode (on), for the available shown items, and Use defaults
// (off), for all of them.
void SetAll(bool on, Profile* profile);

// For ChromeContentBrowserClient::RegisterBrowserInterfaceBindersForFrame:
// with the attack surface item in use, every motion sensor is refused, and
// the battery status always reads full and charging (oganesson's Inox patch
// disable-battery-status-service, from Helium, does that everywhere).
void PopulateFrameBinders(
    content::RenderFrameHost* render_frame_host,
    mojo::BinderMapWithContext<content::RenderFrameHost*>* map);

}  // namespace hardening

#endif  // CHROME_BROWSER_HARDENING_HARDENING_H_
