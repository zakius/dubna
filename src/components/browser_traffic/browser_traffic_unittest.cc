// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#include "components/browser_traffic/browser_traffic.h"

#include <memory>
#include <utility>

#include "base/at_exit.h"
#include "base/i18n/icu_util.h"
#include "base/memory/scoped_refptr.h"
#include "build/build_config.h"
#include "components/prefs/in_memory_pref_store.h"
#include "components/prefs/pref_registry_simple.h"
#include "components/prefs/pref_service.h"
#include "components/prefs/pref_service_factory.h"
#include "testing/gtest/include/gtest/gtest.h"

namespace browser_traffic {
namespace {

// The rows of a Windows per-user install; Linux has no browser updates row.
constexpr Row kRows[] = {Row::kCertificates,   Row::kDrm,
                         Row::kExtensions,     Row::kContentBlocker,
                         Row::kDictionaries,   Row::kBangs,
                         Row::kBrowserUpdates};

// In memory. TestingPrefServiceSimple's target needs Chromium's test fonts,
// which the browsers' trees don't download.
std::unique_ptr<PrefService> MakeLocalState() {
  auto registry = base::MakeRefCounted<PrefRegistrySimple>();
  RegisterLocalStatePrefs(registry.get());
  PrefServiceFactory factory;
  factory.set_user_prefs(base::MakeRefCounted<InMemoryPrefStore>());
  return factory.Create(std::move(registry));
}

class BrowserTrafficTest : public testing::Test {
 protected:
  PrefService& prefs() { return *local_state_; }

  std::unique_ptr<PrefService> local_state_ = MakeLocalState();
};

TEST_F(BrowserTrafficTest, DefaultIsDirect) {
  EXPECT_EQ(GetPreset(prefs(), kRows), Preset::kDirect);
  EXPECT_EQ(GetRoute(prefs(), Row::kCertificates), Route::kDirect);
  // A row only has its own routes.
  EXPECT_EQ(GetRoute(prefs(), Row::kBangs), Route::kProxy);
  EXPECT_EQ(GetRoute(prefs(), Row::kBrowserUpdates), Route::kDirect);
  EXPECT_FALSE(NeedsServer(prefs(), kRows));
  EXPECT_FALSE(SetupFinished(prefs()));
}

// Until setup is finished every row is held, as under Shut in, whatever it
// says; then the rows apply.
TEST_F(BrowserTrafficTest, RowsWaitForSetup) {
  RecordDrmNeeded(prefs());
  for (Row row : kRows) {
    EXPECT_FALSE(FetchesAutomatically(prefs(), row));
  }
  const base::Time now = base::Time::Now();
  RecordCertificatesUpdated(prefs(), now);
  EXPECT_FALSE(CertificatesStale(prefs(), now + base::Days(30)));
  EXPECT_FALSE(CertificatesStaleAt(prefs(), now));
  FinishSetup(prefs());
  EXPECT_TRUE(SetupFinished(prefs()));
  for (Row row : kRows) {
    // Bangs go only through the server, which isn't set.
    EXPECT_EQ(FetchesAutomatically(prefs(), row), row != Row::kBangs)
        << RowName(row);
  }
  EXPECT_TRUE(CertificatesStale(prefs(), now + base::Days(30)));
}

// oganesson's setup recorded only the browser traffic choice: a desktop
// profile that made it has finished setup.
TEST_F(BrowserTrafficTest, AnEarlierChoiceFinishedSetup) {
  prefs().SetBoolean("browser_traffic.chosen", true);
  SetLocalState(&prefs());
  SetLocalState(nullptr);
#if BUILDFLAG(IS_ANDROID)
  EXPECT_FALSE(SetupFinished(prefs()));
#else
  EXPECT_TRUE(SetupFinished(prefs()));
#endif
  EXPECT_FALSE(prefs().GetBoolean("browser_traffic.chosen"));
}

TEST_F(BrowserTrafficTest, PresetsAreDerived) {
  ApplyPreset(prefs(), Preset::kThroughServer, kRows);
  EXPECT_EQ(GetPreset(prefs(), kRows), Preset::kThroughServer);
  EXPECT_EQ(GetRoute(prefs(), Row::kExtensions), Route::kProxy);
  // Browser updates can't go through the server: the preset skips the route.
  EXPECT_EQ(GetRoute(prefs(), Row::kBrowserUpdates), Route::kDirect);
  EXPECT_EQ(GetHealthCheck(prefs()), HealthCheck::kPeriodically);
  EXPECT_TRUE(NeedsServer(prefs(), kRows));

  // Shut in leaves the routes as they are.
  ApplyPreset(prefs(), Preset::kShutIn, kRows);
  EXPECT_EQ(GetPreset(prefs(), kRows), Preset::kShutIn);
  EXPECT_EQ(GetRoute(prefs(), Row::kExtensions), Route::kProxy);
  EXPECT_EQ(GetDownload(prefs(), Row::kCertificates), Download::kOnRequest);
  EXPECT_EQ(GetHealthCheck(prefs()), HealthCheck::kOnRequest);

  // One row off a preset makes Custom.
  ApplyPreset(prefs(), Preset::kDirect, kRows);
  EXPECT_EQ(GetPreset(prefs(), kRows), Preset::kDirect);
  SetRoute(prefs(), Row::kDictionaries, Route::kProxy);
  EXPECT_EQ(GetPreset(prefs(), kRows), Preset::kCustom);
  SetRoute(prefs(), Row::kDictionaries, Route::kDirect);
  SetDownload(prefs(), Row::kBangs, Download::kOnRequest);
  EXPECT_EQ(GetPreset(prefs(), kRows), Preset::kCustom);

  // Custom sets nothing.
  ApplyPreset(prefs(), Preset::kCustom, kRows);
  EXPECT_EQ(GetDownload(prefs(), Row::kBangs), Download::kOnRequest);
}

TEST_F(BrowserTrafficTest, PresetsSetOnlyTheShownRows) {
  constexpr Row kLinuxRows[] = {Row::kCertificates, Row::kDrm,
                                Row::kExtensions,   Row::kContentBlocker,
                                Row::kDictionaries, Row::kBangs};
  ApplyPreset(prefs(), Preset::kShutIn, kLinuxRows);
  EXPECT_EQ(GetPreset(prefs(), kLinuxRows), Preset::kShutIn);
  EXPECT_EQ(GetDownload(prefs(), Row::kBrowserUpdates), Download::kAutomatic);
  EXPECT_EQ(GetPreset(prefs(), kRows), Preset::kCustom);
}

TEST_F(BrowserTrafficTest, ARouteTheRowLacksIsIgnored) {
  SetRoute(prefs(), Row::kBangs, Route::kDirect);
  SetRoute(prefs(), Row::kBrowserUpdates, Route::kProxy);
  EXPECT_EQ(GetRoute(prefs(), Row::kBangs), Route::kProxy);
  EXPECT_EQ(GetRoute(prefs(), Row::kBrowserUpdates), Route::kDirect);
}

// Firefox add-ons have a row apart from Chrome Web Store extensions, and
// presets set only its Download.
TEST_F(BrowserTrafficTest, FirefoxExtensionsGoOnlyDirect) {
  constexpr Row kExtensionRows[] = {Row::kExtensions, Row::kFirefoxExtensions};
  FinishSetup(prefs());
  EXPECT_EQ(RowName(Row::kFirefoxExtensions), "firefox_extensions");
  EXPECT_TRUE(HasRoute(Row::kFirefoxExtensions, Route::kDirect));
  EXPECT_FALSE(HasRoute(Row::kFirefoxExtensions, Route::kProxy));

  ApplyPreset(prefs(), Preset::kShutIn, kExtensionRows);
  EXPECT_EQ(GetPreset(prefs(), kExtensionRows), Preset::kShutIn);
  EXPECT_EQ(GetDownload(prefs(), Row::kFirefoxExtensions),
            Download::kOnRequest);
  EXPECT_FALSE(FetchesAutomatically(prefs(), Row::kFirefoxExtensions));

  ApplyPreset(prefs(), Preset::kThroughServer, kExtensionRows);
  EXPECT_EQ(GetPreset(prefs(), kExtensionRows), Preset::kThroughServer);
  EXPECT_EQ(GetRoute(prefs(), Row::kExtensions), Route::kProxy);
  EXPECT_EQ(GetRoute(prefs(), Row::kFirefoxExtensions), Route::kDirect);
  // Only the proxied row waits for a server.
  EXPECT_FALSE(FetchesAutomatically(prefs(), Row::kExtensions));
  EXPECT_TRUE(FetchesAutomatically(prefs(), Row::kFirefoxExtensions));

  // The user's choice for one isn't the other's.
  SetDownload(prefs(), Row::kFirefoxExtensions, Download::kOnRequest);
  EXPECT_EQ(GetDownload(prefs(), Row::kExtensions), Download::kAutomatic);
}

// On the desktop, the row takes over the user's setting for Extensions once,
// at the first start that has it. On Android, which doesn't show it, it goes
// on following Extensions.
TEST_F(BrowserTrafficTest, FirefoxExtensionsStartAsExtensions) {
  SetDownload(prefs(), Row::kExtensions, Download::kOnRequest);
  SetLocalState(&prefs());
  EXPECT_EQ(GetDownload(prefs(), Row::kFirefoxExtensions),
            Download::kOnRequest);

  SetDownload(prefs(), Row::kExtensions, Download::kAutomatic);
  SetLocalState(&prefs());
  SetLocalState(nullptr);
#if BUILDFLAG(IS_ANDROID)
  EXPECT_EQ(GetDownload(prefs(), Row::kFirefoxExtensions),
            Download::kAutomatic);
#else
  EXPECT_EQ(GetDownload(prefs(), Row::kFirefoxExtensions),
            Download::kOnRequest);
#endif
}

TEST_F(BrowserTrafficTest, ServerMustBeHttpsOrLocalHttp) {
  EXPECT_EQ(ParseServer("https://services.example.org"),
            GURL("https://services.example.org/"));
  EXPECT_EQ(ParseServer("https://example.org/?x=1#y"),
            GURL("https://example.org/"));
  EXPECT_FALSE(ParseServer("https://example.org/helium"));
  EXPECT_EQ(ParseServer("http://localhost:8080"),
            GURL("http://localhost:8080/"));
  EXPECT_EQ(ParseServer("http://127.0.0.1"), GURL("http://127.0.0.1/"));
  EXPECT_FALSE(ParseServer(""));
  EXPECT_FALSE(ParseServer("services.example.org"));
  EXPECT_FALSE(ParseServer("http://services.example.org"));
  EXPECT_FALSE(ParseServer("ftp://localhost"));
  EXPECT_FALSE(ParseServer("file:///srv"));
  EXPECT_FALSE(ParseServer("https://"));
}

TEST_F(BrowserTrafficTest, ProxyURLsAreOnTheServer) {
  SetServer(prefs(), "https://example.org");
  SetRoute(prefs(), Row::kCertificates, Route::kProxy);
  SetRoute(prefs(), Row::kContentBlocker, Route::kProxy);
  EXPECT_EQ(GetProxyURL(prefs(), Row::kCertificates, "com"),
            GURL("https://example.org/com"));
  EXPECT_EQ(GetProxyURL(prefs(), Row::kContentBlocker, "ubo/assets.json"),
            GURL("https://example.org/ubo/assets.json"));
  EXPECT_EQ(GetProxyURL(prefs(), Row::kBangs, "bangs.json"),
            GURL("https://example.org/bangs.json"));
  // A direct row goes to its own source.
  EXPECT_FALSE(GetProxyURL(prefs(), Row::kExtensions, "ext"));
  EXPECT_FALSE(IsIdle(prefs(), Row::kExtensions));
}

// Without a valid server a proxied row has no URL at all: never direct, never
// Helium's own server.
TEST_F(BrowserTrafficTest, NoFallback) {
  FinishSetup(prefs());
  ApplyPreset(prefs(), Preset::kThroughServer, kRows);
  for (const char* server : {"", "not a url", "http://example.org",
                             "https://services.helium.imput.net:bad"}) {
    SetServer(prefs(), server);
    for (Row row : kRows) {
      if (row == Row::kBrowserUpdates) {
        continue;
      }
      EXPECT_FALSE(GetProxyURL(prefs(), row, "x")) << server;
      EXPECT_TRUE(IsIdle(prefs(), row)) << server;
      EXPECT_FALSE(FetchesAutomatically(prefs(), row)) << server;
    }
    EXPECT_TRUE(FetchesAutomatically(prefs(), Row::kBrowserUpdates));
  }
  SetServer(prefs(), "https://services.example.org");
  EXPECT_TRUE(FetchesAutomatically(prefs(), Row::kCertificates));
}

// DRM's Automatic waits for the first page that needs it, then stays on, as
// On request stays off.
TEST_F(BrowserTrafficTest, DrmWaitsForAPage) {
  FinishSetup(prefs());
  EXPECT_FALSE(DrmNeeded(prefs()));
  EXPECT_FALSE(FetchesAutomatically(prefs(), Row::kDrm));
  RecordDrmNeeded(prefs());
  EXPECT_TRUE(FetchesAutomatically(prefs(), Row::kDrm));
  SetDownload(prefs(), Row::kDrm, Download::kOnRequest);
  EXPECT_TRUE(DrmNeeded(prefs()));
  EXPECT_FALSE(FetchesAutomatically(prefs(), Row::kDrm));
  // A preset leaves the record alone.
  ApplyPreset(prefs(), Preset::kDirect, kRows);
  EXPECT_EQ(GetPreset(prefs(), kRows), Preset::kDirect);
  EXPECT_TRUE(FetchesAutomatically(prefs(), Row::kDrm));
  // Withdrawn consent to Widevine (the desktop) forgets it.
  ForgetDrmNeeded(prefs());
  EXPECT_FALSE(FetchesAutomatically(prefs(), Row::kDrm));
}

TEST_F(BrowserTrafficTest, OnlyAutomaticCertificateDataTurnsStale) {
  FinishSetup(prefs());
  const base::Time now = base::Time::Now();
  RecordCertificatesUpdated(prefs(), now);
  EXPECT_FALSE(CertificatesStale(prefs(), now + base::Hours(23)));
  EXPECT_EQ(CertificatesStaleAt(prefs(), now), now + kCertificatesStaleAfter);
  EXPECT_TRUE(CertificatesStale(prefs(), now + base::Hours(25)));
  EXPECT_FALSE(CertificatesStaleAt(prefs(), now + base::Hours(25)));

  SetDownload(prefs(), Row::kCertificates, Download::kOnRequest);
  EXPECT_FALSE(CertificatesStale(prefs(), now + base::Days(30)));
  EXPECT_FALSE(CertificatesStaleAt(prefs(), now));
}

TEST_F(BrowserTrafficTest, ComponentsHaveRows) {
  EXPECT_EQ(RowForComponent("hfnkpimlhhgieaddgfemjhofmfblmnib"),
            Row::kCertificates);
  EXPECT_EQ(RowForComponent("efniojlnjndmcbiieegkicadnoecjjef"),
            Row::kCertificates);
  EXPECT_EQ(RowForComponent("oimompecagnajdejgnnjijobebaeigek"), Row::kDrm);
  EXPECT_FALSE(RowForComponent("aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa"));
  for (Row row : kAllRows) {
    EXPECT_EQ(RowFromName(RowName(row)), row);
  }
}

}  // namespace
}  // namespace browser_traffic

// Chromium's run_all_unittests needs its test fonts, which the browsers'
// trees don't download.
int main(int argc, char** argv) {
  base::AtExitManager at_exit;
  base::i18n::InitializeICU();
  testing::InitGoogleTest(&argc, argv);
  return RUN_ALL_TESTS();
}
