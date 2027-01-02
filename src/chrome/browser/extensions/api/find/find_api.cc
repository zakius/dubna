// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#include "chrome/browser/extensions/api/find/find_api.h"

#include <algorithm>
#include <map>
#include <optional>
#include <string_view>
#include <utility>

#include "base/barrier_callback.h"
#include "base/functional/bind.h"
#include "base/functional/callback_helpers.h"
#include "base/json/json_writer.h"
#include "base/numerics/clamped_math.h"
#include "base/strings/strcat.h"
#include "base/strings/string_number_conversions.h"
#include "base/strings/utf_string_conversions.h"
#include "chrome/browser/extensions/api/find/find_plain_characters.h"
#include "chrome/browser/extensions/api/find/find_script.h"
#include "chrome/browser/extensions/extension_tab_util.h"
#include "chrome/browser/profiles/profile.h"
#include "chrome/browser/ui/browser_window/public/browser_window_interface.h"
#include "chrome/browser/ui/browser_window/public/browser_window_interface_iterator.h"
#include "chrome/common/chrome_isolated_world_ids.h"
#include "chrome/common/extensions/api/find.h"
#include "components/tabs/public/tab_interface.h"
#include "content/public/browser/document_user_data.h"
#include "content/public/browser/render_frame_host.h"
#include "content/public/browser/web_contents.h"
#include "extensions/browser/extension_util.h"
#include "extensions/common/constants.h"
#include "extensions/common/extension.h"
#include "extensions/common/permissions/permissions_data.h"
#include "mojo/public/cpp/bindings/callback_helpers.h"
#include "url/gurl.h"
#include "url/origin.h"
#include "url/url_constants.h"

// Follows Firefox's browser/components/extensions/parent/ext-find.js.

namespace extensions {

namespace {

constexpr char kNoResultsError[] = "no search results to highlight";

// The matches of a page's last find.find(), by any add-on: how many each frame
// has. The frames keep the matches themselves.
class LastResults : public content::DocumentUserData<LastResults> {
 public:
  ~LastResults() override = default;

  struct Frame {
    content::WeakDocumentPtr document;
    int count;
  };
  std::vector<Frame> frames;

 private:
  explicit LastResults(content::RenderFrameHost* page)
      : DocumentUserData(page) {}

  friend content::DocumentUserData<LastResults>;
  DOCUMENT_USER_DATA_KEY_DECL();
};

DOCUMENT_USER_DATA_KEY_IMPL(LastResults);

std::string UnableToSearchError(int tab_id) {
  return base::StrCat({"Unable to search: ", base::NumberToString(tab_id)});
}

std::string InvalidTabError(int tab_id) {
  return base::StrCat({"Invalid tab ID: ", base::NumberToString(tab_id)});
}

// The tab `tab_id`, or the active tab of the last window the user was in, be it
// a private one. Null if there is none.
content::WebContents* FindTab(const ExtensionFunction& function,
                              std::optional<int> tab_id) {
  content::BrowserContext* context = function.browser_context();
  content::WebContents* contents = nullptr;
  // As in Firefox, 0 is no ID.
  if (tab_id.value_or(0)) {
    ExtensionTabUtil::GetTabById(*tab_id, context, /*include_incognito=*/true,
                                 &contents);
    return contents;
  }
  // By activation: this wants the window that the user sees.
  ForEachCurrentBrowserWindowInterfaceOrderedByActivation(
      [&](BrowserWindowInterface* window) {
        tabs::TabInterface* const tab = window->GetActiveTabInterface();
        if (window->GetType() == BrowserWindowInterface::TYPE_DEVTOOLS ||
            !tab ||
            !window->GetProfile()->IsSameOrParent(
                Profile::FromBrowserContext(context))) {
          return true;
        }
        contents = tab->GetContents();
        return false;
      });
  return contents;
}

bool IsHiddenPrivateTab(const ExtensionFunction& function,
                        content::WebContents& tab) {
  return tab.GetBrowserContext() != function.browser_context() &&
         !function.include_incognito_information();
}

bool CanSearch(const ExtensionFunction& function,
               content::RenderFrameHost& frame) {
  if (!frame.IsRenderFrameLive() || frame.IsErrorDocument()) {
    return false;
  }
  GURL url = frame.GetLastCommittedURL();
  if (!url.SchemeIsHTTPOrHTTPS() && !url.SchemeIsFile() &&
      !url.SchemeIs(kExtensionScheme)) {
    // about:blank, about:srcdoc, data: and blob: belong to the page that made
    // them.
    url = frame.GetLastCommittedOrigin()
              .GetTupleOrPrecursorTupleIfOpaque()
              .GetURL();
  }
  const Extension& extension = *function.extension();
  if (url.SchemeIs(kExtensionScheme)) {
    return url::Origin::Create(url) == extension.origin();
  }
  if (url.SchemeIsFile()) {
    return util::AllowFileAccess(extension.id(), function.browser_context());
  }
  const PermissionsData& permissions = *extension.permissions_data();
  return url.SchemeIsHTTPOrHTTPS() &&
         !permissions.IsRestrictedUrl(url, /*error=*/nullptr) &&
         !permissions.IsPolicyBlockedHost(url);
}

// The tab's frames, each before its children.
std::vector<FirefoxFindFrame> GetFrames(const ExtensionFunction& function,
                                        content::WebContents& tab) {
  // ForEachRenderFrameHost() goes level by level.
  std::map<content::RenderFrameHost*, std::vector<content::RenderFrameHost*>>
      children;
  tab.GetPrimaryMainFrame()->ForEachRenderFrameHost(
      [&children](content::RenderFrameHost* frame) {
        if (content::RenderFrameHost* parent = frame->GetParent()) {
          children[parent].push_back(frame);
        }
      });

  std::vector<FirefoxFindFrame> frames;
  const auto add = [&](const auto& add, content::RenderFrameHost& frame,
                       int parent, int child_index) -> void {
    const int place = static_cast<int>(frames.size());
    frames.push_back({frame.GetWeakDocumentPtr(), parent, child_index,
                      CanSearch(function, frame)});
    int index = 0;
    for (content::RenderFrameHost* child : children[&frame]) {
      add(add, *child, place, index++);
    }
  };
  add(add, *tab.GetPrimaryMainFrame(), -1, 0);
  return frames;
}

// Runs find_script.h in `frame`. `callback` gets none if the document goes.
void RunScript(content::RenderFrameHost& frame,
               std::string_view action,
               const base::DictValue& params,
               base::OnceCallback<void(base::Value)> callback) {
  frame.ExecuteJavaScriptInIsolatedWorld(
      base::UTF8ToUTF16(
          base::StrCat({"(", kFindScript, ")('", action, "', ",
                        base::WriteJson(params).value_or("{}"), ")"})),
      mojo::WrapCallbackWithDefaultInvokeIfNotRun(std::move(callback),
                                                  base::Value()),
      ISOLATED_WORLD_ID_CHROME_INTERNAL);
}

struct Offset {
  double x = 0;
  double y = 0;
};

Offset ToOffset(const base::DictValue* point) {
  return point ? Offset{point->FindDouble("x").value_or(0),
                        point->FindDouble("y").value_or(0)}
               : Offset();
}

// Moves the rectangles of a frame's matches.
void MoveRects(base::ListValue& rect_data, const Offset& offset) {
  for (base::Value& match : rect_data) {
    base::ListValue* const rects =
        match.is_dict()
            ? match.GetDict().FindListByDottedPath("rectsAndTexts.rectList")
            : nullptr;
    if (!rects) {
      continue;
    }
    for (base::Value& value : *rects) {
      base::DictValue* const rect = value.GetIfDict();
      if (!rect) {
        continue;
      }
      for (const char* side : {"left", "right"}) {
        rect->Set(side, rect->FindDouble(side).value_or(0) + offset.x);
      }
      for (const char* side : {"top", "bottom"}) {
        rect->Set(side, rect->FindDouble(side).value_or(0) + offset.y);
      }
    }
  }
}

}  // namespace

FindFindFunction::FindFindFunction() = default;
FindFindFunction::~FindFindFunction() = default;

ExtensionFunction::ResponseAction FindFindFunction::Run() {
  std::optional<api::find::Find::Params> params =
      api::find::Find::Params::Create(args());
  EXTENSION_FUNCTION_VALIDATE(params);
  const api::find::FindParams options =
      params->params ? std::move(*params->params) : api::find::FindParams();

  content::WebContents* const tab = FindTab(*this, options.tab_id);
  if (!tab) {
    return RespondNow(Error(InvalidTabError(options.tab_id.value_or(-1))));
  }
  frames_ = GetFrames(*this, *tab);
  if (IsHiddenPrivateTab(*this, *tab) || !frames_[0].allowed) {
    return RespondNow(
        Error(UnableToSearchError(ExtensionTabUtil::GetTabId(tab))));
  }

  include_range_data_ = options.include_range_data.value_or(false);
  include_rect_data_ = options.include_rect_data.value_or(false);
  const base::DictValue script_params =
      base::DictValue()
          .Set("queryphrase", params->queryphrase)
          .Set("caseSensitive", options.case_sensitive.value_or(false))
          .Set("matchDiacritics", options.match_diacritics.value_or(false))
          .Set("plain", kFindPlainCharacters)
          .Set("entireWord", options.entire_word.value_or(false))
          .Set("includeRangeData", include_range_data_)
          .Set("includeRectData", include_rect_data_);

  content::RenderFrameHost& page = *tab->GetPrimaryMainFrame();
  LastResults::DeleteForCurrentDocument(&page);
  const auto done = base::BarrierCallback<std::pair<size_t, base::Value>>(
      frames_.size(), base::BindOnce(&FindFindFunction::OnSearched, this,
                                     page.GetWeakDocumentPtr()));
  for (size_t i = 0; i < frames_.size(); ++i) {
    auto answer = base::BindOnce(
        [](size_t place, base::Value result) {
          return std::make_pair(place, std::move(result));
        },
        i);
    if (frames_[i].allowed) {
      RunScript(*frames_[i].document.AsRenderFrameHostIfValid(), "find",
                script_params, std::move(answer).Then(done));
    } else {
      done.Run({i, base::Value()});
    }
  }
  return did_respond() ? AlreadyResponded() : RespondLater();
}

void FindFindFunction::OnSearched(
    content::WeakDocumentPtr page,
    std::vector<std::pair<size_t, base::Value>> results) {
  std::vector<base::DictValue> by_frame(frames_.size());
  for (auto& [place, result] : results) {
    if (result.is_dict()) {
      by_frame[place] = std::move(result).TakeDict();
    }
  }

  std::vector<LastResults::Frame> last_results;
  std::vector<Offset> offsets(frames_.size());
  base::ListValue range_data;
  base::ListValue rect_data;
  int count = 0;
  // Counts only the frames that have matches.
  int frame_pos = -1;
  for (size_t i = 0; i < frames_.size(); ++i) {
    base::DictValue& result = by_frame[i];
    if (include_rect_data_) {
      if (const int parent = frames_[i].parent; parent == -1) {
        // Firefox's rectangles are relative to the page, not the window.
        offsets[i] = ToOffset(result.FindDict("scroll"));
      } else {
        const base::ListValue* const in_parent =
            by_frame[parent].FindList("frames");
        const size_t child = static_cast<size_t>(frames_[i].child_index);
        const Offset offset = ToOffset(in_parent && child < in_parent->size()
                                           ? (*in_parent)[child].GetIfDict()
                                           : nullptr);
        offsets[i] = {offsets[parent].x + offset.x,
                      offsets[parent].y + offset.y};
      }
    }

    // From the page's process, as all of `result`, which may lie.
    const int frame_count = std::max(result.FindInt("count").value_or(0), 0);
    if (frames_[i].allowed) {
      last_results.push_back({frames_[i].document, frame_count});
    }
    if (!frame_count) {
      continue;
    }
    count = base::ClampAdd(count, frame_count);
    ++frame_pos;
    if (base::ListValue* const ranges = result.FindList("rangeData")) {
      for (base::Value& range : *ranges) {
        if (range.is_dict()) {
          range.GetDict().Set("framePos", frame_pos);
          range_data.Append(std::move(range));
        }
      }
    }
    if (base::ListValue* const rects = result.FindList("rectData")) {
      MoveRects(*rects, offsets[i]);
      for (base::Value& rect : *rects) {
        rect_data.Append(std::move(rect));
      }
    }
  }

  if (content::RenderFrameHost* const frame = page.AsRenderFrameHostIfValid()) {
    LastResults::GetOrCreateForCurrentDocument(frame)->frames =
        std::move(last_results);
  }
  base::DictValue answer;
  answer.Set("count", count);
  if (include_range_data_) {
    answer.Set("rangeData", std::move(range_data));
  }
  if (include_rect_data_) {
    answer.Set("rectData", std::move(rect_data));
  }
  Respond(WithArguments(std::move(answer)));
}

ExtensionFunction::ResponseAction FindHighlightResultsFunction::Run() {
  std::optional<api::find::HighlightResults::Params> params =
      api::find::HighlightResults::Params::Create(args());
  EXTENSION_FUNCTION_VALIDATE(params);
  const api::find::HighlightParams options = params->params
                                                 ? std::move(*params->params)
                                                 : api::find::HighlightParams();

  content::WebContents* const tab = FindTab(*this, options.tab_id);
  if (!tab) {
    return RespondNow(Error(InvalidTabError(options.tab_id.value_or(-1))));
  }
  content::RenderFrameHost& page = *tab->GetPrimaryMainFrame();
  if (IsHiddenPrivateTab(*this, *tab) || !CanSearch(*this, page)) {
    return RespondNow(
        Error(UnableToSearchError(ExtensionTabUtil::GetTabId(tab))));
  }
  LastResults* const last = LastResults::GetForCurrentDocument(&page);
  if (!last || last->frames.empty()) {
    return RespondNow(Error(kNoResultsError));
  }

  int count = 0;
  for (const LastResults::Frame& frame : last->frames) {
    count = base::ClampAdd(count, frame.count);
  }
  int index = options.range_index.value_or(-1);
  std::string error;
  if (!count) {
    error = kNoResultsError;
  } else if (index >= count) {
    error = "index supplied was out of range";
  }
  const auto done = base::BarrierCallback<base::Value>(
      last->frames.size(),
      base::BindOnce(&FindHighlightResultsFunction::OnHighlighted, this,
                     std::move(error)));
  // The index counts through all frames. The others lose their highlight.
  for (const LastResults::Frame& frame : last->frames) {
    base::DictValue script_params;
    script_params.Set("noScroll", options.no_scroll.value_or(false));
    bool highlight = !options.range_index;
    if (options.range_index) {
      highlight = index >= 0 && index < frame.count;
      if (highlight) {
        script_params.Set("rangeIndex", index);
      }
      index -= frame.count;
    }
    if (content::RenderFrameHost* const host =
            frame.document.AsRenderFrameHostIfValid();
        host && host->IsRenderFrameLive()) {
      RunScript(*host, highlight ? "highlight" : "clear", script_params, done);
    } else {
      done.Run(base::Value());
    }
  }
  return did_respond() ? AlreadyResponded() : RespondLater();
}

void FindHighlightResultsFunction::OnHighlighted(
    std::string error,
    std::vector<base::Value> results) {
  Respond(error.empty() ? NoArguments() : Error(std::move(error)));
}

ExtensionFunction::ResponseAction FindRemoveHighlightingFunction::Run() {
  std::optional<api::find::RemoveHighlighting::Params> params =
      api::find::RemoveHighlighting::Params::Create(args());
  EXTENSION_FUNCTION_VALIDATE(params);
  content::WebContents* const tab = FindTab(*this, params->tab_id);
  if (!tab || IsHiddenPrivateTab(*this, *tab)) {
    return RespondNow(Error(InvalidTabError(
        params->tab_id.value_or(tab ? ExtensionTabUtil::GetTabId(tab) : -1))));
  }
  for (const FirefoxFindFrame& frame : GetFrames(*this, *tab)) {
    if (frame.allowed) {
      RunScript(*frame.document.AsRenderFrameHostIfValid(), "clear",
                base::DictValue(), base::DoNothing());
    }
  }
  return RespondNow(NoArguments());
}

}  // namespace extensions
