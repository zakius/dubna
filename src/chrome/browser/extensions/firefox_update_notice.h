// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#ifndef CHROME_BROWSER_EXTENSIONS_FIREFOX_UPDATE_NOTICE_H_
#define CHROME_BROWSER_EXTENSIONS_FIREFOX_UPDATE_NOTICE_H_

#include <string>
#include <vector>

#include "base/functional/callback.h"
#include "base/memory/raw_ptr.h"
#include "base/memory/scoped_refptr.h"
#include "base/memory/weak_ptr.h"
#include "base/scoped_observation.h"
#include "chrome/browser/extensions/extension_install_error_menu_item_id_provider.h"
#include "chrome/browser/ui/global_error/global_error.h"
#include "extensions/browser/extension_registry.h"
#include "extensions/browser/extension_registry_observer.h"

class Profile;

namespace extensions {

class Extension;

// Firefox add-ons (dubna's webextensions/README.md): the notice of an update
// that needs permissions the user hasn't granted, while the installed version
// stays on, as in Firefox. It is where Chromium says that such an update
// disabled an extension (extension_disabled_ui_desktop.cc): an item in the app
// menu, whose bubble has the permissions and the user's answer.
class FirefoxUpdateNotice final : public GlobalErrorWithStandardBubble,
                                  public ExtensionRegistryObserver {
 public:
  // Shows the notice of `update`, the new version, which isn't installed. It
  // stays until Remove(), or until the add-on updates or is uninstalled.
  // `accept` and `refuse` run after a click on their button.
  static base::WeakPtr<FirefoxUpdateNotice> Show(
      Profile* profile,
      scoped_refptr<const Extension> update,
      base::RepeatingClosure accept,
      base::RepeatingClosure refuse);

  FirefoxUpdateNotice(const FirefoxUpdateNotice&) = delete;
  FirefoxUpdateNotice& operator=(const FirefoxUpdateNotice&) = delete;
  ~FirefoxUpdateNotice() override;

  const scoped_refptr<const Extension>& update() const { return update_; }

  // Takes the notice away, and deletes it later.
  void Remove();

  // GlobalErrorWithStandardBubble:
  Severity GetSeverity() override;
  bool HasMenuItem() override;
  int MenuItemCommandID() override;
  std::u16string MenuItemLabel() override;
  void ExecuteMenuItem(BrowserWindowInterface* browser) override;
  std::u16string GetBubbleViewTitle() override;
  std::vector<std::u16string> GetBubbleViewMessages() override;
  std::u16string GetBubbleViewAcceptButtonLabel() override;
  std::u16string GetBubbleViewCancelButtonLabel() override;
  bool ShouldCloseOnDeactivate() const override;
  bool ShouldShowCloseButton() const override;
  void OnBubbleViewDidClose(BrowserWindowInterface* browser) override {}
  void BubbleViewAcceptButtonPressed(BrowserWindowInterface* browser) override;
  void BubbleViewCancelButtonPressed(BrowserWindowInterface* browser) override;
  base::WeakPtr<GlobalErrorWithStandardBubble> AsWeakPtr() override;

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

  // Outlives this, which its GlobalErrorService owns.
  const raw_ptr<Profile> profile_;
  const scoped_refptr<const Extension> update_;
  const base::RepeatingClosure accept_;
  const base::RepeatingClosure refuse_;
  ExtensionInstallErrorMenuItemIdProvider id_provider_;
  base::ScopedObservation<ExtensionRegistry, ExtensionRegistryObserver>
      registry_observation_{this};
  base::WeakPtrFactory<FirefoxUpdateNotice> weak_factory_{this};
};

}  // namespace extensions

#endif  // CHROME_BROWSER_EXTENSIONS_FIREFOX_UPDATE_NOTICE_H_
