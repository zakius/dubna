// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#include "chrome/browser/extensions/firefox_update_notice.h"

#include <memory>
#include <utility>

#include "base/location.h"
#include "base/strings/string_util.h"
#include "base/strings/utf_string_conversions.h"
#include "base/task/single_thread_task_runner.h"
#include "chrome/browser/profiles/profile.h"
#include "chrome/browser/ui/global_error/global_error_service.h"
#include "chrome/browser/ui/global_error/global_error_service_factory.h"
#include "chrome/grit/generated_resources.h"
#include "chrome/grit/oganesson_strings.h"
#include "extensions/browser/extension_prefs.h"
#include "extensions/browser/ui_util.h"
#include "extensions/common/extension.h"
#include "extensions/common/permissions/permission_message.h"
#include "extensions/common/permissions/permission_set.h"
#include "extensions/common/permissions/permissions_data.h"
#include "extensions/strings/grit/extensions_strings.h"
#include "ui/base/l10n/l10n_util.h"

namespace extensions {

// static
base::WeakPtr<FirefoxUpdateNotice> FirefoxUpdateNotice::Show(
    Profile* profile,
    scoped_refptr<const Extension> update,
    base::RepeatingClosure accept,
    base::RepeatingClosure refuse) {
  auto notice = base::WrapUnique(new FirefoxUpdateNotice(
      profile, std::move(update), std::move(accept), std::move(refuse)));
  base::WeakPtr<FirefoxUpdateNotice> weak_notice =
      notice->weak_factory_.GetWeakPtr();
  GlobalErrorServiceFactory::GetForProfile(profile)->AddGlobalError(
      std::move(notice));
  return weak_notice;
}

FirefoxUpdateNotice::FirefoxUpdateNotice(Profile* profile,
                                         scoped_refptr<const Extension> update,
                                         base::RepeatingClosure accept,
                                         base::RepeatingClosure refuse)
    : profile_(profile),
      update_(std::move(update)),
      accept_(std::move(accept)),
      refuse_(std::move(refuse)) {
  registry_observation_.Observe(ExtensionRegistry::Get(profile));
}

FirefoxUpdateNotice::~FirefoxUpdateNotice() = default;

void FirefoxUpdateNotice::Remove() {
  if (!registry_observation_.IsObserving()) {
    // Removed already, and about to be deleted.
    return;
  }
  registry_observation_.Reset();
  std::unique_ptr<GlobalError> notice =
      GlobalErrorServiceFactory::GetForProfile(profile_)->RemoveGlobalError(
          this);
  // Later: the bubble, which may be open, closes only then.
  base::SingleThreadTaskRunner::GetCurrentDefault()->DeleteSoon(
      FROM_HERE, notice.release());
}

GlobalError::Severity FirefoxUpdateNotice::GetSeverity() {
  return SEVERITY_LOW;
}

bool FirefoxUpdateNotice::HasMenuItem() {
  return true;
}

int FirefoxUpdateNotice::MenuItemCommandID() {
  return id_provider_.menu_command_id();
}

std::u16string FirefoxUpdateNotice::MenuItemLabel() {
  // A single ampersand would mark a mnemonic.
  std::u16string label = GetBubbleViewTitle();
  base::ReplaceChars(label, u"&", u"&&", &label);
  return label;
}

void FirefoxUpdateNotice::ExecuteMenuItem(BrowserWindowInterface* browser) {
  ShowBubbleView(browser);
}

std::u16string FirefoxUpdateNotice::GetBubbleViewTitle() {
  return l10n_util::GetStringFUTF16(
      IDS_FIREFOX_UPDATE_NOTICE_TITLE,
      ui_util::GetFixupExtensionNameForUIDisplay(update_->name()));
}

std::vector<std::u16string> FirefoxUpdateNotice::GetBubbleViewMessages() {
  std::vector<std::u16string> messages = {l10n_util::GetStringFUTF16(
      IDS_FIREFOX_UPDATE_NOTICE_TEXT,
      base::UTF8ToUTF16(update_->GetVersionForDisplay()))};
  const ExtensionPrefs* prefs = ExtensionPrefs::Get(profile_);
  std::unique_ptr<const PermissionSet> granted =
      prefs->GetGrantedPermissions(update_->id());
  // As NeedsMorePermissions() in firefox_xpi_installer.cc.
  granted = granted ? PermissionSet::CreateUnion(
                          *granted,
                          *prefs->GetRuntimeGrantedPermissions(update_->id()))
                    : std::make_unique<PermissionSet>();
  for (const PermissionMessage& permission :
       update_->permissions_data()->GetNewPermissionMessages(*granted)) {
    messages.push_back(l10n_util::GetStringFUTF16(IDS_EXTENSION_PERMISSION_LINE,
                                                  permission.message()));
  }
  return messages;
}

std::u16string FirefoxUpdateNotice::GetBubbleViewAcceptButtonLabel() {
  return l10n_util::GetStringUTF16(
      IDS_EXTENSION_PROMPT_PERMISSIONS_ACCEPT_BUTTON);
}

std::u16string FirefoxUpdateNotice::GetBubbleViewCancelButtonLabel() {
  return l10n_util::GetStringUTF16(IDS_FIREFOX_UPDATE_NOTICE_REFUSE_BUTTON);
}

bool FirefoxUpdateNotice::ShouldCloseOnDeactivate() const {
  // As Chromium's: a new window that opens doesn't take it away.
  return false;
}

bool FirefoxUpdateNotice::ShouldShowCloseButton() const {
  // Closing isn't an answer: the menu item stays.
  return true;
}

// Both answers run once the bubble is done with its click, as they may remove
// this.
void FirefoxUpdateNotice::BubbleViewAcceptButtonPressed(
    BrowserWindowInterface* browser) {
  base::SingleThreadTaskRunner::GetCurrentDefault()->PostTask(FROM_HERE,
                                                              accept_);
}

void FirefoxUpdateNotice::BubbleViewCancelButtonPressed(
    BrowserWindowInterface* browser) {
  base::SingleThreadTaskRunner::GetCurrentDefault()->PostTask(FROM_HERE,
                                                              refuse_);
}

base::WeakPtr<GlobalErrorWithStandardBubble> FirefoxUpdateNotice::AsWeakPtr() {
  return weak_factory_.GetWeakPtr();
}

void FirefoxUpdateNotice::OnExtensionWillBeInstalled(
    content::BrowserContext* browser_context,
    const Extension* extension,
    bool is_update,
    const std::string& old_name) {
  if (extension->id() == update_->id()) {
    Remove();
  }
}

void FirefoxUpdateNotice::OnExtensionUninstalled(
    content::BrowserContext* browser_context,
    const Extension* extension,
    UninstallReason reason) {
  if (extension->id() == update_->id()) {
    Remove();
  }
}

void FirefoxUpdateNotice::OnShutdown(ExtensionRegistry* registry) {
  registry_observation_.Reset();
}

}  // namespace extensions
