// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#ifndef CHROME_BROWSER_EXTENSIONS_API_FIND_FIND_SCRIPT_H_
#define CHROME_BROWSER_EXTENSIONS_API_FIND_FIND_SCRIPT_H_

namespace extensions {

// Runs in each document of the tab, in an isolated world, as
// (kFindScript)(action, params). The matches of the last "find" stay in that
// world for "highlight". Chromium's own find in page gives no positions in the
// document, which this API is for.
//
// It matches text as Firefox's nsFind.cpp does: a block element or <br> ends
// the text, inline elements don't, a run of white space is one space, soft
// hyphens don't count, and case and diacritics only on request.
inline constexpr char kFindScript[] = R"js(((action, params) => {
  'use strict';
  const NAME = 'firefox-add-on-find';
  const state = globalThis.firefoxFind ??= {matches: [], sheet: null};

  // ---- Matching text

  function fold(char) {
    if (/\s/.test(char)) return ' ';
    if (char === '\u00ad') return '';
    if (!params.matchDiacritics) {
      // Back to NFC, as NFD also takes a Korean syllable apart.
      char = char.normalize('NFD').replace(/\p{M}/gu, '').normalize('NFC');
    }
    return params.caseSensitive ? char : char.toLowerCase();
  }

  const folded = new Map();
  function foldCached(char) {
    let result = folded.get(char);
    if (result === undefined) folded.set(char, result = fold(char));
    return result;
  }

  // The document's visible text, folded. Unit i of `text` is from offsets[i] of
  // the node of the last of `parts` that starts at or before i. '\n' is where
  // no match can cross.
  function readDocument() {
    const elements = new Map();
    function describe(element) {
      let info = elements.get(element);
      if (!info) {
        const inline = /^(inline|contents|ruby|table-cell$)/.test(
            getComputedStyle(element).display);
        info = {
          block: inline && element.parentElement ?
              describe(element.parentElement).block : element,
          visible: element.checkVisibility({visibilityProperty: true}),
        };
        elements.set(element, info);
      }
      return info;
    }

    const pieces = [], offsets = [], parts = [];
    function add(unit, offset) {
      pieces.push(unit);
      offsets.push(offset);
    }
    let block = null;
    let last = '\n';
    let position = -1;  // Of the text node among the document's.
    const walker = document.createTreeWalker(
        document, NodeFilter.SHOW_TEXT | NodeFilter.SHOW_ELEMENT);
    while (walker.nextNode()) {
      const node = walker.currentNode;
      if (node.nodeType !== Node.TEXT_NODE) {
        if (node.localName === 'br') block = null;
        continue;
      }
      ++position;
      if (!node.parentElement) continue;
      const info = describe(node.parentElement);
      if (!info.visible) continue;
      if (info.block !== block) {
        block = info.block;
        add('\n', 0);
        last = '\n';
      }
      parts.push({start: offsets.length, node, position});
      let offset = 0;
      for (const char of node.data) {
        const units = foldCached(char);
        if (units !== ' ' || last !== ' ') {
          for (let i = 0; i < units.length; ++i) add(units[i], offset);
        }
        if (units) last = units;
        offset += char.length;
      }
    }
    return {text: pieces.join(''), offsets, parts};
  }

  function find(phrase) {
    const query = Array.from(phrase, foldCached).join('').replace(/ +/g, ' ');
    if (!query) return [];
    const {text, offsets, parts} = readDocument();
    const inWord = (index) => /[\p{L}\p{N}_]/u.test(text[index] ?? '');
    const partOf = (index, from) => {
      while (from + 1 < parts.length && parts[from + 1].start <= index) ++from;
      return from;
    };

    const matches = [];
    let part = 0;
    let index = 0;
    while ((index = text.indexOf(query, index)) !== -1) {
      const last = index + query.length - 1;
      if (params.entireWord && (inWord(index - 1) && inWord(index) ||
                                inWord(last) && inWord(last + 1))) {
        ++index;
        continue;
      }
      part = partOf(index, part);
      const start = parts[part];
      const end = parts[partOf(last, part)];
      const endText = end.node.data.slice(offsets[last]);
      const range = document.createRange();
      range.setStart(start.node, offsets[index]);
      // The last character with the accents that follow it.
      range.setEnd(end.node, offsets[last] + (params.matchDiacritics ?
          /^./su : /^.\p{M}*/su).exec(endText)[0].length);
      index = last + 1;
      // Text that isn't drawn, such as what is inside of a <canvas>.
      if (!range.getClientRects().length) continue;
      matches.push({range, start: start.position, end: end.position});
    }
    return matches;
  }

  // ---- What add-ons get

  function toRangeData({range, start, end}) {
    return {
      text: range.toString(),
      startTextNodePos: start,
      startOffset: range.startOffset,
      endTextNodePos: end,
      endOffset: range.endOffset,
    };
  }

  // The rectangles of a match, one per line and text node, and the text in each.
  function toRectData({range}) {
    const rectList = [], textList = [];
    const walker = document.createTreeWalker(
        range.commonAncestorContainer, NodeFilter.SHOW_TEXT);
    const single = range.commonAncestorContainer.nodeType === Node.TEXT_NODE;
    for (let node = single ? walker.root : walker.nextNode(); node;
         node = walker.nextNode()) {
      if (!range.intersectsNode(node)) continue;
      const part = document.createRange();
      part.selectNodeContents(node);
      if (node === range.startContainer) {
        part.setStart(node, range.startOffset);
      }
      if (node === range.endContainer) part.setEnd(node, range.endOffset);
      const rects = Array.from(part.getClientRects());
      const texts = rects.map(() => '');
      let line = 0;
      for (let i = part.startOffset; rects.length && i < part.endOffset; ++i) {
        const unit = document.createRange();
        unit.setStart(node, i);
        unit.setEnd(node, i + 1);
        const rect = unit.getClientRects()[0];
        while (rect && line + 1 < rects.length &&
               (rect.top >= rects[line].bottom ||
                rect.left >= rects[line].right ||
                rect.right <= rects[line].left)) {
          ++line;
        }
        texts[line] += node.data[i];
      }
      for (const {top, left, bottom, right} of rects) {
        rectList.push({top, left, bottom, right});
      }
      textList.push(...texts);
    }
    return {text: range.toString(), rectsAndTexts: {rectList, textList}};
  }

  // Where the document of each of window.frames starts in this one.
  function frameOffsets() {
    const owners = new Map();
    for (const element of document.querySelectorAll('iframe, frame, object')) {
      owners.set(element.contentWindow, element);
    }
    return Array.from({length: window.length}, (_, i) => {
      const element = owners.get(window[i]);
      if (!element) return {x: 0, y: 0};
      const rect = element.getBoundingClientRect();
      const style = getComputedStyle(element);
      return {
        x: rect.left + element.clientLeft + parseFloat(style.paddingLeft),
        y: rect.top + element.clientTop + parseFloat(style.paddingTop),
      };
    });
  }

  // ---- Highlighting

  function clear() {
    CSS.highlights.delete(NAME);
    document.adoptedStyleSheets =
        document.adoptedStyleSheets.filter((sheet) => sheet !== state.sheet);
  }

  function highlight(matches) {
    if (!state.sheet) {
      state.sheet = new CSSStyleSheet();
      // Firefox's colors for "Highlight All".
      state.sheet.replaceSync(
          `::highlight(${NAME}) {background-color: #ef0fff; color: #fff}`);
    }
    document.adoptedStyleSheets.push(state.sheet);
    const highlight = new Highlight();
    highlight.priority = 0x7fffffff;
    for (const {range} of matches) highlight.add(range);
    CSS.highlights.set(NAME, highlight);
  }

  function scrollTo(range) {
    // Scrolls the frames around this one too, which only an element can.
    range.startContainer.parentElement.scrollIntoView(
        {block: 'center', inline: 'nearest', behavior: 'instant'});
    const {top, bottom} = range.getBoundingClientRect();
    // The element can be longer than the window.
    if (top < 0 || bottom > innerHeight) {
      scrollBy({top: (top + bottom - innerHeight) / 2, behavior: 'instant'});
    }
  }

  // ----

  if (action === 'find') {
    state.matches = find(params.queryphrase);
    const result = {count: state.matches.length};
    if (params.includeRangeData) {
      result.rangeData = state.matches.map(toRangeData);
    }
    if (params.includeRectData) {
      result.rectData = state.matches.map(toRectData);
      result.scroll = {x: scrollX, y: scrollY};
      result.frames = frameOffsets();
    }
    return result;
  }

  clear();
  if (action === 'highlight') {
    const matches = params.rangeIndex === undefined ?
        state.matches : state.matches.slice(params.rangeIndex).slice(0, 1);
    if (matches.length) {
      highlight(matches);
      if (params.rangeIndex !== undefined && !params.noScroll) {
        scrollTo(matches[0].range);
      }
    }
  }
}))js";

}  // namespace extensions

#endif  // CHROME_BROWSER_EXTENSIONS_API_FIND_FIND_SCRIPT_H_
