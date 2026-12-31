// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#ifndef EXTENSIONS_RENDERER_FIREFOX_ACTIVE_SCRIPTS_H_
#define EXTENSIONS_RENDERER_FIREFOX_ACTIVE_SCRIPTS_H_

#include <optional>

#include "base/containers/flat_set.h"
#include "extensions/common/extension_id.h"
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
// The add-ons whose scripts a click ran in a frame's document.
class FirefoxActiveScripts {
 public:
  FirefoxActiveScripts();
  ~FirefoxActiveScripts();

  // Returns false if a click ran them there before.
  bool Activate(const blink::DocumentToken& document,
                const ExtensionId& extension_id);
  bool IsActive(const blink::DocumentToken& document,
                const ExtensionId& extension_id) const;

 private:
  std::optional<blink::DocumentToken> document_;
  base::flat_set<ExtensionId> extensions_;
};

// Whether the content scripts of `host_id` may run in `frame` only by the
// add-on's own access to the site, not by activeTab: those of a Manifest V3
// Firefox add-on without such a click.
bool WaitsForFirefoxClick(const mojom::HostID& host_id,
                          content::RenderFrame& frame);

}  // namespace extensions

#endif  // EXTENSIONS_RENDERER_FIREFOX_ACTIVE_SCRIPTS_H_
