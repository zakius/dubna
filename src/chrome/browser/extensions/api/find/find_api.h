// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#ifndef CHROME_BROWSER_EXTENSIONS_API_FIND_FIND_API_H_
#define CHROME_BROWSER_EXTENSIONS_API_FIND_FIND_API_H_

#include <string>
#include <utility>
#include <vector>

#include "base/values.h"
#include "content/public/browser/weak_document_ptr.h"
#include "extensions/browser/extension_function.h"

namespace extensions {

// Firefox add-ons (dubna's webextensions/README.md): Firefox's find API, which
// finds text in a tab, tells the add-on where it is, and highlights it. As in
// Firefox, it needs no host permission: the find permission has a warning.

// A frame that is searched, and where its offset comes from.
struct FirefoxFindFrame {
  content::WeakDocumentPtr document;
  // The parent's place in the list, or -1, and the frame's among its children.
  int parent = -1;
  int child_index = 0;
  // Whether the add-on may search the frame. If not, its children still count.
  bool allowed = false;
};

class FindFindFunction : public ExtensionFunction {
 public:
  DECLARE_EXTENSION_FUNCTION("find.find", UNKNOWN)

  FindFindFunction();

 protected:
  ~FindFindFunction() override;
  ResponseAction Run() override;

 private:
  // `results` are the frames' answers by their place in `frames_`.
  void OnSearched(content::WeakDocumentPtr page,
                  std::vector<std::pair<size_t, base::Value>> results);

  std::vector<FirefoxFindFrame> frames_;
  bool include_range_data_ = false;
  bool include_rect_data_ = false;
};

class FindHighlightResultsFunction : public ExtensionFunction {
 public:
  DECLARE_EXTENSION_FUNCTION("find.highlightResults", UNKNOWN)

 protected:
  ~FindHighlightResultsFunction() override = default;
  ResponseAction Run() override;

 private:
  void OnHighlighted(std::string error, std::vector<base::Value> results);
};

class FindRemoveHighlightingFunction : public ExtensionFunction {
 public:
  DECLARE_EXTENSION_FUNCTION("find.removeHighlighting", UNKNOWN)

 protected:
  ~FindRemoveHighlightingFunction() override = default;
  ResponseAction Run() override;
};

}  // namespace extensions

#endif  // CHROME_BROWSER_EXTENSIONS_API_FIND_FIND_API_H_
