// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#include "extensions/browser/firefox_active_tab_document.h"

#include "base/containers/flat_set.h"
#include "content/public/browser/document_user_data.h"
#include "content/public/browser/render_frame_host.h"
#include "content/public/browser/web_contents.h"
#include "extensions/common/extension.h"
#include "extensions/common/firefox_add_on.h"

namespace extensions {

namespace {

class ActiveTabDocument : public content::DocumentUserData<ActiveTabDocument> {
 public:
  base::flat_set<ExtensionId> extensions;

 private:
  explicit ActiveTabDocument(content::RenderFrameHost* page)
      : DocumentUserData(page) {}
  friend DocumentUserData;
  DOCUMENT_USER_DATA_KEY_DECL();
};

DOCUMENT_USER_DATA_KEY_IMPL(ActiveTabDocument);

}  // namespace

void RecordFirefoxActiveTabDocument(content::WebContents& contents,
                                    const Extension& extension) {
  if (!IsFirefoxAddOn(extension)) {
    return;
  }
  ActiveTabDocument::GetOrCreateForCurrentDocument(
      contents.GetPrimaryMainFrame())
      ->extensions.insert(extension.id());
}

bool IsFirefoxActiveTabDocument(content::WebContents& contents,
                                const ExtensionId& extension_id) {
  const ActiveTabDocument* document =
      ActiveTabDocument::GetForCurrentDocument(contents.GetPrimaryMainFrame());
  return document && document->extensions.contains(extension_id);
}

}  // namespace extensions
