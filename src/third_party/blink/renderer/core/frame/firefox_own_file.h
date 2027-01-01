// Copyright 2027 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#ifndef THIRD_PARTY_BLINK_RENDERER_CORE_FRAME_FIREFOX_OWN_FILE_H_
#define THIRD_PARTY_BLINK_RENDERER_CORE_FRAME_FIREFOX_OWN_FILE_H_

#include "base/memory/scoped_refptr.h"
#include "third_party/blink/renderer/core/core_export.h"

namespace blink {

class DOMWrapperWorld;
class ExecutionContext;
class KURL;
class SecurityOrigin;

// Whether `world` is that of a Firefox add-on's content scripts in `context`.
CORE_EXPORT bool IsFirefoxContentScript(const ExecutionContext& context,
                                        const DOMWrapperWorld* world);

// Whether `url` is the file that `context` shows, and a Firefox add-on's
// content script asks for it, in `world` or through `content`
// (firefox_content_object.h). Chromium lets a file: page fetch no file at all.
// In Firefox it may fetch itself, and so may a content script in it. The page's
// own scripts keep Chromium's rule.
CORE_EXPORT bool IsFirefoxOwnFile(const ExecutionContext& context,
                                  const DOMWrapperWorld* world,
                                  const KURL& url);

// The origin that a request for `url` comes from: `origin`, except for
// IsFirefoxOwnFile(). A file: page's origin has access to no file, not even to
// its own, so such a request gets the file's.
CORE_EXPORT scoped_refptr<const SecurityOrigin> FirefoxRequestOrigin(
    const ExecutionContext& context,
    const DOMWrapperWorld* world,
    const KURL& url,
    scoped_refptr<const SecurityOrigin> origin);

}  // namespace blink

#endif  // THIRD_PARTY_BLINK_RENDERER_CORE_FRAME_FIREFOX_OWN_FILE_H_
