// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#include "extensions/browser/firefox_function_errors.h"

#include <optional>

#include "base/files/file_path.h"
#include "base/json/json_writer.h"
#include "base/strings/strcat.h"
#include "base/strings/string_number_conversions.h"
#include "base/strings/string_util.h"
#include "extensions/browser/api/declarative_net_request/constants.h"
#include "extensions/common/constants.h"
#include "extensions/common/error_utils.h"
#include "extensions/common/extension.h"
#include "extensions/common/firefox_add_on.h"
#include "extensions/common/manifest_constants.h"
#include "url/gurl.h"

namespace extensions {

namespace {

// Chromium's texts that aren't in a header this target may include:
// extensions/browser/api/constants.h, ExtensionTabUtil's, permissions_api.cc's,
// download_extension_errors.h's, search_api.cc's, tabs_constants.h's,
// permissions_api_helpers.cc's, management_api_constants.h's, tabs_api.cc's and
// execute_code_function.cc's.
constexpr char kTabNotFoundError[] = "No tab with id: *.";
constexpr char kWindowNotFoundError[] = "No window with id: *.";
constexpr char kGroupNotFoundError[] = "No group with id: *.";
constexpr char kUserGestureRequiredError[] =
    "This function must be called during a user gesture";
constexpr char kDownloadUserGestureError[] = "User gesture required";
constexpr char kDownloadInvalidFilenameError[] = "Invalid filename";
constexpr char kDownloadUnsafeHeaderError[] = "Unsafe request header name";
constexpr char kSearchTabAndDispositionError[] =
    "Cannot set both 'disposition' and 'tabId'.";
constexpr char kInvalidWindowStateError[] = "Invalid value for state";
constexpr char kUnknownPermissionSuffix[] = "' is not a recognized permission.";
constexpr char kInvalidOriginPrefix[] = "Invalid value for origin pattern ";
constexpr char kNoExtensionError[] = "Failed to find extension with id *.";
constexpr char kUserCantModifyError[] =
    "Extension * cannot be modified by user.";
constexpr char kUninstallCanceledError[] =
    "Extension * uninstall canceled by user.";
constexpr char kInvalidRegexFilterError[] =
    "Rule with id * specifies an incorrect value for the \"regexFilter\" key.";
constexpr char kUninstallGestureError[] =
    "chrome.management.uninstall requires a user gesture.";
constexpr char kFrameNotFoundPrefix[] = "No frame with id ";
constexpr char kNoCodeOrFileError[] = "No source code or file specified.";
constexpr char kCodeAndFileError[] =
    "Code and file should not be specified at the same time in the second "
    "argument.";

// Firefox's texts.
constexpr char kFirefoxInvalidTabIdError[] = "Invalid tab ID: *";
constexpr char kFirefoxInvalidWindowIdError[] = "Invalid window ID: *";
constexpr char kFirefoxMissingHostPermissionError[] =
    "Missing host permission for the tab";
constexpr char kFirefoxMissingHostPermissionOrFramesError[] =
    "Missing host permission for the tab or frames";
constexpr char kFirefoxInvalidFrameIdError[] = "Invalid frame IDs: [*].";
constexpr char kFirefoxCodeOrFileError[] =
    "* requires either a 'code' or a 'file' property, but not both";
constexpr char kFirefoxInvalidBadgeColorError[] =
    "Invalid badge * color: \"*\"";
constexpr char kFirefoxAccessDeniedError[] = "Access denied for URL *";
constexpr char kFirefoxSearchTabAndDispositionError[] =
    "Cannot set both 'disposition' and 'tabId'";
constexpr char kFirefoxWindowStateAndBoundsError[] =
    "\"state\": \"*\" may not be combined with \"left\", \"top\", \"width\", "
    "or \"height\"";
constexpr char kFirefoxUserInputError[] =
    "* may only be called from a user input handler";

// The text in place of the * of `format` (one *), if `error` is `format` with
// a text there.
std::optional<std::string_view> FormatArgument(std::string_view format,
                                               std::string_view error) {
  size_t star = format.find('*');
  std::string_view prefix = format.substr(0, star);
  std::string_view suffix = format.substr(star + 1);
  if (error.size() < prefix.size() + suffix.size() ||
      !base::StartsWith(error, prefix) || !base::EndsWith(error, suffix)) {
    return std::nullopt;
  }
  return error.substr(prefix.size(),
                      error.size() - prefix.size() - suffix.size());
}

// The details object of an action's or an injection's call, its first
// object argument.
const base::DictValue* FindDetails(const base::ListValue* args) {
  if (!args) {
    return nullptr;
  }
  for (const base::Value& arg : *args) {
    if (arg.is_dict()) {
      return &arg.GetDict();
    }
  }
  return nullptr;
}

// Whether the function is executeScript(), insertCSS() or removeCSS() of the
// tabs or the scripting API, or execute() of the userScripts API.
bool IsInjection(std::string_view function_name) {
  return function_name == "tabs.executeScript" ||
         function_name == "tabs.insertCSS" ||
         function_name == "tabs.removeCSS" ||
         function_name == "scripting.executeScript" ||
         function_name == "scripting.insertCSS" ||
         function_name == "scripting.removeCSS" ||
         function_name == "userScripts.execute";
}

// Chromium's texts for a page that `extension` may not script
// (PermissionsData::CanAccessPage(), ProgrammaticScriptInjector). Its own
// pages are left out: Firefox lets an add-on script them, so that refusal is
// a gap and keeps Chromium's text, which names the page.
bool IsHostPermissionError(const Extension& extension, std::string_view error) {
  if (error.find(extension.url().spec()) != std::string_view::npos) {
    return false;
  }
  return base::StartsWith(error, "Cannot access ") ||
         error == manifest_errors::kCannotScriptGallery ||
         error == manifest_errors::kCannotScriptNtp ||
         error == extension_misc::kPolicyBlockedScripting;
}

// Whether an injection's call is for the top frame alone. The scripting API
// names the frames in `target`.
bool IsForTopFrameOnly(const base::DictValue& details) {
  const base::DictValue* target = details.FindDict("target");
  if (!target) {
    target = &details;
  }
  if (target->FindBool("allFrames").value_or(false) ||
      target->FindInt("frameId").value_or(0) != 0 ||
      target->FindList("documentIds")) {
    return false;
  }
  const base::ListValue* frame_ids = target->FindList("frameIds");
  return !frame_ids || (frame_ids->size() == 1 && (*frame_ids)[0] == 0);
}

// Firefox names the frames too unless the call is for the top frame alone.
std::string MissingHostPermissionError(const base::DictValue* details) {
  if (details && !IsForTopFrameOnly(*details)) {
    return kFirefoxMissingHostPermissionOrFramesError;
  }
  return kFirefoxMissingHostPermissionError;
}

// "background" or "text" for the action's setter of that badge colour, else
// empty.
std::string_view BadgeColorKind(std::string_view function_name) {
  if (base::EndsWith(function_name, ".setBadgeBackgroundColor")) {
    return "background";
  }
  if (base::EndsWith(function_name, ".setBadgeTextColor")) {
    return "text";
  }
  return {};
}

// Why Firefox refuses the filename of downloads.download()
// (ext-downloads.js), in its order of checks.
std::string DownloadFilenameError(std::string_view filename) {
  base::FilePath path = base::FilePath::FromUTF8Unsafe(filename);
  if (path.empty()) {
    return "filename must not be empty";
  }
  if (path.IsAbsolute()) {
    return "filename must not be an absolute path";
  }
  if (path.ReferencesParent()) {
    return "filename must not contain back-references (..)";
  }
  return "filename must not contain illegal characters";
}

// Firefox's schema refuses an unknown permission, or an origin that isn't a
// match pattern, before the call: the text for the first entry of
// `details`' list `key` that Chromium's `error` names with `prefix` before it.
std::optional<std::string> PermissionTypeError(std::string_view function_name,
                                               const base::DictValue& details,
                                               std::string_view key,
                                               std::string_view prefix,
                                               std::string_view suffix,
                                               std::string_view error) {
  const base::ListValue* list = details.FindList(key);
  if (!list) {
    return std::nullopt;
  }
  for (size_t i = 0; i < list->size(); ++i) {
    const std::string* value = (*list)[i].GetIfString();
    if (value &&
        base::StartsWith(error, base::StrCat({prefix, *value, suffix}))) {
      return base::StrCat(
          {"Type error for parameter permissions (Error processing ", key, ".",
           base::NumberToString(i), ": Invalid enumeration value ",
           base::WriteJson((*list)[i]).value_or(std::string()), ") for ",
           function_name, "."});
    }
  }
  return std::nullopt;
}

// Firefox's text for the `error` of a management function, or null.
std::optional<std::string> ManagementError(std::string_view function_name,
                                           const base::ListValue* args,
                                           std::string_view error) {
  if (std::optional<std::string_view> id =
          FormatArgument(kNoExtensionError, error)) {
    return base::StrCat({"No such addon ", *id});
  }
  if (function_name == "management.uninstallSelf") {
    if (error == kUninstallGestureError) {
      return ErrorUtils::FormatErrorMessage(kFirefoxUserInputError,
                                            function_name);
    }
    if (FormatArgument(kUninstallCanceledError, error)) {
      return "User cancelled uninstall of extension";
    }
    if (FormatArgument(kUserCantModifyError, error)) {
      return "The add-on cannot be uninstalled";
    }
  }
  // setEnabled(id, false) by an add-on that a policy installed.
  if (function_name == "management.setEnabled" && args && args->size() == 2 &&
      (*args)[0].is_string() && (*args)[1] == base::Value(false) &&
      FormatArgument(kUserCantModifyError, error)) {
    return base::StrCat({"Cannot disable add-on ", (*args)[0].GetString(),
                         ": disallowed by enterprise policy"});
  }
  return std::nullopt;
}

// The text for what the engine refuses in a rule or a ruleset, after
// PrepareFirefoxRules()'s checks of the rules.
std::optional<std::string> DeclarativeNetRequestError(std::string_view error) {
  namespace dnr = declarative_net_request;
  if (std::optional<std::string_view> id =
          FormatArgument(dnr::kErrorDuplicateIDs, error)) {
    return base::StrCat({"Duplicate rule ID: ", *id});
  }
  if (FormatArgument(kInvalidRegexFilterError, error)) {
    return "regexFilter is not a valid regular expression";
  }
  if (std::optional<std::string_view> id =
          FormatArgument(dnr::kInvalidRulesetIDError, error)) {
    return base::StrCat({"Invalid ruleset id: \"", *id, "\""});
  }
  if (error == dnr::kDynamicRuleCountExceeded) {
    return "Number of rules in ruleset \"_dynamic\" exceeds "
           "MAX_NUMBER_OF_DYNAMIC_RULES.";
  }
  if (error == dnr::kSessionRuleCountExceeded) {
    return "Number of rules in ruleset \"_session\" exceeds "
           "MAX_NUMBER_OF_SESSION_RULES.";
  }
  if (error == dnr::kDynamicRegexRuleCountExceeded) {
    return "Number of regexFilter rules in ruleset \"_dynamic\" exceeds "
           "MAX_NUMBER_OF_REGEX_RULES.";
  }
  if (error == dnr::kSessionRegexRuleCountExceeded) {
    return "Number of regexFilter rules in ruleset \"_session\" exceeds "
           "MAX_NUMBER_OF_REGEX_RULES.";
  }
  if (error == dnr::kDisabledStaticRuleCountExceeded) {
    return "Number of individually disabled static rules exceeds "
           "MAX_NUMBER_OF_DISABLED_STATIC_RULES limit";
  }
  return std::nullopt;
}

}  // namespace

void SetFirefoxFunctionError(const Extension* extension,
                             const char* function_name,
                             const base::ListValue* args,
                             std::string& error) {
  if (!extension || !IsFirefoxAddOn(*extension) || !function_name) {
    return;
  }
  std::string_view name = function_name;

  if (std::optional<std::string_view> id =
          FormatArgument(kTabNotFoundError, error)) {
    error = ErrorUtils::FormatErrorMessage(kFirefoxInvalidTabIdError, *id);
    return;
  }
  if (std::optional<std::string_view> id =
          FormatArgument(kWindowNotFoundError, error)) {
    error = ErrorUtils::FormatErrorMessage(kFirefoxInvalidWindowIdError, *id);
    return;
  }
  if (FormatArgument(kGroupNotFoundError, error)) {
    // The same text without its full stop.
    error.pop_back();
    return;
  }
  if (error == kUserGestureRequiredError ||
      error == kDownloadUserGestureError) {
    error = ErrorUtils::FormatErrorMessage(kFirefoxUserInputError, name);
    return;
  }

  if (error == kSearchTabAndDispositionError) {
    error = kFirefoxSearchTabAndDispositionError;
    return;
  }

  if (base::StartsWith(name, "management.")) {
    error = ManagementError(name, args, error).value_or(error);
    return;
  }

  if (base::StartsWith(name, "declarativeNetRequest.")) {
    error = DeclarativeNetRequestError(error).value_or(error);
    return;
  }

  const base::DictValue* details = FindDetails(args);
  if (base::StartsWith(name, "permissions.") && details) {
    std::optional<std::string> type_error = PermissionTypeError(
        name, *details, "permissions", "'", kUnknownPermissionSuffix, error);
    if (!type_error) {
      type_error = PermissionTypeError(name, *details, "origins",
                                       kInvalidOriginPrefix, ": ", error);
    }
    error = type_error.value_or(error);
    return;
  }

  if (IsInjection(name) && IsHostPermissionError(*extension, error)) {
    error = MissingHostPermissionError(details);
    return;
  }

  // The scripting API's calls have neither error.
  if (IsInjection(name) &&
      (error == kNoCodeOrFileError || error == kCodeAndFileError)) {
    error = ErrorUtils::FormatErrorMessage(kFirefoxCodeOrFileError,
                                           name.substr(name.find('.') + 1));
    return;
  }

  std::optional<int> frame_id =
      details ? details->FindInt("frameId") : std::nullopt;
  if (IsInjection(name) && frame_id &&
      base::StartsWith(error, kFrameNotFoundPrefix)) {
    error = ErrorUtils::FormatErrorMessage(kFirefoxInvalidFrameIdError,
                                           base::NumberToString(*frame_id));
    return;
  }

  if (name == "windows.create" || name == "windows.update") {
    const std::string* state = details ? details->FindString("state") : nullptr;
    if (error == kInvalidWindowStateError && state &&
        (details->Find("left") || details->Find("top") ||
         details->Find("width") || details->Find("height"))) {
      error = ErrorUtils::FormatErrorMessage(kFirefoxWindowStateAndBoundsError,
                                             *state);
    }
    return;
  }

  if (name == "downloads.download") {
    const std::string* filename =
        details ? details->FindString("filename") : nullptr;
    if (filename && error == kDownloadInvalidFilenameError) {
      error = DownloadFilenameError(*filename);
    } else if (error == kDownloadUnsafeHeaderError) {
      error = "Forbidden request header name";
    }
    return;
  }

  std::string_view badge_kind = BadgeColorKind(name);
  const std::string* color = details ? details->FindString("color") : nullptr;
  if (!badge_kind.empty() && color &&
      error == extension_misc::kInvalidColorError) {
    error = ErrorUtils::FormatErrorMessage(kFirefoxInvalidBadgeColorError,
                                           badge_kind, *color);
    return;
  }

  const std::string* popup = details ? details->FindString("popup") : nullptr;
  if (base::EndsWith(name, ".setPopup") && popup &&
      error == manifest_errors::kInvalidExtensionPopupPath) {
    // Firefox names the URL it resolved, which is the popup itself for an
    // absolute URL such as about:addons.
    GURL url(*popup);
    std::string_view shown = url.is_valid() ? url.spec() : *popup;
    error = ErrorUtils::FormatErrorMessage(kFirefoxAccessDeniedError, shown);
  }
}

}  // namespace extensions
