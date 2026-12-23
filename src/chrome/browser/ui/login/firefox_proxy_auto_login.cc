// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#include "chrome/browser/ui/login/firefox_proxy_auto_login.h"

#include <utility>

#include "base/memory/ptr_util.h"
#include "chrome/browser/password_manager/chrome_password_manager_client.h"
#include "chrome/browser/ui/login/login_handler.h"
#include "components/password_manager/core/browser/password_feature_manager.h"
#include "components/password_manager/core/browser/password_form.h"
#include "components/password_manager/core/browser/password_store/password_store_interface.h"
#include "components/prefs/pref_service.h"
#include "components/proxy_config/firefox_proxy_settings.h"
#include "components/proxy_config/proxy_config_pref_names.h"
#include "url/origin.h"

using password_manager::StoredCredential;

// static
std::unique_ptr<FirefoxProxyAutoLogin> FirefoxProxyAutoLogin::Start(
    content::WebContents* web_contents,
    const net::AuthChallengeInfo& auth_info,
    Callback callback) {
  const ChromePasswordManagerClient* client =
      ChromePasswordManagerClient::FromWebContents(web_contents);
  if (!auth_info.is_proxy || !client ||
      !proxy_config::GetFirefoxProxyAutoLogin(
          client->GetPrefs()->GetDict(proxy_config::prefs::kProxy))) {
    return nullptr;
  }
  const password_manager::PasswordForm form =
      LoginHandler::MakeInputForPasswordManager(GURL(), auth_info);
  // Where the dialog wouldn't fill the login in, or only after the user proved
  // who they are, it isn't sent either.
  if (!client->IsFillingEnabled(url::Origin::Create(form.url), form.url) ||
      client->GetPasswordFeatureManager()
          ->IsBiometricAuthenticationBeforeFillingEnabled()) {
    return nullptr;
  }
  auto login = base::WrapUnique(new FirefoxProxyAutoLogin(
      password_manager::PasswordFormDigest(form), std::move(callback)));
  // Answers later, so the caller has the result of this function first.
  client->GetProfilePasswordStore()->GetLogins(
      login->form_, login->weak_factory_.GetWeakPtr());
  return login;
}

FirefoxProxyAutoLogin::FirefoxProxyAutoLogin(
    const password_manager::PasswordFormDigest& form,
    Callback callback)
    : form_(form), callback_(std::move(callback)) {}

FirefoxProxyAutoLogin::~FirefoxProxyAutoLogin() = default;

void FirefoxProxyAutoLogin::OnGetPasswordStoreResultsOrErrorFrom(
    password_manager::PasswordStoreInterface* store,
    base::expected<std::vector<StoredCredential>,
                   password_manager::PasswordStoreBackendError>
        results_or_error) {
  // The one used last, which the dialog would fill in.
  const StoredCredential* found = nullptr;
  if (results_or_error.has_value()) {
    for (const StoredCredential& login : *results_or_error) {
      // The store also gives logins of similar sites, and the sites whose
      // logins the user never saves.
      if (login.signon_realm == form_.signon_realm &&
          login.scheme == form_.scheme && !login.blocked_by_user &&
          (!found || login.date_last_used > found->date_last_used)) {
        found = &login;
      }
    }
  }
  std::optional<net::AuthCredentials> credentials;
  if (found) {
    credentials.emplace(found->username_value, found->password_value.value());
  }
  std::move(callback_).Run(credentials);
}
