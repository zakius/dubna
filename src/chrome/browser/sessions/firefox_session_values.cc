// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#include "chrome/browser/sessions/firefox_session_values.h"

#include "base/callback_list.h"
#include "base/functional/bind.h"
#include "base/no_destructor.h"
#include "base/strings/strcat.h"
#include "base/strings/string_number_conversions.h"
#include "base/strings/string_util.h"
#include "chrome/browser/profiles/profile.h"
#include "chrome/browser/sessions/session_service.h"
#include "chrome/browser/sessions/session_service_factory.h"
#include "chrome/browser/ui/browser_window/public/browser_window_interface.h"
#include "components/sessions/content/session_tab_helper.h"
#include "components/sessions/core/session_id.h"
#include "content/public/browser/web_contents.h"
#include "content/public/browser/web_contents_observer.h"
#include "content/public/browser/web_contents_user_data.h"

namespace firefox_session_values {

namespace {

// The most that an entry holds, its name included. The session's file takes
// less than 64 KB, and gives up what follows a longer entry when it is read.
constexpr size_t kEntrySize = 60 * 1024;
static_assert(kMaxKeySize < kEntrySize / 2);

// JSON by "<extension ID>:<the add-on's key>".
using Values = std::map<std::string, std::string>;

class TabValues : public content::WebContentsObserver,
                  public content::WebContentsUserData<TabValues> {
 public:
  ~TabValues() override = default;

  // content::WebContentsObserver:
  void DidCloneToNewWebContents(
      content::WebContents* old_web_contents,
      content::WebContents* new_web_contents) override {
    CopyTabValues(*old_web_contents, *new_web_contents);
  }

  Values values;

 private:
  friend class content::WebContentsUserData<TabValues>;
  explicit TabValues(content::WebContents* contents)
      : content::WebContentsObserver(contents),
        content::WebContentsUserData<TabValues>(*contents) {}

  WEB_CONTENTS_USER_DATA_KEY_DECL();
};

WEB_CONTENTS_USER_DATA_KEY_IMPL(TabValues);

struct WindowValues {
  Values values;
  base::CallbackListSubscription closed;
};

std::map<SessionID, WindowValues>& AllWindowValues() {
  static base::NoDestructor<std::map<SessionID, WindowValues>> windows;
  return *windows;
}

Values& ValuesOfTab(content::WebContents& tab) {
  TabValues::CreateForWebContents(&tab);
  return TabValues::FromWebContents(&tab)->values;
}

Values& ValuesOfWindow(BrowserWindowInterface& window) {
  auto [it, inserted] = AllWindowValues().try_emplace(window.GetSessionID());
  if (inserted) {
    it->second.closed = window.RegisterBrowserDidClose(
        base::BindRepeating([](BrowserWindowInterface* closed) {
          AllWindowValues().erase(closed->GetSessionID());
        }));
  }
  return it->second.values;
}

std::string NameOf(std::string_view extension_id, std::string_view key) {
  return base::StrCat({extension_id, ":", key});
}

std::string Get(const Values& values, const std::string& name) {
  auto it = values.find(name);
  return it == values.end() ? std::string() : it->second;
}

std::string PartKey(size_t part, std::string_view name) {
  return base::StrCat(
      {"firefox-value-", base::NumberToString(part), ":", name});
}

void AddParts(const std::string& name,
              const std::string& json,
              ExtraData& extra_data) {
  const size_t part_size = kEntrySize - name.size();
  for (size_t part = 0; part * part_size < json.size(); ++part) {
    extra_data[PartKey(part, name)] = json.substr(part * part_size, part_size);
  }
}

ExtraData ToExtraData(const Values& values) {
  ExtraData extra_data;
  for (const auto& [name, json] : values) {
    AddParts(name, json, extra_data);
  }
  return extra_data;
}

Values FromExtraData(const ExtraData& extra_data) {
  Values values;
  const std::string first_part = PartKey(0, "");
  for (const auto& [part_key, data] : extra_data) {
    // Extra data can't be removed from the session, so an empty part is none.
    if (!base::StartsWith(part_key, first_part) || data.empty()) {
      continue;
    }
    const std::string name = part_key.substr(first_part.size());
    std::string& json = values[name];
    json = data;
    for (size_t part = 1;; ++part) {
      auto it = extra_data.find(PartKey(part, name));
      if (it == extra_data.end() || it->second.empty()) {
        break;
      }
      json += it->second;
    }
  }
  return values;
}

// Sets `name` in `values`, and returns the extra data to save for it.
ExtraData Set(Values& values,
              const std::string& name,
              const std::string& json) {
  ExtraData changes;
  AddParts(name, Get(values, name), changes);
  for (auto& [part_key, data] : changes) {
    data.clear();
  }
  AddParts(name, json, changes);
  if (json.empty()) {
    values.erase(name);
  } else {
    values[name] = json;
  }
  return changes;
}

void SaveWindow(BrowserWindowInterface& window, const ExtraData& extra_data) {
  SessionService* service =
      SessionServiceFactory::GetForProfileIfExisting(window.GetProfile());
  if (!service) {
    return;
  }
  for (const auto& [part_key, data] : extra_data) {
    service->AddWindowExtraData(window.GetSessionID(), part_key.c_str(), data);
  }
}

}  // namespace

std::string GetTabValue(const content::WebContents& tab,
                        std::string_view extension_id,
                        std::string_view key) {
  const TabValues* values = TabValues::FromWebContents(&tab);
  return values ? Get(values->values, NameOf(extension_id, key))
                : std::string();
}

std::string GetWindowValue(const BrowserWindowInterface& window,
                           std::string_view extension_id,
                           std::string_view key) {
  auto it = AllWindowValues().find(window.GetSessionID());
  return it == AllWindowValues().end()
             ? std::string()
             : Get(it->second.values, NameOf(extension_id, key));
}

void SetTabValue(content::WebContents& tab,
                 std::string_view extension_id,
                 std::string_view key,
                 const std::string& json) {
  const ExtraData changes =
      Set(ValuesOfTab(tab), NameOf(extension_id, key), json);
  SessionService* service = SessionServiceFactory::GetForProfileIfExisting(
      Profile::FromBrowserContext(tab.GetBrowserContext()));
  if (!service) {
    return;
  }
  for (const auto& [part_key, data] : changes) {
    service->AddTabExtraData(
        sessions::SessionTabHelper::IdForWindowContainingTab(&tab),
        sessions::SessionTabHelper::IdForTab(&tab), part_key.c_str(), data);
  }
}

void SetWindowValue(BrowserWindowInterface& window,
                    std::string_view extension_id,
                    std::string_view key,
                    const std::string& json) {
  SaveWindow(window,
             Set(ValuesOfWindow(window), NameOf(extension_id, key), json));
}

ExtraData GetTabExtraData(const content::WebContents& tab) {
  const TabValues* values = TabValues::FromWebContents(&tab);
  return values ? ToExtraData(values->values) : ExtraData();
}

ExtraData GetWindowExtraData(const BrowserWindowInterface& window) {
  auto it = AllWindowValues().find(window.GetSessionID());
  return it == AllWindowValues().end() ? ExtraData()
                                       : ToExtraData(it->second.values);
}

void RestoreTab(content::WebContents& tab, const ExtraData& extra_data) {
  Values values = FromExtraData(extra_data);
  if (!values.empty()) {
    ValuesOfTab(tab) = std::move(values);
  }
}

void RestoreWindow(BrowserWindowInterface& window,
                   const ExtraData& extra_data) {
  const Values values = FromExtraData(extra_data);
  if (values.empty()) {
    return;
  }
  // The session is restored into a window that is open already, if there is
  // one, and that window can have values of its own.
  Values& window_values = ValuesOfWindow(window);
  for (const auto& [name, json] : values) {
    window_values[name] = json;
  }
  SaveWindow(window, ToExtraData(values));
}

void CopyTabValues(const content::WebContents& from, content::WebContents& to) {
  if (const TabValues* values = TabValues::FromWebContents(&from)) {
    ValuesOfTab(to) = values->values;
  }
}

}  // namespace firefox_session_values
