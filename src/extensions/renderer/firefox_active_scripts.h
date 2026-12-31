// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#ifndef EXTENSIONS_RENDERER_FIREFOX_ACTIVE_SCRIPTS_H_
#define EXTENSIONS_RENDERER_FIREFOX_ACTIVE_SCRIPTS_H_

#include <map>
#include <optional>
#include <set>
#include <string>
#include <utility>

#include "extensions/common/extension_id.h"
#include "extensions/common/mojom/run_location.mojom-shared.h"
#include "third_party/blink/public/common/tokens/tokens.h"

namespace content {
class RenderFrame;
}

namespace extensions {

namespace mojom {
class HostID;
}

// Firefox add-ons (dubna's webextensions/README.md): in Firefox a click on the
// button of a Manifest V3 add-on without access to the page's site runs its
// content scripts, once each, in the frames that are there then
// (chrome/browser/extensions/firefox_active_scripts.cc). activeTab alone, which
// a menu gives too and which lasts until the page goes, runs none: a frame that
// loads after the click waits for the next one.
//
// What ran in a frame's document. In Firefox a script runs once in one, be it
// at load or by a click.
class FirefoxActiveScripts {
 public:
  FirefoxActiveScripts();
  ~FirefoxActiveScripts();

  // A click ran `extension_id`'s scripts there.
  void Activate(const blink::DocumentToken& document,
                const ExtensionId& extension_id);
  bool IsActive(const blink::DocumentToken& document,
                const ExtensionId& extension_id) const;

  // Records that a script ran at `run_location`: its style sheets and its code
  // may run at different ones. Returns false if it had before.
  bool AddScript(const blink::DocumentToken& document,
                 const ExtensionId& extension_id,
                 const std::string& script_id,
                 mojom::RunLocation run_location);

  // When the add-on stops: its scripts run again after its next start.
  void Forget(const ExtensionId& extension_id);

 private:
  struct Scripts {
    Scripts();
    Scripts(Scripts&&);
    Scripts& operator=(Scripts&&);
    ~Scripts();

    bool clicked = false;
    std::set<std::pair<std::string, mojom::RunLocation>> ran;
  };

  // Drops what ran in an earlier document.
  void SetDocument(const blink::DocumentToken& document);

  std::optional<blink::DocumentToken> document_;
  std::map<ExtensionId, Scripts> scripts_;
};

// Whether the content scripts of `host_id` may run in `frame` only by the
// add-on's own access to the site, not by activeTab: those of a Manifest V3
// Firefox add-on without such a click.
bool WaitsForFirefoxClick(const mojom::HostID& host_id,
                          content::RenderFrame& frame);

// Whether `host_id`'s content script may run in `frame`, which records that it
// does. False for one of a Manifest V3 Firefox add-on that ran there already.
bool MayRunFirefoxScriptAgain(const mojom::HostID& host_id,
                              const std::string& script_id,
                              mojom::RunLocation run_location,
                              content::RenderFrame& frame);

}  // namespace extensions

#endif  // EXTENSIONS_RENDERER_FIREFOX_ACTIVE_SCRIPTS_H_
