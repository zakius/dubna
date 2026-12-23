// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

// Firefox add-ons (dubna's webextensions/README.md): setIcon() of Firefox's
// sidebarAction reads its images as an action's setIcon() does.

const getSetIconHandler = require('setIcon').getSetIconHandler;

apiBridge.registerCustomHook(function(bindingsAPI) {
  bindingsAPI.apiFunctions.setHandleRequest(
      'setIcon', getSetIconHandler('sidebarAction.setIcon'));
});
