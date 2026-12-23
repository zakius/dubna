// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#ifndef CHROME_BROWSER_UI_LOGIN_FIREFOX_PROXY_AUTO_LOGIN_H_
#define CHROME_BROWSER_UI_LOGIN_FIREFOX_PROXY_AUTO_LOGIN_H_

#include <memory>
#include <optional>
#include <vector>

#include "base/functional/callback.h"
#include "base/memory/weak_ptr.h"
#include "components/password_manager/core/browser/password_form_digest.h"
#include "components/password_manager/core/browser/password_store/password_store_consumer.h"
#include "net/base/auth.h"

namespace content {
class WebContents;
}

// Firefox add-ons (dubna's webextensions/README.md): the autoLogin of
// proxy.settings. A proxy that asks for a login gets the one the user saved
// for it, without the dialog. As in Firefox this holds for every proxy, also
// one of proxy.onRequest's, but only for a request's first try: after a login
// the proxy refused, the user sees the dialog.
class FirefoxProxyAutoLogin : public password_manager::PasswordStoreConsumer {
 public:
  using Callback =
      base::OnceCallback<void(const std::optional<net::AuthCredentials>&)>;

  // Looks for the saved login of the proxy that sent `auth_info` for a request
  // of `web_contents`. `callback` gets it, or nothing when none is saved, and
  // may delete this. Null, without a call of `callback`, where autoLogin
  // doesn't apply. Deleting this drops `callback`.
  static std::unique_ptr<FirefoxProxyAutoLogin> Start(
      content::WebContents* web_contents,
      const net::AuthChallengeInfo& auth_info,
      Callback callback);

  FirefoxProxyAutoLogin(const FirefoxProxyAutoLogin&) = delete;
  FirefoxProxyAutoLogin& operator=(const FirefoxProxyAutoLogin&) = delete;
  ~FirefoxProxyAutoLogin() override;

 private:
  FirefoxProxyAutoLogin(const password_manager::PasswordFormDigest& form,
                        Callback callback);

  // password_manager::PasswordStoreConsumer:
  void OnGetPasswordStoreResultsOrErrorFrom(
      password_manager::PasswordStoreInterface* store,
      base::expected<std::vector<password_manager::StoredCredential>,
                     password_manager::PasswordStoreBackendError>
          results_or_error) override;

  const password_manager::PasswordFormDigest form_;
  Callback callback_;
  base::WeakPtrFactory<FirefoxProxyAutoLogin> weak_factory_{this};
};

#endif  // CHROME_BROWSER_UI_LOGIN_FIREFOX_PROXY_AUTO_LOGIN_H_
