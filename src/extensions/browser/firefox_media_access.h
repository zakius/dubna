// Copyright 2027 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#ifndef EXTENSIONS_BROWSER_FIREFOX_MEDIA_ACCESS_H_
#define EXTENSIONS_BROWSER_FIREFOX_MEDIA_ACCESS_H_

namespace content {
struct MediaStreamRequest;
}  // namespace content

namespace extensions {

class ExtensionHost;

// Whether getUserMedia() is refused without a prompt in the page of `host`, as
// in Firefox (WebRTCParent.sys.mjs):
//
// - in a Firefox add-on's background page, whatever the user has granted, since
//   nobody would see that it records;
// - in its popup, unless the user has already allowed the camera or microphone
//   for the add-on, in one of its tabs for example. Chromium can't show a prompt
//   there either, but says that the user dismissed it;
// - in a web page that its popup or sidebar shows (firefox_web_page_host.h).
bool RefusesFirefoxMediaRequest(ExtensionHost& host,
                                const content::MediaStreamRequest& request);

}  // namespace extensions

#endif  // EXTENSIONS_BROWSER_FIREFOX_MEDIA_ACCESS_H_
