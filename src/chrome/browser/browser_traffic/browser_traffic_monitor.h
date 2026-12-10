// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#ifndef CHROME_BROWSER_BROWSER_TRAFFIC_BROWSER_TRAFFIC_MONITOR_H_
#define CHROME_BROWSER_BROWSER_TRAFFIC_BROWSER_TRAFFIC_MONITOR_H_

#include <vector>

#include "base/functional/callback_forward.h"
#include "components/browser_traffic/browser_traffic.h"

class GURL;

namespace content {
class WebContents;
}  // namespace content

// The browser's side of browser traffic (components/browser_traffic): which
// rows it shows, the server's health check, and the certificate data's age,
// which oganesson's app menu badges.
namespace browser_traffic {

// How browser updates show on the Browser traffic page.
enum class BrowserUpdates {
  kRow,             // a Windows per-user install: WinSparkle, a row
  kManaged,         // a Windows all-users install: read-only
  kPackageManager,  // Linux, Android: a note, or nothing
};
BrowserUpdates GetBrowserUpdates();

// The rows the page shows, which its presets set.
std::vector<Row> ShownRows();

// From the end of startup to shutdown: the hourly health check, the age of
// the certificate data, and the results of component update checks, which are
// the real fetches through the server. Tells the profiles' Helium code of
// every change: their prefs are derived from Local State.
void StartMonitor();
void StopMonitor();

// Asks `server`, a ParseServer() result, for helium-services' connectivity
// check. Records the answer when `server` is the one in use.
void CheckServer(const GURL& server, base::OnceCallback<void(bool)> callback);

// Updates the components of `row` (ComponentsOf) now, whatever its Download
// setting. `done` gets whether every component's check succeeded.
void UpdateComponentsNow(Row row);
void UpdateComponentsNow(Row row, base::OnceCallback<void(bool)> done);

// `page` asked for Widevine (key_system_requests.h): on Android, records that
// the browser has needed DRM (RecordDrmNeeded()). On the desktop, Helium's
// Widevine prompt handles installation and consent, which records it.
void OnPageAsksForWidevine(content::WebContents* page);

}  // namespace browser_traffic

#endif  // CHROME_BROWSER_BROWSER_TRAFFIC_BROWSER_TRAFFIC_MONITOR_H_
