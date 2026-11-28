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
// the locale's ICU name, "en_US", as Chromium reads it, or else the one of its
// language tag, "en-US", which Firefox reads too (Extension.sys.mjs's
// _promiseLocaleMap()). LoadMessageCatalogs() takes it for the default locale
// only: Chromium refuses to load an extension whose default_locale names such a
// folder, and never reads one of another locale.
base::FilePath FirefoxLocaleFolder(const base::FilePath& locales_path,
                                   const base::i18n::LanguageTag& locale);

}  // namespace extensions

#endif  // EXTENSIONS_COMMON_FIREFOX_LOCALE_FILES_H_
