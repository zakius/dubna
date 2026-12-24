// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

// Firefox add-ons (dubna's webextensions/README.md): what a listener of
// Firefox's webRequest may ask for and answer, in terms of Chromium's.
// web_request_event.js calls these for a Firefox add-on's listeners alone.

const natives = requireNative('web_request_natives');

// web_request.json's ResourceType.
const kChromiumTypes = [
  'main_frame', 'sub_frame', 'stylesheet', 'script', 'image', 'font', 'object',
  'xmlhttprequest', 'ping', 'csp_report', 'media', 'websocket', 'webbundle',
  'other'
];
// Firefox's other types. Chromium has the first two under another name, and no
// request of those with null. The browser takes 'webbundle', which Firefox
// lacks, for 'json' in a Firefox add-on's filter (firefox_request_details.h).
const kFirefoxTypes = {
  __proto__: null,
  beacon: 'ping',
  imageset: 'image',
  json: 'webbundle',
  speculative: null,
  web_manifest: null,
  xml_dtd: null,
  xslt: null,
};

function convertTypes(types) {
  const result = [];
  for (let i = 0; i < types.length; ++i) {
    const type = types[i];
    if ($Array.indexOf(kChromiumTypes, type) >= 0) {
      $Array.push(result, type);
    } else if (typeof type === 'string' && type in kFirefoxTypes) {
      if (kFirefoxTypes[type]) {
        $Array.push(result, kFirefoxTypes[type]);
      }
    } else {
      console.warn(
          `Warning processing types: Error processing types.${i}: ` +
          `Invalid enumeration value ${$JSON.stringify(type)}`);
    }
  }
  // An empty list would match every request. matchesFilter() leaves out the
  // 'json' ones of this type.
  return result.length ? result : ['webbundle'];
}

// Returns the type that convertTypes() has for the `type` of an event.
function convertType(type) {
  return type === 'json' ? 'webbundle' : type;
}

// Returns the `filter` to register with Chromium, without what
// matchesFilter() checks. One that isn't valid is left to Chromium's checks.
function convertFilter(filter) {
  if (!filter || typeof filter !== 'object') {
    return filter;
  }
  const result = $Object.assign({}, filter);
  if (typeof result.incognito === 'boolean') {
    delete result.incognito;
  }
  if ($Array.isArray(result.types) && result.types.length) {
    result.types = convertTypes(result.types);
  }
  return result;
}

// Whether an event that Chromium's filter let through matches the add-on's
// own `filter`. Chromium takes the ID -1 for no filter; in Firefox it is that
// of requests outside a tab or window.
function matchesFilter(filter, details, windowId) {
  return (typeof filter.incognito !== 'boolean' ||
          filter.incognito === details.incognito) &&
      (filter.tabId !== -1 || details.tabId === -1) &&
      (filter.windowId !== -1 || windowId === -1) &&
      (details.type !== 'json' || !filter.types || !filter.types.length ||
       $Array.indexOf(filter.types, 'json') >= 0);
}

// Returns the `extraInfo` to register with Chromium, which hides Cookie,
// Referer, Set-Cookie and a few other headers from listeners without
// extraHeaders. Throws Firefox's errors for a listener that may not block.
function convertExtraInfo(eventName, extraInfo) {
  if (!$Array.isArray(extraInfo)) {
    return extraInfo;
  }
  const has = option => $Array.indexOf(extraInfo, option) >= 0;
  if (has('blocking') && has('asyncBlocking')) {
    throw new Error(
        '\'blocking\' and \'asyncBlocking\' are mutually exclusive');
  }
  if ((has('blocking') || has('asyncBlocking')) &&
      natives.LacksFirefoxBlockingPermission(eventName)) {
    throw new Error(
        eventName === 'webRequest.onAuthRequired' ?
            'Using webRequest.onAuthRequired.addListener with the blocking ' +
                'option requires either the \'webRequestBlocking\' or ' +
                '\'webRequestAuthProvider\' permission.' :
            'Using webRequest.addListener with the blocking option requires ' +
                'the \'webRequestBlocking\' permission.');
  }
  if ((has('requestHeaders') || has('responseHeaders')) &&
      !has('extraHeaders')) {
    return $Array.concat(extraInfo, ['extraHeaders']);
  }
  return extraInfo;
}

// Returns the `response` of `eventName`'s blocking listener for the request to
// `url` with Firefox's upgradeToSecure as the redirect it stands for. Only
// onBeforeRequest takes it; cancel and a redirectUrl win over it.
function convertResponse(eventName, response, url) {
  if (!response || typeof response !== 'object' ||
      response.upgradeToSecure === undefined) {
    return response;
  }
  const result = $Object.assign({}, response);
  delete result.upgradeToSecure;
  if (eventName === 'webRequest.onBeforeRequest' &&
      response.upgradeToSecure && !result.cancel && !result.redirectUrl &&
      $String.indexOf(url, 'http:') === 0) {
    result.redirectUrl = 'https:' + $String.slice(url, 'http:'.length);
  }
  return result;
}

exports.$set('convertExtraInfo', convertExtraInfo);
exports.$set('convertFilter', convertFilter);
exports.$set('convertResponse', convertResponse);
exports.$set('convertType', convertType);
exports.$set('matchesFilter', matchesFilter);
