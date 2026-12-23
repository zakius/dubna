// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

// Firefox add-ons (dubna's webextensions/README.md): the SVG files that a
// Firefox add-on's page gives setIcon() (set_icon.js). Firefox draws an SVG
// icon at any size, so the page draws it here at the size it is for. The
// browser gets the manifest's icons drawn itself (firefox_svg_images.h).

const IsFirefoxAddOn = requireNative('setIcon').IsFirefoxAddOn;

// The width of an action icon at 1x, as ExtensionAction::ActionIconSize().
const ACTION_ICON_SIZE = 16;

// Whether `path` is an SVG file that this module draws.
function drawsSvg(path) {
  return typeof path == 'string' &&
      $String.toLowerCase($String.slice(path, -4)) == '.svg' &&
      IsFirefoxAddOn();
}

// Draws the SVG at `path` in a `size` px square, keeping its aspect ratio,
// and calls `callback` with the ImageData, or `failureCallback` with an
// error message, as set_icon.js loads other images.
function load(path, size, callback, failureCallback) {
  const img = new Image();
  img.onerror = function() {
    const message = 'Could not load action icon \'' + path + '\'.';
    console.error(message);
    failureCallback(message);
  };
  img.onload = function() {
    // An SVG with only a viewBox has its aspect ratio as natural size.
    const scale = size / Math.max(img.naturalWidth, img.naturalHeight, 1);
    const width = img.naturalWidth * scale;
    const height = img.naturalHeight * scale;
    const canvas = document.createElement('canvas');
    canvas.width = size;
    canvas.height = size;
    const context = canvas.getContext('2d');
    context.drawImage(
        img, (size - width) / 2, (size - height) / 2, width, height);
    callback(context.getImageData(0, 0, size, size));
  };
  img.src = path;
}

// Turns setIcon()'s path, when it is one SVG, into the 1x and 2x sizes, which
// load() draws. Chromium would draw it once, at its natural size.
function sizeSvgPath(details) {
  if (drawsSvg(details.path)) {
    const path = details.path;
    details.path = {__proto__: null};
    details.path[ACTION_ICON_SIZE] = path;
    details.path[2 * ACTION_ICON_SIZE] = path;
  }
}

exports.$set('drawsSvg', drawsSvg);
exports.$set('load', load);
exports.$set('sizeSvgPath', sizeSvgPath);
