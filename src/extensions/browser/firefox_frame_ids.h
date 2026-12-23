// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#ifndef EXTENSIONS_BROWSER_FIREFOX_FRAME_IDS_H_
#define EXTENSIONS_BROWSER_FIREFOX_FRAME_IDS_H_

#include <string>

#include "third_party/blink/public/common/tokens/tokens.h"

namespace content {
class RenderFrameHost;
}

namespace extensions {

// What webNavigation, webRequest and scripting call a frame and its document.
struct FirefoxFrameIds {
  std::string document_id;
  int frame_id;
};

// Firefox add-ons (dubna's webextensions/README.md): runtime.getDocumentId and
// runtime.getFrameId (extensions/renderer/api/firefox_frame_ids.h). The IDs of
// the frame that `frame_token` names in `caller`'s process, and of its current
// document: a frame there, or the placeholder of a frame in another process,
// such as a cross-site frame or parent. Empty and -1 when there is no such
// frame.
FirefoxFrameIds GetFirefoxFrameIds(content::RenderFrameHost& caller,
                                   const blink::FrameToken& frame_token);

}  // namespace extensions

#endif  // EXTENSIONS_BROWSER_FIREFOX_FRAME_IDS_H_
