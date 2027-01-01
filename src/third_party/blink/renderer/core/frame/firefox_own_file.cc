// Copyright 2027 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#include "third_party/blink/renderer/core/frame/firefox_own_file.h"

#include <utility>

#include "third_party/blink/renderer/core/execution_context/execution_context.h"
#include "third_party/blink/renderer/core/frame/firefox_content_object.h"
#include "third_party/blink/renderer/platform/bindings/dom_wrapper_world.h"
#include "third_party/blink/renderer/platform/weborigin/firefox_add_ons.h"
#include "third_party/blink/renderer/platform/weborigin/kurl.h"
#include "third_party/blink/renderer/platform/weborigin/security_origin.h"

namespace blink {
namespace {

bool IsFirefoxContentScript(const ExecutionContext& context,
                            const DOMWrapperWorld* world) {
  if (!world || !world->IsIsolatedWorld()) {
    return false;
  }
  scoped_refptr<const SecurityOrigin> add_on =
      world->IsolatedWorldSecurityOrigin(context.GetAgentClusterID());
  return add_on && add_on->Protocol() == "chrome-extension" &&
         IsFirefoxAddOn(add_on->Host());
}

}  // namespace

bool IsFirefoxOwnFile(const ExecutionContext& context,
                      const DOMWrapperWorld* world,
                      const KURL& url) {
  // A sandboxed file's origin is opaque: it isn't even its own.
  return url.IsLocalFile() && context.IsWindow() &&
         context.GetSecurityOrigin()->IsLocal() &&
         EqualIgnoringFragmentIdentifier(url, context.Url()) &&
         (IsFirefoxPageRequest() || IsFirefoxContentScript(context, world));
}

scoped_refptr<const SecurityOrigin> FirefoxRequestOrigin(
    const ExecutionContext& context,
    const DOMWrapperWorld* world,
    const KURL& url,
    scoped_refptr<const SecurityOrigin> origin) {
  return IsFirefoxOwnFile(context, world, url) ? SecurityOrigin::Create(url)
                                               : std::move(origin);
}

}  // namespace blink
