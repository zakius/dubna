// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#ifndef EXTENSIONS_COMMON_FIREFOX_LOCALE_FILES_H_
#define EXTENSIONS_COMMON_FIREFOX_LOCALE_FILES_H_

#include <string>

#include "base/files/file_path.h"

namespace base {
class Value;
namespace i18n {
class LanguageTag;
}
}  // namespace base

namespace extensions {

// Firefox add-ons (dubna's webextensions/README.md): the text that a message's
// placeholder puts in for $name$, as Firefox's LocaleData.addLocale() reads it
// (ExtensionCommon.sys.mjs). A placeholder that isn't an object, or has no
// "content", gives nothing; a content that isn't a string gives the text
// JavaScript makes of it, so ["Accepted"] gives "Accepted". Chromium refuses
// to load an add-on with such a placeholder.
std::string FirefoxPlaceholderContent(const base::Value& placeholder);

// The folder of `locale` in `locales_path`, the _locales folder: the one of
// the locale's ICU name, "pt_BR", as Chromium reads it, or else one whose name
// is its language tag, "pt-BR", with either separator and in any case, as
// Firefox reads it (Extension.sys.mjs's _promiseLocaleMap(), and its choice
// among those locales, which ignores case). Empty without such a folder. Only
// for a Firefox add-on (GzippedMessagesPermission::kFirefoxAddOn): Chromium
// ignores the second kind.
base::FilePath FirefoxLocaleFolder(const base::FilePath& locales_path,
                                   const base::i18n::LanguageTag& locale);

// The folder in `locales_path` that a Firefox add-on's `default_locale` names:
// the one with that name, or else FirefoxLocaleFolder()'s. Empty without one.
base::FilePath FirefoxDefaultLocaleFolder(const base::FilePath& locales_path,
                                          const std::string& default_locale);

}  // namespace extensions

#endif  // EXTENSIONS_COMMON_FIREFOX_LOCALE_FILES_H_
