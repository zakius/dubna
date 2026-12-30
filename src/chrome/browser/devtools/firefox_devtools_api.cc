// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#include "chrome/browser/devtools/firefox_devtools_api.h"

#include "chrome/browser/profiles/profile.h"
#include "extensions/browser/extension_registry.h"
#include "extensions/common/extension.h"
#include "extensions/common/extension_set.h"
#include "extensions/common/firefox_add_on.h"
#include "url/gurl.h"

namespace extensions {

namespace {

// Chromium's API is the frontend's ExtensionAPI.ts. A call with a callback
// returns nothing there, and without one a promise.
constexpr char kScript[] = R"js(
;(() => {
  const {inspectedWindow, network, panels} = chrome.devtools;
  if (panels.onThemeChanged) {
    return;
  }

  // Firefox gives a page in its DevTools only what a content script gets of
  // these APIs, and devtools. Null keeps all of an API.
  const apis = {
    __proto__: null,
    devtools: null,
    extension: ['getURL', 'inIncognitoContext', 'lastError'],
    i18n: null,
    menus: ['getTargetElement'],
    runtime: ['connect', 'getDocumentId', 'getFrameId', 'getManifest', 'getURL',
              'getVersion', 'id', 'lastError', 'onConnect', 'onMessage',
              'sendMessage'],
    storage: null,
    test: null,
  };
  // In a Manifest V2 add-on the two have objects of their own.
  for (const root of [globalThis.browser ?? chrome, chrome]) {
    for (const name of Object.getOwnPropertyNames(root)) {
      const members = apis[name];
      if (members === undefined) {
        delete root[name];
      } else if (members) {
        for (const member of Object.getOwnPropertyNames(root[name])) {
          if (!members.includes(member)) {
            delete root[name][member];
          }
        }
      }
    }
  }

  // What only Chromium has of devtools: add-ons tell Chrome from Firefox by it.
  // ExtensionAPI.ts has some members on the object and some on its prototypes,
  // which are this page's own.
  const hide = (object, ...members) => {
    for (let owner = object; owner !== Object.prototype;
         owner = Object.getPrototypeOf(owner)) {
      for (const member of members) {
        delete owner[member];
      }
    }
    return object;
  };
  hide(chrome.devtools, 'languageServices', 'performance', 'recorder');
  hide(inspectedWindow, 'getResources', 'onResourceAdded',
       'onResourceContentCommitted');
  hide(panels, 'SearchAction', 'openResource', 'setOpenResourceHandler');
  hide(panels.sources, 'createSidebarPane', 'onSelectionChanged');

  // `method` with `adapt` applied to what its callback or promise gets.
  const adaptResult = (method, adapt) => (...args) => {
    if (typeof args.at(-1) !== 'function') {
      return method(...args).then(adapt);
    }
    const callback = args.pop();
    method(...args, result => callback(adapt(result)));
  };

  // Firefox's promise is of both of the callback's arguments, also when the
  // code throws. Chromium's is of the value alone, and rejects. A value with a
  // cycle, such as `window`, gets Firefox's error.
  const evaluate = inspectedWindow.eval;
  inspectedWindow.eval = (...args) => {
    const evaluateWith = callback => evaluate(...args, (value, exception) => {
      if (exception?.details?.[0] === 'Object reference chain is too long') {
        exception.details[0] = 'TypeError: cyclic object value';
      }
      callback(value, exception);
    });
    if (typeof args.at(-1) === 'function') {
      evaluateWith(args.pop());
      return;
    }
    return new Promise(resolve => {
      evaluateWith((value, exception) => resolve([value, exception]));
    });
  };

  // Firefox gives a response's MIME type with its content, where Chromium
  // gives the content's encoding. As in Firefox, text has its charset.
  const mimeType = ({response}) => {
    const type = response.content.mimeType;
    const header = response.headers.find(
        ({name}) => name.toLowerCase() === 'content-type');
    const charset = header?.value.match(/;\s*charset=([^;]+)/i)?.[1];
    return type.startsWith('text/') && charset ?
        `${type}; charset=${charset}` : type;
  };
  const adaptRequest = request => {
    const getContent = request.getContent;
    // Not enumerable, so that a copy of the request to another page works.
    Object.defineProperty(request, 'getContent', {
      value: async callback => {
        if (callback) {
          getContent(content => callback(content, mimeType(request)));
          return;
        }
        const {content} = await getContent().catch(() => {
          throw new Error('Response no longer available');
        });
        return [content, mimeType(request)];
      },
    });
  };
  const {onRequestFinished} = network;
  const addRequestListener = onRequestFinished.addListener;
  onRequestFinished.addListener = listener => {
    // Every listener gets the same object, so the first one adapts it.
    addRequestListener(adaptRequest);
    onRequestFinished.addListener = addRequestListener;
    addRequestListener(listener);
  };

  // A path is relative to the page that gives it, as in Firefox. Chromium
  // takes one from the add-on's root.
  const pathFromRoot = (path, error, relativeOnly = false) => {
    if (relativeOnly && (path.startsWith("//") || URL.canParse(path))) {
      throw new Error(error);
    }
    const url = URL.parse(path, location.href);
    if (url?.origin !== location.origin) {
      throw new Error(error);
    }
    return url.pathname + url.search + url.hash;
  };
  const create = adaptResult(panels.create, panel => panel &&
      hide(panel, 'createStatusBarButton', 'onSearch', 'show'));
  panels.create = (title, iconPath, pagePath, ...callback) => {
    const typeError = (name, error) => `Type error for parameter ${name} (${
        error}) for devtools.panels.create.`;
    if (iconPath) {
      iconPath = pathFromRoot(iconPath, typeError('iconPath',
          'Value must either: be one of [""], or match the format ' +
          '"strictRelativeUrl"'), true);
    }
    pagePath = pathFromRoot(pagePath, typeError('pagePath',
        `Error processing pagePath: String "${
            pagePath}" must be a relative URL`), true);
    return create(title, iconPath, pagePath, ...callback);
  };
  const adaptSidebar = sidebar => {
    const setPage = sidebar.setPage;
    sidebar.setPage = path => setPage(pathFromRoot(
        path, `Invalid sidebar URL: ${path} is not a valid extension URL`));
    return hide(sidebar, 'setHeight');
  };
  const {elements} = panels;
  elements.createSidebarPane =
      adaptResult(elements.createSidebarPane, adaptSidebar);

  // Chromium's name for the light theme is "default". It has a handler where
  // Firefox has an event, and keeps themeName current only while there is one.
  const firefoxTheme = name => name === 'dark' ? 'dark' : 'light';
  let theme = panels.themeName;
  Object.defineProperty(panels, 'themeName', {
    get: () => firefoxTheme(theme),
    set: name => {
      theme = name;
    },
    enumerable: true,
  });
  const themeListeners = new Set();
  panels.setThemeChangeHandler(name => {
    for (const listener of themeListeners) {
      listener(firefoxTheme(name));
    }
  });
  hide(panels, 'setThemeChangeHandler');
  panels.onThemeChanged = {
    addListener: listener => {
      themeListeners.add(listener);
    },
    removeListener: listener => {
      themeListeners.delete(listener);
    },
    hasListener: listener => themeListeners.has(listener),
  };
})();
)js";

}  // namespace

std::string_view FirefoxDevToolsApiScript(Profile* profile, const GURL& url) {
  const Extension* extension =
      ExtensionRegistry::Get(profile->GetOriginalProfile())
          ->enabled_extensions()
          .GetExtensionOrAppByURL(url);
  return extension && IsFirefoxAddOn(*extension) ? kScript : std::string_view();
}

}  // namespace extensions
