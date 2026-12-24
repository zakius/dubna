// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#include "chrome/browser/extensions/api/sessions/firefox_sessions_api.h"

#include <algorithm>
#include <optional>
#include <string>
#include <utility>

#include "base/json/json_reader.h"
#include "base/strings/strcat.h"
#include "base/strings/string_number_conversions.h"
#include "chrome/browser/extensions/api/tabs/tabs_util.h"
#include "chrome/browser/extensions/api/tabs/windows_util.h"
#include "chrome/browser/extensions/window_controller.h"
#include "chrome/browser/profiles/profile.h"
#include "chrome/browser/sessions/firefox_session_values.h"
#include "chrome/browser/sessions/tab_restore_service_factory.h"
#include "chrome/browser/ui/browser_window/public/browser_window_interface.h"
#include "chrome/common/extensions/api/sessions.h"
#include "components/sessions/core/session_id.h"
#include "components/sessions/core/tab_restore_service.h"
#include "components/sessions/core/tab_restore_types.h"
#include "extensions/common/constants.h"
#include "extensions/common/extension.h"

namespace extensions {

namespace {

constexpr char kKeyTooLongError[] = "The key is too long.";

// Null, with `error`, if the add-on can't see the tab.
content::WebContents* FindTab(const ExtensionFunction& function,
                              int tab_id,
                              std::string& error) {
  content::WebContents* contents = nullptr;
  tabs_util::GetTabById(tab_id, function.browser_context(),
                        function.include_incognito_information(),
                        /*window_out=*/nullptr, &contents,
                        /*index_out=*/nullptr, &error);
  if (!contents) {
    error = base::StrCat({"Invalid tab ID: ", base::NumberToString(tab_id)});
  }
  return contents;
}

// Null, with `error`, if the add-on can't see the window.
BrowserWindowInterface* FindWindow(ExtensionFunction& function,
                                   int window_id,
                                   std::string& error) {
  WindowController* controller = nullptr;
  if (!windows_util::GetControllerFromWindowID(
          &function, window_id, WindowController::kNoWindowFilter, &controller,
          &error)) {
    error =
        base::StrCat({"Invalid window ID: ", base::NumberToString(window_id)});
    return nullptr;
  }
  return controller->GetBrowserWindowInterface();
}

// The ID of getRecentlyClosed()'s sessionId, or null.
std::optional<SessionID> ParseSessionId(const std::string& session_id) {
  int id = 0;
  if (!base::StringToInt(session_id, &id)) {
    return std::nullopt;
  }
  return SessionID::FromSerializedValue(id);
}

std::string InvalidSessionIdError(const std::string& session_id) {
  return base::StrCat({"Invalid sessionId: ", session_id, "."});
}

// Whether getRecentlyClosed() gives `entry`, or a tab of it, as the tab `id`.
bool HasClosedTab(const sessions::tab_restore::Entry& entry, SessionID id) {
  if (entry.type == sessions::tab_restore::Type::TAB) {
    return entry.id == id;
  }
  if (entry.type == sessions::tab_restore::Type::GROUP) {
    return std::ranges::any_of(
        static_cast<const sessions::tab_restore::Group&>(entry).tabs,
        [id](const auto& tab) { return tab->id == id; });
  }
  return false;
}

}  // namespace

ExtensionFunction::ResponseAction SessionsGetTabValueFunction::Run() {
  std::optional<api::sessions::GetTabValue::Params> params =
      api::sessions::GetTabValue::Params::Create(args());
  EXTENSION_FUNCTION_VALIDATE(params);
  std::string error;
  content::WebContents* tab = FindTab(*this, params->tab_id, error);
  if (!tab) {
    return RespondNow(Error(std::move(error)));
  }
  std::optional<base::Value> value = base::JSONReader::Read(
      firefox_session_values::GetTabValue(*tab, extension()->id(), params->key),
      base::JSON_PARSE_RFC);
  return RespondNow(value ? WithArguments(std::move(*value)) : NoArguments());
}

ExtensionFunction::ResponseAction SessionsSetTabValueFunction::Run() {
  std::optional<api::sessions::SetTabValue::Params> params =
      api::sessions::SetTabValue::Params::Create(args());
  EXTENSION_FUNCTION_VALIDATE(params);
  EXTENSION_FUNCTION_VALIDATE(params->value.is_string());
  if (params->key.size() > firefox_session_values::kMaxKeySize) {
    return RespondNow(Error(kKeyTooLongError));
  }
  std::string error;
  content::WebContents* tab = FindTab(*this, params->tab_id, error);
  if (!tab) {
    return RespondNow(Error(std::move(error)));
  }
  firefox_session_values::SetTabValue(*tab, extension()->id(), params->key,
                                      params->value.GetString());
  return RespondNow(NoArguments());
}

ExtensionFunction::ResponseAction SessionsRemoveTabValueFunction::Run() {
  std::optional<api::sessions::RemoveTabValue::Params> params =
      api::sessions::RemoveTabValue::Params::Create(args());
  EXTENSION_FUNCTION_VALIDATE(params);
  std::string error;
  content::WebContents* tab = FindTab(*this, params->tab_id, error);
  if (!tab) {
    return RespondNow(Error(std::move(error)));
  }
  firefox_session_values::SetTabValue(*tab, extension()->id(), params->key,
                                      std::string());
  return RespondNow(NoArguments());
}

ExtensionFunction::ResponseAction SessionsGetWindowValueFunction::Run() {
  std::optional<api::sessions::GetWindowValue::Params> params =
      api::sessions::GetWindowValue::Params::Create(args());
  EXTENSION_FUNCTION_VALIDATE(params);
  std::string error;
  BrowserWindowInterface* window = FindWindow(*this, params->window_id, error);
  if (!window) {
    return RespondNow(Error(std::move(error)));
  }
  std::optional<base::Value> value =
      base::JSONReader::Read(firefox_session_values::GetWindowValue(
                                 *window, extension()->id(), params->key),
                             base::JSON_PARSE_RFC);
  return RespondNow(value ? WithArguments(std::move(*value)) : NoArguments());
}

ExtensionFunction::ResponseAction SessionsSetWindowValueFunction::Run() {
  std::optional<api::sessions::SetWindowValue::Params> params =
      api::sessions::SetWindowValue::Params::Create(args());
  EXTENSION_FUNCTION_VALIDATE(params);
  EXTENSION_FUNCTION_VALIDATE(params->value.is_string());
  if (params->key.size() > firefox_session_values::kMaxKeySize) {
    return RespondNow(Error(kKeyTooLongError));
  }
  std::string error;
  BrowserWindowInterface* window = FindWindow(*this, params->window_id, error);
  if (!window) {
    return RespondNow(Error(std::move(error)));
  }
  firefox_session_values::SetWindowValue(
      *window, extension()->id(), params->key, params->value.GetString());
  return RespondNow(NoArguments());
}

ExtensionFunction::ResponseAction SessionsRemoveWindowValueFunction::Run() {
  std::optional<api::sessions::RemoveWindowValue::Params> params =
      api::sessions::RemoveWindowValue::Params::Create(args());
  EXTENSION_FUNCTION_VALIDATE(params);
  std::string error;
  BrowserWindowInterface* window = FindWindow(*this, params->window_id, error);
  if (!window) {
    return RespondNow(Error(std::move(error)));
  }
  firefox_session_values::SetWindowValue(*window, extension()->id(),
                                         params->key, std::string());
  return RespondNow(NoArguments());
}

ExtensionFunction::ResponseAction SessionsForgetClosedTabFunction::Run() {
  std::optional<api::sessions::ForgetClosedTab::Params> params =
      api::sessions::ForgetClosedTab::Params::Create(args());
  EXTENSION_FUNCTION_VALIDATE(params);
  std::string error;
  if (!FindWindow(*this, params->window_id, error)) {
    return RespondNow(Error(std::move(error)));
  }
  std::optional<SessionID> id = ParseSessionId(params->session_id);
  if (!id) {
    return RespondNow(Error(InvalidSessionIdError(params->session_id)));
  }
  // Null in a private window, whose closed tabs Chromium doesn't keep.
  sessions::TabRestoreService* service =
      TabRestoreServiceFactory::GetForProfile(
          Profile::FromBrowserContext(browser_context()));
  if (!service ||
      std::ranges::none_of(service->entries(), [&id](const auto& entry) {
        return HasClosedTab(*entry, *id);
      })) {
    return RespondNow(
        Error(base::StrCat({"Could not find closed tab using sessionId ",
                            params->session_id, "."})));
  }
  service->RemoveEntryById(*id);
  return RespondNow(NoArguments());
}

ExtensionFunction::ResponseAction SessionsForgetClosedWindowFunction::Run() {
  std::optional<api::sessions::ForgetClosedWindow::Params> params =
      api::sessions::ForgetClosedWindow::Params::Create(args());
  EXTENSION_FUNCTION_VALIDATE(params);
  std::optional<SessionID> id = ParseSessionId(params->session_id);
  if (!id) {
    return RespondNow(Error(InvalidSessionIdError(params->session_id)));
  }
  sessions::TabRestoreService* service =
      TabRestoreServiceFactory::GetForProfile(
          Profile::FromBrowserContext(browser_context()));
  if (!service ||
      std::ranges::none_of(service->entries(), [&id](const auto& entry) {
        return entry->type == sessions::tab_restore::Type::WINDOW &&
               entry->id == *id;
      })) {
    return RespondNow(
        Error(base::StrCat({"Could not find closed window using sessionId ",
                            params->session_id, "."})));
  }
  service->RemoveEntryById(*id);
  return RespondNow(NoArguments());
}

int GetFirefoxClosedTabWindowId(ExtensionFunction& function,
                                const sessions::tab_restore::Tab& tab) {
  std::string error;
  if (FindWindow(function, tab.browser_id, error)) {
    return tab.browser_id;
  }
  WindowController* current = nullptr;
  return windows_util::GetControllerFromWindowID(
             &function, extension_misc::kCurrentWindowId,
             WindowController::kNoWindowFilter, &current, &error)
             ? current->GetWindowId()
             : extension_misc::kUnknownWindowId;
}

}  // namespace extensions
