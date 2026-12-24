// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#include <string>
#include <utility>

#include "base/functional/callback.h"
#include "components/translate/content/browser/content_translate_driver.h"
#include "mojo/public/cpp/bindings/callback_helpers.h"

namespace translate {

void ContentTranslateDriver::DetectFirefoxLanguage(
    base::OnceCallback<void(const std::string&)> callback) {
  auto page = translate_agents_.find(active_page_seq_no_);
  if (page == translate_agents_.end() || !page->second.main_agent.is_bound()) {
    std::move(callback).Run(std::string());
    return;
  }
  page->second.main_agent->DetectFirefoxLanguage(
      mojo::WrapCallbackWithDefaultInvokeIfNotRun(std::move(callback),
                                                  std::string()));
}

}  // namespace translate
