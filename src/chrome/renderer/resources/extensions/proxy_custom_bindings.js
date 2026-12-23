// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

// Firefox add-ons (dubna's webextensions/README.md): Firefox's
// proxy.onRequest, whose listeners answer with the request's proxy, a list of
// them, null, or a promise of any of these. The browser sends the request's
// ID before Firefox's details (proxy_internal_api.h): this passes the details
// on and reports the listeners' answers in their order, however their
// promises settle, and the errors they rejected with. The browser builds the
// proxy from them as Firefox does.

const proxyInternal = getInternalApi('proxyInternal');

function errorMessage(error) {
  return String(error instanceof Error ? error.message : error);
}

bindingUtil.registerEventArgumentMassager(
    'proxy.onRequest', function(args, dispatch) {
      const requestId = args[0];
      // The answers of the listeners that returned something, in order. A
      // listener that threw is reported as any listener's error is.
      const dispatched = dispatch([args[1]]);
      const answers = dispatched ? dispatched.results : [];
      const reported = [];
      const errors = [];
      let settled = Promise.resolve();
      for (const answer of answers) {
        settled = settled.then(() => answer).then(value => {
          // As in Firefox, undefined is no answer, and null is one.
          if (value !== undefined) {
            reported.push(value);
          }
        }, reason => {
          errors.push(errorMessage(reason));
        });
      }
      settled.then(() => {
        try {
          proxyInternal.reportResult(requestId, reported, errors);
        } catch (refused) {
          // Answers that can't be sent, such as NaN.
          proxyInternal.reportResult(
              requestId, [], [...errors, errorMessage(refused)]);
        }
      });
    });

// proxy.onError's listeners get an Error, as in Firefox.
bindingUtil.registerEventArgumentMassager(
    'proxy.onError', function(args, dispatch) {
      dispatch([new Error(args[0].message)]);
    });

// proxy.settings.set() takes a PAC script at a blob: URL, as in Firefox, where
// add-ons hand over a script they wrote this way. Chromium's network service
// can't load it, so the browser gets the script beside the URL, as
// autoConfigScript (firefox_proxy_transformer.cc). The script is read at once,
// since the add-on may revoke its URL. What the add-on calls meanwhile waits,
// so that its last set() or clear() wins, also when it calls one through
// browser and one through chrome.
let reading = null;

function inOrder(run) {
  return reading ? reading.then(run) : run();
}

function readBlobPacScripts(settings) {
  const nativeSet = settings.set;
  const nativeClear = settings.clear;

  settings.set = function(details, callback) {
    const args = $Array.slice(arguments);
    const url = details && details.value && details.value.autoConfigUrl;
    if (typeof url !== 'string' || $String.indexOf(url, 'blob:') !== 0) {
      return inOrder(() => $Function.apply(nativeSet, settings, args));
    }
    const value = $Object.assign({}, details.value);
    args[0] = $Object.assign({}, details, {value});
    // A URL that is revoked already leaves no script, and so no proxy.
    const script =
        fetch(url).then(response => response.text()).catch(() => '');
    const read = inOrder(() => script).then(text => {
      value.autoConfigScript = text;
    });
    reading = read;
    const done = read.then(() => {
      if (reading === read) {
        reading = null;
      }
      return $Function.apply(nativeSet, settings, args);
    });
    return callback ? undefined : done;
  };

  settings.clear = function() {
    const args = $Array.slice(arguments);
    return inOrder(() => $Function.apply(nativeClear, settings, args));
  };
}

apiBridge.registerCustomHook(function(bindingsAPI) {
  // Chrome extensions have no onRequest, and Chromium's own settings.
  if (bindingsAPI.compiledApi.onRequest) {
    readBlobPacScripts(bindingsAPI.compiledApi.settings);
  }
});

// browser.proxy, where chrome.proxy is another object
// (firefox_browser_object.h).
exports.$set('setUpBrowserProxy', function(proxy) {
  readBlobPacScripts(proxy.settings);
});
