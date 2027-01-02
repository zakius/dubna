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
// hyphens don't count, and case and diacritics only on request. It reads open
// shadow trees and the values of form fields too, each as a text of its own:
// no match crosses from one into another. A script can't reach a closed shadow
// tree.
inline constexpr char kFindScript[] = R"js(((action, params) => {
  'use strict';
  const NAME = 'firefox-add-on-find';
  const state = globalThis.firefoxFind ??= {matches: [], sheet: null};
  // The fields whose text createValueRange() addresses, and those that it
  // doesn't take, by their `type`. Not a password's.
  const TEXT_FIELDS = new Set(['textarea', 'text', 'search', 'url', 'tel']);
  const OTHER_FIELDS =
      new Set(['email', 'number', 'button', 'submit', 'reset']);

  // ---- Matching text

  // find_plain_characters.h: by each character, the plain one.
  const plain = new Map();
  for (const line of params.plain?.trim().split('\n') ?? []) {
    const [base, ...others] = line;
    for (const other of others) plain.set(other, base);
  }

  function fold(char) {
    if (/\s/.test(char)) return ' ';
    if (char === '\u00ad') return '';
    if (!params.matchDiacritics) {
      // Back to NFC, as NFD also takes a Korean syllable apart.
      char = char.normalize('NFD').replace(/\p{M}/gu, '').normalize('NFC');
      char = plain.get(char) ?? char;
    }
    return params.caseSensitive ? char : char.toLowerCase();
  }

  const folded = new Map();
  function foldCached(char) {
    let result = folded.get(char);
    if (result === undefined) folded.set(char, result = fold(char));
    return result;
  }

  // The folded text of a document, a shadow tree or a field. Unit i of its text
  // is from offsets[i] of the last of `parts`, {start, order, node, data}, that
  // starts at or before i. '\n' is where no match can cross.
  class FoldedText {
    pieces = [];
    offsets = [];
    parts = [];
    block = null;
    last = '\n';

    // Adds `data`, the text of `node`, which is in `block`. `order` is its
    // place in the page.
    add(node, data, block, order) {
      if (block !== this.block) {
        this.block = block;
        this.addUnit('\n', 0);
        this.last = '\n';
      }
      this.parts.push({start: this.offsets.length, order, node, data});
      let offset = 0;
      for (const char of data) {
        const units = foldCached(char);
        if (units !== ' ' || this.last !== ' ') {
          for (let i = 0; i < units.length; ++i) this.addUnit(units[i], offset);
        }
        if (units) this.last = units;
        offset += char.length;
      }
    }

    addUnit(unit, offset) {
      this.pieces.push(unit);
      this.offsets.push(offset);
    }
  }

  // The visible texts of the page.
  function readPage() {
    const texts = [];
    const trees = new Map();  // The text of the document and each shadow tree.
    let order = 0;

    function newText() {
      const text = new FoldedText();
      texts.push(text);
      return text;
    }
    function textOf(root) {
      let text = trees.get(root);
      if (!text) trees.set(root, text = newText());
      return text;
    }

    // The parent as the page shows it.
    function shownParent(node) {
      return node.assignedSlot ?? node.parentElement ?? node.parentNode?.host;
    }

    const elements = new Map();
    function describe(element) {
      let info = elements.get(element);
      if (!info) {
        const {display, visibility} = getComputedStyle(element);
        const inline = /^(inline|contents|ruby|table-cell$)/.test(display);
        const parent = shownParent(element);
        // `display: contents`, as of a <slot>, has no box of its own.
        const shown = display === 'contents' && parent ?
            describe(parent).shown : element.checkVisibility();
        info = {
          block: inline && parent ? describe(parent).block : element,
          shown,
          visible: shown && visibility === 'visible',
        };
        elements.set(element, info);
      }
      return info;
    }

    function visitChildren(parent, text) {
      for (let node = parent.firstChild; node; node = node.nextSibling) {
        visit(node, text);
      }
    }

    function visit(node, text) {
      if (node.nodeType === Node.TEXT_NODE) {
        const parent = shownParent(node);
        const info = parent && describe(parent);
        if (info?.visible) text.add(node, node.data, info.block, order++);
        return;
      }
      if (node.nodeType !== Node.ELEMENT_NODE) return;
      if (node.localName === 'br') {
        text.block = null;
      } else if (node.shadowRoot) {
        visitChildren(node.shadowRoot, textOf(node.shadowRoot));
      } else if (node instanceof HTMLTextAreaElement ||
                 node instanceof HTMLInputElement) {
        if ((TEXT_FIELDS.has(node.type) || OTHER_FIELDS.has(node.type)) &&
            node.value && describe(node).visible) {
          newText().add(node, node.value, node, order++);
        }
      } else {
        const assigned = node instanceof HTMLSlotElement ?
            node.assignedNodes() : [];
        for (const child of assigned) visit(child, textOf(child.getRootNode()));
        if (!assigned.length) visitChildren(node, text);
      }
    }

    visitChildren(document, textOf(document));
    return texts;
  }

  // The range from offset `from` of the text of `start`, a text node or a
  // field, to `to` of that of `end`. Null in a field without ranges.
  function makeRange(start, from, end, to) {
    if (start.nodeType === Node.ELEMENT_NODE) {
      return TEXT_FIELDS.has(start.type) ? start.createValueRange(from, to) :
                                           null;
    }
    const range = document.createRange();
    range.setStart(start, from);
    range.setEnd(end, to);
    return range;
  }

  function rectsOf(range, field) {
    return Array.from((range ?? field).getClientRects());
  }

  function findIn(folded, query, matches) {
    const text = folded.pieces.join('');
    const {offsets, parts} = folded;
    const inWord = (index) => /[\p{L}\p{N}_]/u.test(text[index] ?? '');
    const partOf = (index, from) => {
      while (from + 1 < parts.length && parts[from + 1].start <= index) ++from;
      return from;
    };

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
      const from = offsets[index];
      // The last character with the accents that follow it.
      const to = offsets[last] + (params.matchDiacritics ?
          /^./su : /^.\p{M}*/su).exec(end.data.slice(offsets[last]))[0].length;
      index = last + 1;
      const range = makeRange(start.node, from, end.node, to);
      // Text that isn't drawn, such as what is inside of a <canvas>.
      if (!rectsOf(range, start.node).length) continue;
      matches.push({
        range, from, to, start: start.node, end: end.node, order: start.order,
        text: start.node.nodeType === Node.TEXT_NODE ?
            range.toString() : start.data.slice(from, to),
      });
    }
  }

  function find(phrase) {
    const query = Array.from(phrase, foldCached).join('').replace(/ +/g, ' ');
    const matches = [];
    if (query) {
      for (const text of readPage()) findIn(text, query, matches);
    }
    // In the order of the page, where a text can have another in its middle.
    return matches.sort((a, b) => a.order - b.order || a.from - b.from);
  }

  // ---- What add-ons get

  function toRangeData(matches) {
    const positions = new Map();  // Of each text node among the document's.
    const walker = document.createTreeWalker(document, NodeFilter.SHOW_TEXT);
    while (walker.nextNode()) positions.set(walker.currentNode, positions.size);
    // As in Firefox, text in a shadow tree or a field is at the last one.
    const last = Math.max(positions.size - 1, 0);
    return matches.map(({text, start, from, end, to}) => ({
      text,
      startTextNodePos: positions.get(start) ?? last,
      startOffset: from,
      endTextNodePos: positions.get(end) ?? last,
      endOffset: to,
    }));
  }

  // The rectangles of the text of `node` between two offsets, one per line, and
  // the text in each.
  function addRects(node, data, from, to, rectList, textList) {
    const rects = rectsOf(makeRange(node, from, node, to), node);
    const texts = rects.map(() => '');
    let line = 0;
    for (let i = from; rects.length && i < to; ++i) {
      const rect = makeRange(node, i, node, i + 1)?.getClientRects()[0];
      while (rect && line + 1 < rects.length &&
             (rect.top >= rects[line].bottom ||
              rect.left >= rects[line].right ||
              rect.right <= rects[line].left)) {
        ++line;
      }
      texts[line] += data[i];
    }
    for (const {top, left, bottom, right} of rects) {
      rectList.push({top, left, bottom, right});
    }
    textList.push(...texts);
  }

  function toRectData({range, text, start, from, end, to}) {
    const rectList = [], textList = [];
    if (start.nodeType === Node.ELEMENT_NODE) {
      addRects(start, start.value, from, to, rectList, textList);
      return {text, rectsAndTexts: {rectList, textList}};
    }
    const walker = document.createTreeWalker(
        range.commonAncestorContainer, NodeFilter.SHOW_TEXT);
    for (let node = start === end ? start : walker.nextNode(); node;
         node = walker.nextNode()) {
      if (!range.intersectsNode(node)) continue;
      addRects(node, node.data, node === start ? from : 0,
               node === end ? to : node.length, rectList, textList);
    }
    return {text, rectsAndTexts: {rectList, textList}};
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
    for (const {range} of matches) {
      if (range) highlight.add(range);
    }
    CSS.highlights.set(NAME, highlight);
  }

  function scrollTo({range, start}) {
    // Scrolls the frames around this one too, which only an element can.
    const element = start.nodeType === Node.ELEMENT_NODE ? start :
        start.parentElement ?? start.getRootNode().host;
    element.scrollIntoView(
        {block: 'center', inline: 'nearest', behavior: 'instant'});
    const {top, bottom} = (range ?? element).getBoundingClientRect();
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
      result.rangeData = toRangeData(state.matches);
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
        scrollTo(matches[0]);
      }
    }
  }
}))js";

}  // namespace extensions

#endif  // CHROME_BROWSER_EXTENSIONS_API_FIND_FIND_SCRIPT_H_
