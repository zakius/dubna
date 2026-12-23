// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#ifndef CHROME_COMMON_FIREFOX_PEER_CONNECTION_H_
#define CHROME_COMMON_FIREFOX_PEER_CONNECTION_H_

// Firefox add-ons (dubna's webextensions/README.md): the profile pref of
// Firefox's privacy.network.peerConnectionEnabled, true by default. Only an
// add-on turns it off (firefox_browser_settings.h). RendererUpdater gives it to
// the renderers, where FirefoxPeerConnection takes RTCPeerConnection away.
inline constexpr char kFirefoxPeerConnectionEnabled[] =
    "firefox_add_ons.privacy.peer_connection_enabled";

#endif  // CHROME_COMMON_FIREFOX_PEER_CONNECTION_H_
