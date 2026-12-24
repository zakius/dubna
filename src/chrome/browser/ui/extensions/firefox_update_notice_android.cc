// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#include "chrome/browser/ui/extensions/firefox_update_notice_android.h"

#include <utility>

#include "base/functional/bind.h"
#include "chrome/browser/android/android_theme_resources.h"
#include "chrome/browser/android/resource_mapper.h"
#include "chrome/browser/extensions/extension_install_prompt.h"
#include "chrome/browser/profiles/profile.h"
#include "chrome/browser/ui/extensions/install_failure_message_android.h"
#include "chrome/grit/oganesson_strings.h"
#include "components/messages/android/message_dispatcher_bridge.h"
#include "components/messages/android/message_enums.h"
#include "components/messages/android/message_wrapper.h"
#include "content/public/browser/web_contents.h"
#include "extensions/browser/extension_prefs.h"
#include "extensions/browser/install_prompt_data.h"
#include "extensions/browser/ui_util.h"
#include "extensions/common/extension.h"
#include "extensions/common/permissions/permission_set.h"
#include "extensions/common/permissions/permissions_data.h"
#include "ui/base/l10n/l10n_util.h"

namespace extensions {

// static
base::WeakPtr<FirefoxUpdateNotice> FirefoxUpdateNotice::Show(
    Profile* profile,
    scoped_refptr<const Extension> update,
    base::RepeatingClosure accept,
    base::RepeatingClosure refuse) {
  // Remove() deletes it.
  auto* notice = new FirefoxUpdateNotice(profile, std::move(update),
                                         std::move(accept), std::move(refuse));
  return notice->weak_factory_.GetWeakPtr();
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

FirefoxUpdateNotice::~FirefoxUpdateNotice() {
  DismissMessage();
}

bool FirefoxUpdateNotice::ShowMessage() {
  content::WebContents* tab = GetVisibleTab(profile_);
  if (!tab) {
    return false;
  }
  if (message_ && message_tab_.get() == tab) {
    return true;
  }
  DismissMessage();
  // The extensions' request access message's identifier, which only names the
  // message in metrics. The message doesn't outlive this, which owns it.
  auto message = std::make_unique<messages::MessageWrapper>(
      messages::MessageIdentifier::EXTENSIONS_REQUEST_ACCESS,
      base::BindOnce(&FirefoxUpdateNotice::ShowPrompt, base::Unretained(this)),
      base::BindOnce(&FirefoxUpdateNotice::OnMessageDismissed,
                     base::Unretained(this)));
  message->SetTitle(l10n_util::GetStringFUTF16(
      IDS_FIREFOX_UPDATE_NOTICE_TITLE,
      ui_util::GetFixupExtensionNameForUIDisplay(update_->name())));
  message->SetPrimaryButtonText(
      l10n_util::GetStringUTF16(IDS_FIREFOX_UPDATE_REVIEW_BUTTON));
  message->SetIconResourceId(
      ResourceMapper::MapToJavaDrawableId(IDR_ANDROID_PERMISSION_WARNING));
  // The tab's, not the page's: a navigation leaves it.
  if (!messages::MessageDispatcherBridge::Get()->EnqueueMessage(
          message.get(), tab, messages::MessageScopeType::WEB_CONTENTS,
          messages::MessagePriority::kNormal)) {
    return false;
  }
  message_ = std::move(message);
  message_tab_ = tab->GetWeakPtr();
  return true;
}

void FirefoxUpdateNotice::Remove() {
  delete this;
}

void FirefoxUpdateNotice::DismissMessage() {
  if (message_) {
    // OnMessageDismissed() deletes it.
    messages::MessageDispatcherBridge::Get()->DismissMessage(
        message_.get(), messages::DismissReason::DISMISSED_BY_FEATURE);
  }
}

void FirefoxUpdateNotice::OnMessageDismissed(messages::DismissReason reason) {
  message_.reset();
}

void FirefoxUpdateNotice::ShowPrompt() {
  content::WebContents* tab = GetVisibleTab(profile_);
  // This goes with the installed version. The prompt shows that one's name and
  // icon: the files of the update, which didn't install, are deleted.
  const Extension* installed =
      ExtensionRegistry::Get(profile_)->GetInstalledExtension(update_->id());
  if (!tab || !installed) {
    return;
  }
  const ExtensionPrefs* prefs = ExtensionPrefs::Get(profile_);
  std::unique_ptr<const PermissionSet> granted =
      prefs->GetGrantedPermissions(update_->id());
  // As NeedsMorePermissions() in firefox_xpi_installer.cc.
  granted = granted ? PermissionSet::CreateUnion(
                          *granted,
                          *prefs->GetRuntimeGrantedPermissions(update_->id()))
                    : std::make_unique<PermissionSet>();
  prompt_ = std::make_unique<ExtensionInstallPrompt>(
      tab, std::make_unique<InstallPromptData>(
               InstallPromptData::PERMISSIONS_PROMPT));
  prompt_->ConfirmPermissions(
      base::BindOnce(&FirefoxUpdateNotice::OnPromptDone,
                     weak_factory_.GetWeakPtr()),
      installed,
      PermissionSet::CreateDifference(
          update_->permissions_data()->active_permissions(), *granted));
}

void FirefoxUpdateNotice::OnPromptDone(
    ExtensionInstallPromptClient::DoneCallbackPayload payload) {
  // Either may delete this.
  switch (payload.result) {
    case ExtensionInstallPromptClient::Result::ACCEPTED:
      accept_.Run();
      return;
    case ExtensionInstallPromptClient::Result::USER_CANCELED:
      refuse_.Run();
      return;
    // This prompt can't withhold anything.
    case ExtensionInstallPromptClient::Result::
        ACCEPTED_WITH_WITHHELD_PERMISSIONS:
    // Closed without an answer.
    case ExtensionInstallPromptClient::Result::ABORTED:
      return;
  }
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
  Remove();
}

}  // namespace extensions
