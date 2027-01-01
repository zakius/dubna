// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#ifndef CHROME_BROWSER_UI_EXTENSIONS_FIREFOX_SEARCH_PROMPT_H_
#define CHROME_BROWSER_UI_EXTENSIONS_FIREFOX_SEARCH_PROMPT_H_

#include <string>

#include "base/functional/callback_forward.h"

class Profile;

namespace extensions {

class Extension;

// Firefox add-ons (dubna's webextensions/README.md): asks the user, as Firefox
// does, whether the search engine `new_engine` of `add_on` may take the place
// of the default one, `current_engine`. `agreed` runs on a click on Yes alone.
// Without a window of `profile`, nobody is asked.
void ShowFirefoxSearchPrompt(Profile& profile,
                             const Extension& add_on,
                             const std::u16string& current_engine,
                             const std::u16string& new_engine,
                             base::OnceClosure agreed);

}  // namespace extensions

#endif  // CHROME_BROWSER_UI_EXTENSIONS_FIREFOX_SEARCH_PROMPT_H_
