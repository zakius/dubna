// Copyright 2027 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#include "extensions/browser/api/management/firefox_management_install.h"

#include <optional>

#include "base/functional/bind.h"
#include "base/strings/string_util.h"
#include "base/values.h"
#include "extensions/browser/api/management/management_api.h"
#include "extensions/browser/api/management/management_api_delegate.h"
#include "extensions/common/api/management.h"
#include "url/gurl.h"

namespace extensions {

namespace {

// Firefox gives this error for whatever kept the theme from installing.
constexpr char kInstallError[] = "Incompatible addon";

}  // namespace

ExtensionFunction::ResponseAction ManagementInstallFunction::Run() {
  std::optional<api::management::Install::Params> params =
      api::management::Install::Params::Create(args());
  EXTENSION_FUNCTION_VALIDATE(params);
  if (!user_gesture()) {
    return RespondNow(Error(
        "management.install may only be called from a user input handler"));
  }
  const GURL url(params->options.url);
  const std::string hash = params->options.hash.value_or(std::string());
  if (!url.is_valid() || !url.SchemeIsHTTPOrHTTPS() ||
      (!hash.empty() && !base::StartsWith(hash, "sha256:") &&
       !base::StartsWith(hash, "sha512:"))) {
    return RespondNow(Error(kInstallError));
  }
  ManagementAPI::GetFactoryInstance()
      ->Get(browser_context())
      ->GetDelegate()
      ->InstallFirefoxTheme(
          browser_context(), url, hash,
          base::BindOnce(&ManagementInstallFunction::OnInstalled, this));
  return did_respond() ? AlreadyResponded() : RespondLater();
}

void ManagementInstallFunction::OnInstalled(const std::string& gecko_id) {
  Respond(gecko_id.empty()
              ? Error(kInstallError)
              : WithArguments(base::DictValue().Set("id", gecko_id)));
}

}  // namespace extensions
