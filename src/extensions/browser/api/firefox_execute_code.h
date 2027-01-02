// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#ifndef EXTENSIONS_BROWSER_API_FIREFOX_EXECUTE_CODE_H_
#define EXTENSIONS_BROWSER_API_FIREFOX_EXECUTE_CODE_H_

#include <optional>
#include <string>
#include <vector>

#include "extensions/browser/script_executor.h"

class ExtensionFunction;
class GURL;

namespace extensions {

// Firefox add-ons (dubna's webextensions/README.md): what Firefox's
// tabs.executeScript(), insertCSS() and removeCSS() do and Chromium's don't.
// execute_code_function.cc calls these for the add-ons that IsFirefoxAddOn()
// names. The scripting API's own are in firefox_scripting.h.

// Makes `file` relative to the add-on's root, as Chromium takes it: Firefox's
// is relative to the page that calls. Returns the error if it names a file
// outside the add-on.
std::optional<std::string> ResolveFirefoxCodeFile(
    const ExtensionFunction& function,
    std::string& file);

// The values of `results` are what blink's RunFirefoxInjection()
// (core/frame/firefox_content_script.h) made: this puts each script's result in
// its place, undefined as a clone without bytes. Returns the error for the
// whole call if a script threw, if its promise rejected, or if its result can't
// be cloned, in which case the text names `script_url`, the script's file, if
// it's one.
std::optional<std::string> TakeFirefoxCodeResults(
    const GURL& script_url,
    std::vector<ScriptExecutor::FrameResult>& results);

}  // namespace extensions

#endif  // EXTENSIONS_BROWSER_API_FIREFOX_EXECUTE_CODE_H_
