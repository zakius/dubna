// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#include <utility>

#include "base/memory/scoped_refptr.h"
#include "base/strings/string_number_conversions.h"
#include "base/strings/utf_string_conversions.h"
#include "chrome/browser/extensions/api/history/history_api.h"
#include "chrome/common/extensions/api/history.h"
#include "components/history/core/browser/history_types.h"
#include "extensions/browser/event_router.h"

// Firefox add-ons (dubna's webextensions/README.md): history.onTitleChanged,
// which Chromium's history API lacks. Only Firefox add-ons can listen to it
// (history.json).
namespace extensions {

// The history service calls this for a new title, which is each page's first
// one too, as in Firefox. It also does so for a page that keeps some of its
// visits when others are deleted; the event then repeats the title.
void HistoryEventRouter::OnURLsModified(
    history::HistoryService* history_service,
    const history::URLRows& changed_urls) {
  for (const history::URLRow& row : changed_urls) {
    api::history::OnTitleChanged::Changed changed;
    changed.id = base::NumberToString(row.id());
    changed.url = row.url().spec();
    changed.title = base::UTF16ToUTF8(row.title());
    DispatchEvent(profile_, events::FOR_TEST,
                  api::history::OnTitleChanged::kEventName,
                  base::MakeRefCounted<EventArgs>(
                      api::history::OnTitleChanged::Create(changed)));
  }
}

}  // namespace extensions
