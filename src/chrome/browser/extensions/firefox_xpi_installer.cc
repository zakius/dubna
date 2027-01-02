// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#include "chrome/browser/extensions/firefox_xpi_installer.h"

#include <memory>
#include <optional>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include "base/base64.h"
#include "base/files/file_path.h"
#include "base/files/file_util.h"
#include "base/functional/bind.h"
#include "base/functional/callback_helpers.h"
#include "base/json/json_reader.h"
#include "base/json/json_writer.h"
#include "base/logging.h"
#include "base/memory/weak_ptr.h"
#include "base/no_destructor.h"
#include "base/strings/string_number_conversions.h"
#include "base/strings/utf_string_conversions.h"
#include "base/types/expected.h"
#include "base/values.h"
#include "base/version.h"
#include "build/build_config.h"
#include "chrome/browser/download/download_crx_util.h"
#include "chrome/browser/extensions/browser_window_util.h"
#include "chrome/browser/extensions/extension_install_prompt.h"
#include "chrome/browser/extensions/firefox_xpi_signature.h"
#include "chrome/browser/prefs/incognito_mode_prefs.h"
#include "chrome/browser/profiles/profile.h"
#include "chrome/browser/tab_list/tab_list_interface.h"
#include "chrome/grit/oganesson_strings.h"
#include "components/download/public/common/download_item.h"
#include "components/tabs/public/tab_interface.h"
#include "content/public/browser/download_item_utils.h"
#include "content/public/browser/web_contents.h"
#include "crypto/hash.h"
#include "extensions/browser/crx_installer.h"
#include "extensions/browser/disable_reason.h"
#include "extensions/browser/extension_file_task_runner.h"
#include "extensions/browser/extension_install_prompt_client.h"
#include "extensions/browser/extension_prefs.h"
#include "extensions/browser/extension_registrar.h"
#include "extensions/browser/extension_registry.h"
#include "extensions/browser/extensions_browser_client.h"
#include "extensions/browser/install/crx_install_error.h"
#include "extensions/browser/install_prompt_data.h"
#include "extensions/browser/install_tracker.h"
#include "extensions/browser/load_error_reporter.h"
#include "extensions/browser/permissions_manager.h"
#include "extensions/browser/zipfile_installer.h"
#include "extensions/common/constants.h"
#include "extensions/common/extension.h"
#include "extensions/common/firefox_gecko_id.h"
#include "extensions/common/firefox_settings_overrides.h"
#include "extensions/common/firefox_theme.h"
#include "extensions/common/manifest.h"
#include "extensions/common/permissions/api_permission_set.h"
#include "extensions/common/permissions/permission_message.h"
#include "extensions/common/permissions/permission_message_provider.h"
#include "extensions/common/permissions/permission_set.h"
#include "ui/base/l10n/l10n_util.h"
#include "ui/gfx/native_ui_types.h"

#if BUILDFLAG(IS_ANDROID)
#include "chrome/browser/extensions/firefox_xpi_platform.h"
#include "chrome/browser/ui/extensions/extension_install_ui.h"
#include "content/public/browser/storage_partition.h"
#endif

namespace extensions {

namespace {

// Firefox's reason (addon-local-install-error-corrupt-file).
constexpr char16_t kCorruptError[] =
    u"This add-on could not be installed because it appears to be corrupt.";

// The extension pref, true for an add-on installed from an unsigned .xpi.
constexpr char kUnsignedPref[] = "firefox_xpi_unsigned";

// The IDs of the unsigned .xpi files being installed, once for each, for
// their install prompts' warning.
std::multiset<ExtensionId>& UnsignedInstalls() {
  static base::NoDestructor<std::multiset<ExtensionId>> installs;
  return *installs;
}

bool IsUnsignedXpi(content::BrowserContext* context,
                   const ExtensionId& extension_id) {
  bool is_unsigned = false;
  return ExtensionPrefs::Get(context)->ReadPrefAsBoolean(
             extension_id, kUnsignedPref, &is_unsigned) &&
         is_unsigned;
}

// A .xpi that CheckXpi() takes: its add-on's Gecko ID, whether it is
// unsigned, whether its manifest has Firefox for Android's key,
// browser_specific_settings.gecko_android, whether it is a theme, and whether
// InstallXpiTheme() takes it.
struct CheckedXpi {
  std::string gecko_id;
  bool is_unsigned = false;
  bool has_gecko_android = false;
  bool is_theme = false;
  bool is_static_theme = false;
};

// Installs the add-on that CheckXpi() took, unzipped in the folder, or gets
// the error. The folder is empty when the .xpi didn't unzip.
using InstallCallback =
    base::OnceCallback<void(const base::FilePath& unzip_dir,
                            base::expected<CheckedXpi, std::u16string>)>;

// The add-on unzipped in `unzip_dir` once its AMO signature checks out as in
// Firefox (firefox_xpi_signature.h), or the error, in Firefox's words. Its ID
// is the Gecko ID in the manifest, which has to be the signing certificate's
// common name, as XPIInstall's getSignedStatus() requires, or else that
// common name, which this writes into the manifest, as Firefox takes the ID
// from there. An unsigned one takes its Gecko ID.
base::expected<CheckedXpi, std::u16string> CheckXpi(
    const base::FilePath& unzip_dir) {
  const base::FilePath manifest_path = unzip_dir.Append(kManifestFilename);
  std::string json;
  if (!base::ReadFileToString(manifest_path, &json)) {
    return base::unexpected(kCorruptError);
  }
  std::optional<base::Value> manifest =
      base::JSONReader::Read(json, base::JSON_PARSE_CHROMIUM_EXTENSIONS);
  if (!manifest || !manifest->is_dict()) {
    return base::unexpected(kCorruptError);
  }
  std::string gecko_id(GeckoId(manifest->GetDict()));
  const bool has_gecko_android = manifest->GetDict().FindDictByDottedPath(
      "browser_specific_settings.gecko_android");
  const bool is_theme = Manifest::GetTypeFromManifestValue(
                            manifest->GetDict()) == Manifest::Type::kTheme;
  const bool is_static_theme = IsFirefoxStaticTheme(manifest->GetDict());
  std::string signer_id;
  switch (CheckXpiSignature(unzip_dir, is_theme, &signer_id)) {
    case XpiSignature::kValid:
      break;
    case XpiSignature::kMissing:
      // Without a Gecko ID either, Firefox finds no ID, which makes the file
      // corrupt to it.
      if (gecko_id.empty()) {
        return base::unexpected(kCorruptError);
      }
      return CheckedXpi{.gecko_id = gecko_id,
                        .is_unsigned = true,
                        .has_gecko_android = has_gecko_android,
                        .is_theme = is_theme,
                        .is_static_theme = is_static_theme};
    case XpiSignature::kInvalid:
      return base::unexpected(kCorruptError);
  }
  if (!gecko_id.empty()) {
    // AMO signs an ID longer than 64 characters as its SHA-256.
    const std::string signed_id =
        gecko_id.size() > 64
            ? base::HexEncodeLower(crypto::hash::Sha256(gecko_id))
            : gecko_id;
    if (signer_id != signed_id) {
      return base::unexpected(kCorruptError);
    }
    return CheckedXpi{.gecko_id = gecko_id,
                      .has_gecko_android = has_gecko_android,
                      .is_theme = is_theme,
                      .is_static_theme = is_static_theme};
  }
  if (ExtensionIdFromGeckoId(signer_id).empty()) {
    return base::unexpected(kCorruptError);
  }
  // The signature's ID goes into the manifest, so the installed add-on has
  // the Gecko ID Firefox gives it: other add-ons reach it by that ID, and it
  // counts as a Firefox add-on (firefox_add_on.h), whose SVG icons, for one,
  // aren't decoded.
  if (!manifest->GetDict().SetByDottedPath("browser_specific_settings.gecko.id",
                                           signer_id)) {
    return base::unexpected(kCorruptError);
  }
  std::optional<std::string> written = base::WriteJson(*manifest);
  if (!written || !base::WriteFile(manifest_path, *written)) {
    return base::unexpected(kCorruptError);
  }
  return CheckedXpi{.gecko_id = signer_id,
                    .has_gecko_android = has_gecko_android,
                    .is_theme = is_theme,
                    .is_static_theme = is_static_theme};
}

// Reports `error` for the .xpi at `xpi`. Android shows no load error, so there
// the install UI's message says it, as for an add-on that fails to install
// later.
void ReportError(Profile* profile,
                 const base::FilePath& xpi,
                 const std::u16string& error) {
  LoadErrorReporter::GetInstance()->ReportLoadError(xpi, error, profile,
                                                    /*be_noisy=*/true);
#if BUILDFLAG(IS_ANDROID)
  ExtensionInstallUI::Create(profile)->OnInstallFailure(CrxInstallError(
      CrxInstallErrorType::OTHER, CrxInstallErrorDetail::NONE, error));
#endif
}

// Once the add-on of `extension_id` installed, from a signed .xpi or not,
// its extension prefs say which: a signed .xpi installed over an unsigned one
// is verified.
void OnInstalled(base::WeakPtr<Profile> profile,
                 const ExtensionId& extension_id,
                 bool is_unsigned,
                 const std::optional<CrxInstallError>& error) {
  if (is_unsigned) {
    std::multiset<ExtensionId>& installs = UnsignedInstalls();
    auto install = installs.find(extension_id);
    if (install != installs.end()) {
      installs.erase(install);
    }
  }
  if (!profile || error) {
    return;
  }
  ExtensionPrefs::Get(profile.get())
      ->UpdateExtensionPref(
          extension_id, kUnsignedPref,
          is_unsigned ? std::optional(base::Value(true)) : std::nullopt);
}

// The error when the add-on of `extension_id` is installed and the new one may
// not replace it.
std::optional<std::u16string> ReplaceError(base::WeakPtr<Profile> profile,
                                           const ExtensionId& extension_id,
                                           bool is_unsigned,
                                           bool is_theme) {
  const Extension* installed = profile
                                   ? ExtensionRegistry::Get(profile.get())
                                         ->GetInstalledExtension(extension_id)
                                   : nullptr;
  if (!installed) {
    return std::nullopt;
  }
  // Firefox's ERROR_UNEXPECTED_ADDON_TYPE, for which it has no text.
  if (installed->is_theme() != is_theme) {
    return kCorruptError;
  }
  // Without a signature, any site could serve a .xpi of an installed add-on's
  // ID, which would take its storage: only one from an unsigned .xpi may be
  // replaced by an unsigned one.
  if (is_unsigned && !IsUnsignedXpi(profile.get(), extension_id)) {
    return l10n_util::GetStringUTF16(IDS_FIREFOX_XPI_UNSIGNED_OVER_VERIFIED);
  }
  return std::nullopt;
}

// Counts as an install in progress until the returned runner goes away.
// ExtensionGarbageCollector, 30 seconds after the profile's extensions are
// ready, deletes every folder next to the unpacked add-ons that isn't an
// installed one's, except while an install is in progress, and CrxInstaller
// reports one only once the .xpi is unzipped there.
base::ScopedClosureRunner HoldGarbageCollection(Profile* profile) {
  ExtensionsBrowserClient::Get()->GetInstallTracker(profile)->OnBeginCrxInstall(
      ExtensionId());
  return base::ScopedClosureRunner(base::BindOnce(
      [](base::WeakPtr<Profile> profile) {
        if (profile) {
          ExtensionsBrowserClient::Get()
              ->GetInstallTracker(profile.get())
              ->OnFinishCrxInstall(base::FilePath(), ExtensionId(),
                                   /*extension=*/nullptr, /*success=*/false);
        }
      },
      profile->GetWeakPtr()));
}

void DeleteUnzipped(const base::FilePath& unzip_dir) {
  GetExtensionFileTaskRunner()->PostTask(
      FROM_HERE, base::GetDeletePathRecursivelyCallback(unzip_dir));
}

// A packed extension takes its ID from its public key, which a .xpi doesn't
// have. The Gecko ID's bytes stand in for it, so the ID is the one
// ExtensionIdFromGeckoId() gives, and a "key" in the manifest, which this
// replaces, can't claim another extension's ID.
std::string PublicKey(const std::string& gecko_id) {
  return base::Base64Encode(gecko_id);
}

// `checked`, or the error when it may not replace the installed add-on of its
// ID.
base::expected<CheckedXpi, std::u16string> CheckReplaced(
    base::WeakPtr<Profile> profile,
    base::expected<CheckedXpi, std::u16string> checked) {
  if (checked.has_value()) {
    if (std::optional<std::u16string> error =
            ReplaceError(profile, ExtensionIdFromGeckoId(checked->gecko_id),
                         checked->is_unsigned, checked->is_theme)) {
      return base::unexpected(*error);
    }
  }
  return checked;
}

// Installs the add-on `checked`, unzipped in `unzip_dir`, which `installer`
// deletes when it is done.
void StartInstall(CrxInstaller& installer,
                  base::WeakPtr<Profile> profile,
                  const base::FilePath& unzip_dir,
                  const CheckedXpi& checked) {
  const ExtensionId extension_id = ExtensionIdFromGeckoId(checked.gecko_id);
  // Again when the install happens, after the prompt: another add-on of its ID
  // may have installed while the prompt was open.
  installer.set_firefox_install_check(
      base::BindOnce(&ReplaceError, profile, extension_id, checked.is_unsigned,
                     checked.is_theme));
  if (checked.is_unsigned) {
    UnsignedInstalls().insert(extension_id);
  } else {
    installer.set_creation_flags(installer.creation_flags() |
                                 Extension::SIGNED_FIREFOX_XPI);
  }
  installer.AddInstallerCallback(
      base::BindOnce(&OnInstalled, profile, extension_id, checked.is_unsigned));
  installer.InstallUnpackedCrx(extension_id, PublicKey(checked.gecko_id),
                               unzip_dir);
}

void InstallUnzipped(scoped_refptr<CrxInstaller> installer,
                     base::WeakPtr<Profile> profile,
                     base::ScopedClosureRunner hold_garbage_collection,
                     const base::FilePath& xpi,
                     const base::FilePath& unzip_dir,
                     base::expected<CheckedXpi, std::u16string> checked) {
  if (!profile) {
    return;
  }
  checked = CheckReplaced(profile, std::move(checked));
  if (checked.has_value()) {
    StartInstall(*installer, profile, unzip_dir, *checked);
    return;
  }
  // Not loaded unpacked, even in developer mode: that would install it
  // without a prompt.
  DeleteUnzipped(unzip_dir);
  ReportError(profile.get(), xpi, checked.error());
}

using ThemeCallback = base::OnceCallback<void(const std::string&)>;

// Turns the theme on that InstallXpiTheme() installed, and tells `done`. One
// that was installed already, but off, stays off when it installs again.
void OnThemeInstalled(base::WeakPtr<Profile> profile,
                      const std::string& gecko_id,
                      ThemeCallback done,
                      const std::optional<CrxInstallError>& error) {
  if (!profile) {
    return;
  }
  if (error) {
    std::move(done).Run(std::string());
    return;
  }
  ExtensionRegistrar::Get(profile.get())
      ->EnableExtension(ExtensionIdFromGeckoId(gecko_id));
  std::move(done).Run(gecko_id);
}

void InstallThemeUnzipped(base::WeakPtr<Profile> profile,
                          base::ScopedClosureRunner hold_garbage_collection,
                          ThemeCallback done,
                          const base::FilePath& unzip_dir,
                          base::expected<CheckedXpi, std::u16string> checked) {
  if (!profile) {
    return;
  }
  checked = CheckReplaced(profile, std::move(checked));
  BrowserWindowInterface* window =
      browser_window_util::GetLastActiveNormalBrowserWithProfile(
          *profile, /*include_incognito_or_parent=*/true);
  tabs::TabInterface* tab =
      window ? TabListInterface::From(window)->GetActiveTab() : nullptr;
  if (!checked.has_value() || !checked->is_static_theme || !tab) {
    DeleteUnzipped(unzip_dir);
    std::move(done).Run(std::string());
    return;
  }
  scoped_refptr<CrxInstaller> installer = CrxInstaller::Create(
      profile.get(),
      std::make_unique<ExtensionInstallPrompt>(
          tab->GetContents(), std::make_unique<InstallPromptData>(
                                  InstallPromptData::UNSET_PROMPT_TYPE)));
  installer->AddInstallerCallback(base::BindOnce(
      &OnThemeInstalled, profile, checked->gecko_id, std::move(done)));
  StartInstall(*installer, profile, unzip_dir, *checked);
}

using NeedsPermissionsCallback =
    base::OnceCallback<void(scoped_refptr<const Extension>)>;

// The permissions that `extension` gets when it installs: what it requires,
// without the hosts that the user withholds.
std::unique_ptr<PermissionSet> PermissionsOnceInstalled(
    Profile* profile,
    const Extension& extension) {
  const PermissionsManager* manager = PermissionsManager::Get(profile);
  return manager->GetEffectivePermissionsToGrant(
      extension, *manager->GetBoundedExtensionDesiredPermissions(extension));
}

// Whether `update` needs more than the user granted the installed version and
// accepted with `accepted`: ChromeExtensionRegistrarDelegate's
// CheckPermissionsIncrease(), which comes only once the update has replaced
// that version. What that one lets through without a comparison never comes
// here: a policy's extension, a component and one installed by default are .crx
// files, whose IDs no Gecko ID makes, and UpdateUnzipped() refuses an unpacked
// one.
bool NeedsMorePermissions(Profile* profile,
                          const Extension& update,
                          const Extension* accepted) {
  const ExtensionPrefs* prefs = ExtensionPrefs::Get(profile);
  std::unique_ptr<const PermissionSet> granted =
      prefs->GetGrantedPermissions(update.id());
  if (!granted) {
    return true;
  }
  granted = PermissionSet::CreateUnion(
      *granted, *prefs->GetRuntimeGrantedPermissions(update.id()));
  if (accepted) {
    granted = PermissionSet::CreateUnion(
        *granted, *PermissionsOnceInstalled(profile, *accepted));
  }
  granted = WithFirefoxHomePage(update, std::move(granted));
  return PermissionMessageProvider::Get()->IsPrivilegeIncrease(
      *granted, *PermissionsOnceInstalled(profile, update), update.GetType());
}

// Takes the install prompt's place in an update, and answers it without the
// user: CrxInstaller asks once it has read the new version, before that
// replaces the installed one.
class UpdatePermissionsCheck : public ExtensionInstallPromptClient {
 public:
  UpdatePermissionsCheck(base::WeakPtr<Profile> profile,
                         scoped_refptr<const Extension> accepted,
                         NeedsPermissionsCallback needs_permissions)
      : profile_(std::move(profile)),
        accepted_(std::move(accepted)),
        needs_permissions_(std::move(needs_permissions)) {}

  // ExtensionInstallPromptClient:
  void ConfirmInstall(DoneCallback install_callback,
                      const Extension* update) override {
    if (!profile_ ||
        NeedsMorePermissions(profile_.get(), *update, accepted_.get())) {
      std::move(needs_permissions_).Run(base::WrapRefCounted(update));
      std::move(install_callback)
          .Run(DoneCallbackPayload(Result::USER_CANCELED));
      return;
    }
    std::move(install_callback).Run(DoneCallbackPayload(Result::ACCEPTED));
  }
  void OnInstallSuccess(scoped_refptr<const Extension> extension,
                        SkBitmap* icon) override {}
  void OnInstallFailure(const CrxInstallError& error) override {}
  void SetUseAppInstalledBubble(bool use_bubble) override {}
  void SetSkipPostInstallUI(bool skip_ui) override {}
  // An update has no other prompts.
  void ConfirmReEnable(DoneCallback install_callback,
                       const Extension* extension,
                       content::BrowserContext* browser_context) override {
    NOTREACHED();
  }
  void ConfirmPermissions(
      DoneCallback done_callback,
      const Extension* extension,
      std::unique_ptr<const PermissionSet> custom_permissions) override {
    NOTREACHED();
  }
  void ShowInstallDialog(DoneCallback install_callback,
                         const Extension* extension,
                         const SkBitmap* icon) override {
    NOTREACHED();
  }

 private:
  const base::WeakPtr<Profile> profile_;
  const scoped_refptr<const Extension> accepted_;
  NeedsPermissionsCallback needs_permissions_;
};

void UpdateUnzipped(base::WeakPtr<Profile> profile,
                    base::ScopedClosureRunner hold_garbage_collection,
                    const std::string& gecko_id,
                    const base::Version& version,
                    bool install_immediately,
                    scoped_refptr<const Extension> accepted,
                    NeedsPermissionsCallback needs_permissions,
                    base::OnceClosure done,
                    const base::FilePath& unzip_dir,
                    base::expected<CheckedXpi, std::u16string> checked) {
  if (!profile) {
    return;
  }
  // The add-on may have gone while its update downloaded, or loaded unpacked.
  const ExtensionId extension_id = ExtensionIdFromGeckoId(gecko_id);
  const Extension* installed = ExtensionRegistry::Get(profile.get())
                                   ->GetInstalledExtension(extension_id);
  if (!checked.has_value() || checked->is_unsigned ||
      checked->gecko_id != gecko_id || !installed ||
      checked->is_theme != installed->is_theme() ||
      Manifest::IsUnpackedLocation(installed->location())) {
    LOG(WARNING) << "The update of the Firefox add-on " << gecko_id
                 << " was refused.";
    DeleteUnzipped(unzip_dir);
    std::move(done).Run();
    return;
  }
  // An installed version that Chromium disabled for its permissions has
  // nothing to keep on, and Chromium asks the user about it.
  std::unique_ptr<UpdatePermissionsCheck> check;
  if (!ExtensionPrefs::Get(profile.get())
           ->HasDisableReason(extension_id,
                              disable_reason::DISABLE_PERMISSIONS_INCREASE)) {
    check = std::make_unique<UpdatePermissionsCheck>(
        profile, accepted, std::move(needs_permissions));
  }
  const bool grant_permissions = check && accepted;
  scoped_refptr<CrxInstaller> installer =
      CrxInstaller::Create(profile.get(), std::move(check));
  // Else the update gets nothing new here: ExtensionRegistrar compares again,
  // and disables one that asks for more than the user granted.
  installer->set_grant_permissions(grant_permissions);
  installer->set_expected_version(version, /*fail_install_if_unexpected=*/true);
  installer->set_install_immediately(install_immediately);
  installer->set_creation_flags(installer->creation_flags() |
                                Extension::SIGNED_FIREFOX_XPI);
  installer->AddInstallerCallback(base::BindOnce(
      &OnInstalled, profile, extension_id, /*is_unsigned=*/false));
  installer->AddInstallerCallback(base::BindOnce(
      [](base::OnceClosure done, const std::optional<CrxInstallError>& error) {
        std::move(done).Run();
      },
      std::move(done)));
  // Not UpdateExtensionFromUnpackedCrx(): that takes an add-on whose manifest
  // has the Chrome Web Store's update_url for one from there. The installer
  // deletes `unzip_dir` when it is done.
  installer->InstallUnpackedCrx(extension_id, PublicKey(gecko_id), unzip_dir);
}

#if BUILDFLAG(IS_ANDROID)
// Runs `install`, InstallUnzipped(), with `checked`, or with the platform's
// reason to refuse the add-on (firefox_xpi_platform.h).
void AskPlatform(
    base::WeakPtr<Profile> profile,
    base::OnceCallback<void(base::expected<CheckedXpi, std::u16string>)>
        install,
    base::expected<CheckedXpi, std::u16string> checked) {
  if (!profile || !checked.has_value()) {
    std::move(install).Run(std::move(checked));
    return;
  }
  const std::string gecko_id = checked->gecko_id;
  const bool has_gecko_android = checked->has_gecko_android;
  CheckXpiAllowed(
      profile->GetDefaultStoragePartition()
          ->GetURLLoaderFactoryForBrowserProcess(),
      gecko_id, has_gecko_android,
      base::BindOnce(
          [](base::OnceCallback<void(
                 base::expected<CheckedXpi, std::u16string>)> install,
             base::expected<CheckedXpi, std::u16string> checked,
             std::optional<std::u16string> refusal) {
            if (refusal) {
              checked = base::unexpected(*refusal);
            }
            std::move(install).Run(std::move(checked));
          },
          std::move(install), std::move(checked)));
}
#endif

void OnUnzipped(base::WeakPtr<Profile> profile,
                InstallCallback install,
                const base::FilePath& xpi,
                const base::FilePath& unzip_dir,
                const std::string& error) {
  if (!profile) {
    return;
  }
  if (unzip_dir.empty()) {
    std::move(install).Run(unzip_dir,
                           base::unexpected(base::UTF8ToUTF16(error)));
    return;
  }
  auto install_unzipped = base::BindOnce(std::move(install), unzip_dir);
#if BUILDFLAG(IS_ANDROID)
  install_unzipped =
      base::BindOnce(&AskPlatform, profile, std::move(install_unzipped));
#endif
  GetExtensionFileTaskRunner()->PostTaskAndReplyWithResult(
      FROM_HERE, base::BindOnce(&CheckXpi, unzip_dir),
      std::move(install_unzipped));
}

// Unzips and checks the .xpi at `xpi`, then runs `install`.
void UnzipXpi(Profile* profile,
              const base::FilePath& xpi,
              InstallCallback install) {
  // Unzipped next to the unpacked add-ons, as a dropped .zip is. A packed
  // install moves it into the install directory.
  ZipFileInstaller::Create(
      GetExtensionFileTaskRunner(),
      base::BindOnce(&OnUnzipped, profile->GetWeakPtr(), std::move(install)))
      ->InstallZipFileToUnpackedExtensionsDir(
          xpi, ExtensionRegistrar::Get(profile)->unpacked_install_directory());
}

// The installer of `item`, a .xpi from a private window of `private_profile`,
// for the normal profile, which holds every window's add-ons. Null when that
// window has closed. Unlike CreateCrxInstaller()'s, its prompt keeps no pointer
// to the private profile, which can go before the add-on is installed, and it
// doesn't know the download's URL, so it can't log it.
scoped_refptr<CrxInstaller> CreatePrivateWindowInstaller(
    Profile& private_profile,
    const download::DownloadItem& item) {
  content::WebContents* contents =
      content::DownloadItemUtils::GetWebContents(&item);
  if (!contents) {
    // A link that opens in a new tab closes that tab once it downloads.
    BrowserWindowInterface* window =
        browser_window_util::GetLastActiveNormalBrowserWithProfile(
            private_profile, /*include_incognito_or_parent=*/false);
    tabs::TabInterface* tab =
        window ? TabListInterface::From(window)->GetActiveTab() : nullptr;
    contents = tab ? tab->GetContents() : nullptr;
  }
  gfx::NativeWindow native_window =
      contents ? contents->GetTopLevelNativeWindow() : gfx::NativeWindow();
  if (!native_window) {
    return nullptr;
  }
  Profile* profile = private_profile.GetOriginalProfile();
  // The prompt goes with that window, and then nothing installs.
  auto prompt = std::make_unique<ExtensionInstallPrompt>(
      profile, native_window,
      std::make_unique<InstallPromptData>(
          InstallPromptData::UNSET_PROMPT_TYPE));
  // Chromium confirms an install in a normal window, and crashes when a policy
  // allows only private ones.
  prompt->SetSkipPostInstallUI(!IncognitoModePrefs::CanOpenBrowser(profile));
  scoped_refptr<CrxInstaller> installer =
      CrxInstaller::Create(profile, std::move(prompt));
  // As CreateCrxInstaller() sets them.
  installer->set_error_on_unsupported_requirements(true);
  installer->set_delete_source(true);
  installer->set_was_triggered_by_user_download();
  installer->set_original_mime_type(item.GetOriginalMimeType());
  installer->set_apps_require_extension_mime_type(true);
  return installer;
}

// Deletes the .xpi at `xpi`, from a private window, once it is unzipped, and
// runs `install`: the private session leaves no file that the user didn't
// choose to keep.
void DeleteXpiThenInstall(const base::FilePath& xpi,
                          InstallCallback install,
                          const base::FilePath& unzip_dir,
                          base::expected<CheckedXpi, std::u16string> checked) {
  GetExtensionFileTaskRunner()->PostTask(FROM_HERE,
                                         base::GetDeleteFileCallback(xpi));
  std::move(install).Run(unzip_dir, std::move(checked));
}

// Not in a guest session, which has no extensions.
bool TakesXpi(const Profile& profile) {
  return !profile.IsOffTheRecord() || profile.IsIncognitoProfile();
}

// As for a .crx: not a file the user chose to save ("Save link as"). And only
// after a user gesture, as Firefox asks for, so a page can't open the prompt
// by itself.
bool IsXpiFromGesture(const download::DownloadItem& item,
                      const base::FilePath& filename) {
  return item.GetTargetDisposition() !=
             download::DownloadItem::TARGET_DISPOSITION_PROMPT &&
         item.HasUserGesture() &&
         filename.MatchesExtension(FILE_PATH_LITERAL(".xpi"));
}

}  // namespace

void AddUnsignedXpiWarning(const Extension* extension,
                           InstallPromptData& prompt) {
  if (!extension || prompt.type() != InstallPromptData::INSTALL_PROMPT ||
      !UnsignedInstalls().contains(extension->id())) {
    return;
  }
  // Firefox says it in the prompt's header (webext-perms-header-unsigned);
  // Chromium's prompt has a list.
  PermissionMessages warning;
  warning.emplace_back(
      l10n_util::GetStringUTF16(IDS_FIREFOX_XPI_UNSIGNED_PROMPT_WARNING),
      PermissionIDSet());
  prompt.AddPermissionMessages(warning);
}

void AddUnverifiedXpiWarning(content::BrowserContext* context,
                             const ExtensionId& extension_id,
                             std::vector<std::string>& warnings) {
  if (IsUnsignedXpi(context, extension_id)) {
    warnings.push_back(l10n_util::GetStringUTF8(IDS_FIREFOX_XPI_UNVERIFIED));
  }
}

bool IsXpiInstall(Profile* profile,
                  const download::DownloadItem& item,
                  const base::FilePath& filename) {
  return TakesXpi(*profile) && IsXpiFromGesture(item, filename);
}

bool InstallXpiDownload(Profile* profile, const download::DownloadItem& item) {
  // The name the user sees: on Android the download is a content URI, whose
  // own path has no extension.
  if (!IsXpiInstall(profile, item, item.GetFileNameToReportUser())) {
    return false;
  }
  const bool is_private = profile->IsIncognitoProfile();
  scoped_refptr<CrxInstaller> installer =
      is_private ? CreatePrivateWindowInstaller(*profile, item)
                 : download_crx_util::CreateCrxInstaller(profile, item);
  if (!installer) {  // The private window is gone.
    GetExtensionFileTaskRunner()->PostTask(
        FROM_HERE, base::GetDeleteFileCallback(item.GetFullPath()));
    return true;
  }
  profile = profile->GetOriginalProfile();
  // From any site, as in Firefox, after the install prompt.
  installer->set_off_store_install_allow_reason(
      CrxInstaller::OffStoreInstallAllowedBecausePref);
  const base::FilePath& xpi = item.GetFullPath();
  InstallCallback install =
      base::BindOnce(&InstallUnzipped, installer, profile->GetWeakPtr(),
                     HoldGarbageCollection(profile), xpi);
  if (is_private) {
    install = base::BindOnce(&DeleteXpiThenInstall, xpi, std::move(install));
  }
  UnzipXpi(profile, xpi, std::move(install));
  return true;
}

void InstallXpiUpdate(
    Profile* profile,
    const base::FilePath& xpi,
    const std::string& gecko_id,
    const base::Version& version,
    bool install_immediately,
    scoped_refptr<const Extension> accepted,
    base::OnceCallback<void(scoped_refptr<const Extension>)> needs_permissions,
    base::OnceClosure done) {
  UnzipXpi(profile, xpi,
           base::BindOnce(&UpdateUnzipped, profile->GetWeakPtr(),
                          HoldGarbageCollection(profile), gecko_id, version,
                          install_immediately, std::move(accepted),
                          std::move(needs_permissions), std::move(done)));
}

void InstallXpiTheme(Profile* profile,
                     const base::FilePath& xpi,
                     base::OnceCallback<void(const std::string&)> done) {
  UnzipXpi(profile, xpi,
           base::BindOnce(&InstallThemeUnzipped, profile->GetWeakPtr(),
                          HoldGarbageCollection(profile), std::move(done)));
}

}  // namespace extensions
