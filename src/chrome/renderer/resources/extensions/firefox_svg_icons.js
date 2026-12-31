// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

// Firefox add-ons (dubna's webextensions/README.md): the image files that a
// Firefox add-on's page gives setIcon() (set_icon.js). Firefox draws an SVG
// icon at any size, so the page draws it here at the size it is for. The
// browser gets the manifest's icons drawn itself (firefox_svg_images.h).
//
// Also Firefox's choice among the sizes that an add-on names: Firefox goes by
// the size that the add-on gives an image, Chromium by the image's own.

const IsFirefoxAddOn = requireNative('setIcon').IsFirefoxAddOn;

// The width of an action icon at 1x, as ExtensionAction::ActionIconSize().
const ACTION_ICON_SIZE = 16;

// The widest icon that the browser takes (kActionIconMaxSize in icon_util.cc).
const MAX_ICON_SIZE = 10 * ACTION_ICON_SIZE;

// Whether `path` is an SVG file that this module draws.
function drawsSvg(path) {
  return typeof path == 'string' &&
      $String.toLowerCase($String.slice(path, -4)) == '.svg' &&
      IsFirefoxAddOn();
}

// The ImageData of `source`, `naturalWidth` by `naturalHeight` px, drawn in a
// `size` px square, keeping its aspect ratio.
function draw(source, naturalWidth, naturalHeight, size) {
  const scale = size / Math.max(naturalWidth, naturalHeight, 1);
  const width = naturalWidth * scale;
  const height = naturalHeight * scale;
  const canvas = document.createElement('canvas');
  canvas.width = size;
  canvas.height = size;
  const context = canvas.getContext('2d');
  context.imageSmoothingQuality = 'high';
  context.drawImage(
      source, (size - width) / 2, (size - height) / 2, width, height);
  return context.getImageData(0, 0, size, size);
}

// Draws the image at `path` in a `size` px square, or without a `size` in one
// that fits the image, and calls `callback` with the ImageData, or
// `failureCallback` with an error message, as set_icon.js loads other images.
// The page may show another site's image but not read its pixels: `callback`
// then gets the <img>, which SetIconCommon() reads itself
// (firefox_icon_image.h).
function load(path, size, callback, failureCallback) {
  const img = new Image();
  img.onerror = function() {
    const message = 'Could not load action icon \'' + path + '\'.';
    console.error(message);
    failureCallback(message);
  };
  img.onload = function() {
    // An SVG with only a viewBox has its aspect ratio as natural size.
    const width = img.naturalWidth;
    const height = img.naturalHeight;
    let icon;
    try {
      icon = draw(img, width, height,
                  size || Math.min(Math.max(width, height), MAX_ICON_SIZE));
    } catch {
      icon = img;
    }
    try {
      callback(icon);
    } catch (error) {
      // SetIconCommon() throws for an <img> that it can't read.
      failureCallback(error.message);
    }
  };
  img.src = path;
}

// Which of `icons`, {size: icon}, Firefox shows at `size` px
// (IconDetails.getPreferredIcon()): that size, twice it, the next larger one,
// or the largest. An object's numeric keys come in ascending order.
function preferredIcon(icons, size) {
  if (size in icons) {
    return icons[size];
  }
  if (2 * size in icons) {
    return icons[2 * size];
  }
  let last;
  for (const key in icons) {
    last = icons[key];
    if (+key > size) {
      break;
    }
  }
  return last;
}

// Firefox's choice among `icons` at 1x, 2x and 3x, as {size: icon}.
function preferredIcons(icons) {
  const chosen = {__proto__: null};
  for (let scale = 1; scale <= 3; ++scale) {
    const size = scale * ACTION_ICON_SIZE;
    chosen[size] = preferredIcon(icons, size);
  }
  return chosen;
}

// Whether a Firefox add-on gives setIcon() several sizes to choose from.
function hasSizes(icons) {
  return IsFirefoxAddOn() && typeof icons == 'object' &&
      Object.keys(icons).length > 1;
}

// IconDetails._normalize combines both maps before picking a size. A path
// wins a tie. Return true when set_icon.js still has files to load into the
// result alongside the pixels we draw here.
function sizeImageData(details) {
  if (!IsFirefoxAddOn() || (!details.path && !hasSizes(details.imageData))) {
    return false;
  }
  // An empty path is none: the pixels stand in for it, as set_icon.js has it.
  const paths = details.path && typeof details.path == 'string' ?
      {19: details.path} : details.path;
  const chosen = preferredIcons({__proto__: null, ...details.imageData, ...paths});
  details.imageData = {__proto__: null};
  const files = {__proto__: null};
  for (const size in chosen) {
    const imageData = chosen[size];
    if (typeof imageData == 'string') {
      files[size] = imageData;
      continue;
    }
    const canvas = document.createElement('canvas');
    canvas.width = imageData.width;
    canvas.height = imageData.height;
    canvas.getContext('2d').putImageData(imageData, 0, 0);
    details.imageData[size] =
        draw(canvas, imageData.width, imageData.height, +size);
  }
  if (Object.keys(files).length) {
    details.path = files;
    return true;
  }
  delete details.path;
  return false;
}

// Firefox's choice among the sizes of setIcon()'s path. Returns whether there
// were several, and load() draws each at the size it is for.
function sizePaths(details) {
  if (!hasSizes(details.path)) {
    return false;
  }
  details.path = preferredIcons(details.path);
  return true;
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
exports.$set('sizeImageData', sizeImageData);
exports.$set('sizePaths', sizePaths);
exports.$set('sizeSvgPath', sizeSvgPath);
