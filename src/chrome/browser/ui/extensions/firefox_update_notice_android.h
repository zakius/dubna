// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#ifndef CHROME_BROWSER_UI_EXTENSIONS_FIREFOX_UPDATE_NOTICE_ANDROID_H_
#define CHROME_BROWSER_UI_EXTENSIONS_FIREFOX_UPDATE_NOTICE_ANDROID_H_

#include <memory>
#include <string>

#include "base/functional/callback.h"
#include "base/memory/raw_ptr.h"
#include "base/memory/scoped_refptr.h"
#include "base/memory/weak_ptr.h"
#include "base/scoped_observation.h"
#include "extensions/browser/extension_install_prompt_client.h"
#include "extensions/browser/extension_registry.h"
#include "extensions/browser/extension_registry_observer.h"

class ExtensionInstallPrompt;
class Profile;

namespace content {
class BrowserContext;
class WebContents;
}  // namespace content

namespace messages {
enum class DismissReason;
class MessageWrapper;
}  // namespace messages

namespace extensions {

class Extension;

// Firefox add-ons (dubna's webextensions/README.md): Android's
// firefox_update_notice.h, the notice of an update that needs permissions the
// user hasn't granted, while the installed version stays on. It is a message on
// the tab, which takes no focus from what the user types in. Its button opens
// the prompt that permissions.request() has, with the new permissions. The
// message goes away by itself, which answers nothing.
class FirefoxUpdateNotice final : public ExtensionRegistryObserver {
 public:
  // The notice of `update`, the new version, which isn't installed.
  // ShowMessage() then tells the user. The notice lives until Remove(), or
  // until the add-on updates or is uninstalled. `accept` runs after a tap on
  // the prompt's Allow, and `refuse` after one on Deny.
  static base::WeakPtr<FirefoxUpdateNotice> Show(
      Profile* profile,
      scoped_refptr<const Extension> update,
      base::RepeatingClosure accept,
      base::RepeatingClosure refuse);

  FirefoxUpdateNotice(const FirefoxUpdateNotice&) = delete;
  FirefoxUpdateNotice& operator=(const FirefoxUpdateNotice&) = delete;
  ~FirefoxUpdateNotice() override;

  const scoped_refptr<const Extension>& update() const { return update_; }

  // Shows the message on the tab that the user sees, unless it is there
  // already or waits for its turn. One on another tab goes. False if there is
  // no tab to show it on.
  bool ShowMessage();

  // Takes the notice away, and deletes this.
  void Remove();

  // ExtensionRegistryObserver:
  void OnExtensionWillBeInstalled(content::BrowserContext* browser_context,
                                  const Extension* extension,
                                  bool is_update,
                                  const std::string& old_name) override;
  void OnExtensionUninstalled(content::BrowserContext* browser_context,
                              const Extension* extension,
                              UninstallReason reason) override;
  void OnShutdown(ExtensionRegistry* registry) override;

 private:
  FirefoxUpdateNotice(Profile* profile,
                      scoped_refptr<const Extension> update,
                      base::RepeatingClosure accept,
                      base::RepeatingClosure refuse);

  void DismissMessage();
  void OnMessageDismissed(messages::DismissReason reason);
  void ShowPrompt();
  void OnPromptDone(ExtensionInstallPromptClient::DoneCallbackPayload payload);

  // Outlives this, which goes at the registry's shutdown.
  const raw_ptr<Profile> profile_;
  const scoped_refptr<const Extension> update_;
  const base::RepeatingClosure accept_;
  const base::RepeatingClosure refuse_;
  // Null while no message shows or waits.
  std::unique_ptr<messages::MessageWrapper> message_;
  base::WeakPtr<content::WebContents> message_tab_;
  std::unique_ptr<ExtensionInstallPrompt> prompt_;
  base::ScopedObservation<ExtensionRegistry, ExtensionRegistryObserver>
      registry_observation_{this};
  base::WeakPtrFactory<FirefoxUpdateNotice> weak_factory_{this};
};

}  // namespace extensions

#endif  // CHROME_BROWSER_UI_EXTENSIONS_FIREFOX_UPDATE_NOTICE_ANDROID_H_
