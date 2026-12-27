// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#include "extensions/common/firefox_csp.h"

#include <vector>

#include "base/containers/linear_find.h"
#include "base/strings/utf_string_conversions.h"
#include "base/values.h"
#include "extensions/common/csp_validator.h"
#include "extensions/common/extension.h"
#include "extensions/common/firefox_add_on.h"
#include "extensions/common/install_warning.h"

namespace extensions {

const base::Value* AcceptedFirefoxCSP(Extension& extension,
                                      std::string_view key,
                                      const base::Value* csp) {
  if (!csp || !csp->is_string() || extension.manifest_version() < 3 ||
      !IsFirefoxAddOn(extension)) {
    return csp;
  }
  std::u16string error;
  if (csp_validator::ContentSecurityPolicyIsLegal(csp->GetString()) &&
      csp_validator::DoesCSPDisallowRemoteCode(extension.id(),
                                               extension.location(),
                                               csp->GetString(), key, &error)) {
    return csp;
  }
  std::vector<InstallWarning> warnings;
  warnings.emplace_back(error.empty() ? "The policy has an invalid character."
                                      : base::UTF16ToUTF8(error),
                        std::string(key));
  extension.AddInstallWarnings(std::move(warnings));
  return nullptr;
}

void AllowFirefoxWebAssembly(const Extension& extension, std::string& csp) {
  if (extension.manifest_version() > 2 || !IsFirefoxAddOn(extension)) {
    return;
  }
  csp_validator::CSPParser parser(csp);
  // The directive that scripts go by; a policy without either allows them all.
  for (const char* name : {"script-src", "default-src"}) {
    const auto* directive =
        base::LinearFind(parser.directives(), name,
                         &csp_validator::CSPParser::Directive::directive_name);
    if (directive) {
      csp.insert(directive->directive_string.data() - parser.policy().data() +
                     directive->directive_string.size(),
                 " 'wasm-unsafe-eval'");
      return;
    }
  }
}

void UpgradeFirefoxInsecureRequests(const Extension& extension,
                                    std::string& default_csp) {
  if (extension.manifest_version() > 2 && IsFirefoxAddOn(extension)) {
    default_csp += " upgrade-insecure-requests;";
  }
}

}  // namespace extensions
