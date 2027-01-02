// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#include "extensions/browser/api/firefox_execute_code.h"

#include <string_view>
#include <utility>

#include "base/strings/escape.h"
#include "base/strings/strcat.h"
#include "base/values.h"
#include "extensions/browser/extension_function.h"
#include "extensions/common/extension.h"
#include "extensions/common/firefox_storage_clone.h"
#include "url/gurl.h"
#include "url/origin.h"

namespace extensions {

std::optional<std::string> ResolveFirefoxCodeFile(
    const ExtensionFunction& function,
    std::string& file) {
  const Extension& extension = *function.extension();
  const GURL& page = function.source_url();
  // A page without a URL of the add-on's own, such as its about:blank, has the
  // add-on's root as its base.
  const GURL& base =
      extension.origin().IsSameOriginWith(page) ? page : extension.url();
  const GURL url = base.Resolve(file);
  if (!extension.origin().IsSameOriginWith(url)) {
    return "Files to be injected must be within the extension";
  }
  file = base::UnescapeBinaryURLComponent(url.path());
  return std::nullopt;
}

std::optional<std::string> TakeFirefoxCodeResults(
    const GURL& script_url,
    std::vector<ScriptExecutor::FrameResult>& results) {
  for (ScriptExecutor::FrameResult& result : results) {
    // Not a dictionary when the frame went away before its script ended, or
    // when the script didn't run.
    base::DictValue* outcome = result.value.GetIfDict();
    if (!result.error.empty() || !outcome) {
      continue;
    }
    if (const base::DictValue* error = outcome->FindDict("error")) {
      if (error->empty()) {
        return base::StrCat(
            {"Script '",
             script_url.is_empty() ? "<anonymous code>" : script_url.spec(),
             "' result is non-structured-clonable data"});
      }
      const std::string* message = error->FindString("message");
      return message && !message->empty() ? *message
                                          : "An unexpected error occurred";
    }
    std::optional<base::Value> script_result = outcome->Extract("result");
    // No result is undefined, which base::Value doesn't have: the add-on's
    // process reads a clone without bytes as that (firefox_scripting_results.h).
    result.value = script_result
                       ? std::move(*script_result)
                       : base::Value(base::DictValue().Set(
                             kFirefoxStorageCloneKey, std::string_view()));
  }
  return std::nullopt;
}

}  // namespace extensions
