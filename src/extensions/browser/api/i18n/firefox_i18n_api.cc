// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#include "extensions/browser/api/i18n/firefox_i18n_api.h"

#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "base/i18n/language_tag.h"
#include "base/i18n/tag_converters.h"
#include "build/build_config.h"
#include "extensions/common/api/i18n.h"

#if BUILDFLAG(IS_WIN)
#include <windows.foundation.collections.h>
#include <windows.system.userprofile.h>
#include <wrl/client.h>

#include "base/i18n/win/preferred_languages.h"
#include "base/win/core_winrt_util.h"
#include "base/win/scoped_hstring.h"
#include "third_party/icu/source/common/unicode/locid.h"
#elif BUILDFLAG(IS_ANDROID)
#include "base/android/jni_android.h"
#include "base/strings/string_split.h"

// Must come after all headers that specialize FromJniType() / ToJniType().
#include "base/base_jni/LocaleUtils_jni.h"
#else
#include <memory>

#include "base/environment.h"
#include "base/strings/cstring_view.h"
#include "base/strings/strcat.h"
#include "base/strings/string_util.h"
#endif

namespace extensions {

namespace {

// Adds `locale` to `languages` as a BCP 47 tag, if it is one.
void AddLanguage(std::string_view locale, std::vector<std::string>& languages) {
  if (std::optional<base::i18n::LanguageTag> tag =
          base::i18n::GetLanguageTagFromString(locale)) {
    languages.emplace_back(tag->tag_string());
  }
}

#if BUILDFLAG(IS_WIN)
// The language list of Windows' settings, in the user's order. Gecko gives a
// language without a region ("ja") its likely one.
void AddWindowsLanguageList(std::vector<std::string>& languages) {
  Microsoft::WRL::ComPtr<
      ABI::Windows::System::UserProfile::IGlobalizationPreferencesStatics>
      preferences;
  Microsoft::WRL::ComPtr<
      ABI::Windows::Foundation::Collections::IVectorView<HSTRING>>
      list;
  uint32_t count = 0;
  if (FAILED((base::win::GetActivationFactory<
              ABI::Windows::System::UserProfile::
                  IGlobalizationPreferencesStatics,
              RuntimeClass_Windows_System_UserProfile_GlobalizationPreferences>(
          &preferences))) ||
      FAILED(preferences->get_Languages(&list)) ||
      FAILED(list->get_Size(&count))) {
    return;
  }
  for (uint32_t i = 0; i < count; ++i) {
    HSTRING language;
    if (FAILED(list->GetAt(i, &language))) {
      continue;
    }
    std::string tag = base::win::ScopedHString(language).GetAsUTF8();
    if (tag.find('-') == std::string::npos) {
      UErrorCode error = U_ZERO_ERROR;
      icu::Locale likely(tag.c_str());
      likely.addLikelySubtags(error);
      if (U_SUCCESS(error) && *likely.getCountry()) {
        tag = tag + "-" + likely.getCountry();
      }
    }
    AddLanguage(tag, languages);
  }
}
#endif

// The system's languages as Gecko's OS preferences read them
// (intl/locale/*/OSPreferences_*.cpp). Chromium's own UI language reads other
// sources, such as LANGUAGE on Linux, so it can't stand in for them.
std::vector<std::string> ReadSystemLanguages() {
  std::vector<std::string> languages;
#if BUILDFLAG(IS_WIN)
  AddWindowsLanguageList(languages);
  if (!languages.empty()) {
    return languages;
  }
  // The languages of Windows' own UI.
  for (const base::i18n::LanguageTag& tag :
       base::i18n::GetUserPreferredUILanguageList()) {
    AddLanguage(tag.tag_string(), languages);
  }
#elif BUILDFLAG(IS_ANDROID)
  // The system's locale list, which Chromium's LocaleUtils gives as BCP 47
  // tags separated by commas.
  JNIEnv* env = base::android::AttachCurrentThread();
  std::string list = Java_LocaleUtils_getDefaultLocaleListString(env);
  for (std::string_view locale : base::SplitStringPiece(
           list, ",", base::TRIM_WHITESPACE, base::SPLIT_WANT_NONEMPTY)) {
    AddLanguage(locale, languages);
  }
#else
  // On Linux, ICU's default locale, which Gecko leaves as ICU finds it: the
  // first of LC_ALL, LC_MESSAGES and LANG that is set, without its codeset
  // ("en_US.UTF-8" is en-US), or C. Chromium sets ICU's default locale to its
  // UI language, so this reads the variables itself.
  static constexpr base::cstring_view kVariables[] = {"LC_ALL", "LC_MESSAGES",
                                                      "LANG"};
  std::unique_ptr<base::Environment> environment = base::Environment::Create();
  std::string value;
  for (base::cstring_view name : kVariables) {
    value = environment->GetVar(name).value_or("");
    if (!value.empty()) {
      break;
    }
  }
  const std::string_view locale =
      std::string_view(value).substr(0, value.find_first_of(".@"));
  const size_t at = value.find('@');
  const std::string modifier =
      at == std::string::npos ? "" : value.substr(at + 1);
  if (locale.empty() || locale == "C" || locale == "POSIX") {
    languages.push_back("en-US-posix");
  } else if (modifier.empty()) {
    AddLanguage(locale, languages);
  } else if (locale.contains('_') && modifier.size() >= 4 &&
             modifier.size() <= 8) {
    // "ca_ES@valencia" is ca-ES-valencia. Gecko reads no language from a
    // shorter or longer modifier, or one without a region.
    AddLanguage(locale, languages);
    if (!languages.empty()) {
      languages.back() =
          base::StrCat({languages.back(), "-", base::ToLowerASCII(modifier)});
    }
  }
#endif
  return languages;
}

}  // namespace

ExtensionFunction::ResponseAction
I18nGetPreferredSystemLanguagesFunction::Run() {
  std::vector<std::string> languages = ReadSystemLanguages();
  // Gecko's OS preferences give en-US when they read no language.
  if (languages.empty()) {
    languages.push_back("en-US");
  }
  return RespondNow(ArgumentList(
      api::i18n::GetPreferredSystemLanguages::Results::Create(languages)));
}

}  // namespace extensions
