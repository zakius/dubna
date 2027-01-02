// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#include "third_party/blink/renderer/platform/weborigin/firefox_add_ons.h"

#include "base/no_destructor.h"
#include "base/synchronization/lock.h"
#include "third_party/blink/renderer/platform/weborigin/kurl.h"
#include "third_party/blink/renderer/platform/weborigin/security_origin.h"
#include "third_party/blink/renderer/platform/wtf/hash_set.h"
#include "third_party/blink/renderer/platform/wtf/text/string_hash.h"
#include "url/firefox_url.h"
#include "url/gurl.h"

namespace blink {
namespace {

struct AddOns {
  base::Lock lock;
  HashSet<String> ids GUARDED_BY(lock);
  // Those whose content scripts load any file of the add-on.
  HashSet<String> load_own_files GUARDED_BY(lock);
};

AddOns& GetAddOns() {
  static base::NoDestructor<AddOns> add_ons;
  return *add_ons;
}

}  // namespace

void RememberFirefoxAddOn(const String& id,
                          bool content_scripts_load_own_files) {
  AddOns& add_ons = GetAddOns();
  base::AutoLock lock(add_ons.lock);
  add_ons.ids.insert(id);
  // An update can change it.
  if (content_scripts_load_own_files) {
    add_ons.load_own_files.insert(id);
  } else {
    add_ons.load_own_files.erase(id);
  }
}

bool IsFirefoxAddOn(const String& id) {
  AddOns& add_ons = GetAddOns();
  base::AutoLock lock(add_ons.lock);
  return add_ons.ids.Contains(id);
}

bool IsFirefoxAddOnOrigin(const SecurityOrigin& origin) {
  return origin.Protocol() == "chrome-extension" &&
         IsFirefoxAddOn(origin.Host());
}

bool IsFirefoxStyleSheetFile(const KURL& url, const SecurityOrigin* world) {
  return world && IsFirefoxAddOnOrigin(*world) &&
         world->IsSameOriginWith(
             SecurityOrigin::Create(ResolveFirefoxURL(url)).get());
}

bool IsFirefoxContentScriptFile(const KURL& url, const SecurityOrigin* world) {
  if (!IsFirefoxStyleSheetFile(url, world)) {
    return false;
  }
  AddOns& add_ons = GetAddOns();
  base::AutoLock lock(add_ons.lock);
  return add_ons.load_own_files.Contains(world->Host());
}

KURL ResolveFirefoxURL(const KURL& url) {
  return url.ProtocolIs(url::kFirefoxAddOnScheme)
             ? KURL(url::ResolveFirefoxURL(GURL(url)))
             : url;
}

KURL ResolveFirefoxURL(const KURL& url, const SecurityOrigin& client) {
  // A sandboxed page of an extension is its own page too.
  const SecurityOrigin* page = client.GetOriginOrPrecursorOriginIfOpaque();
  if (page->Protocol() == "chrome-extension" && !IsFirefoxAddOn(page->Host())) {
    return url;
  }
  return ResolveFirefoxURL(url);
}

}  // namespace blink
