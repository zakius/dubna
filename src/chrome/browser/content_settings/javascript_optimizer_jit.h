// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#ifndef CHROME_BROWSER_CONTENT_SETTINGS_JAVASCRIPT_OPTIMIZER_JIT_H_
#define CHROME_BROWSER_CONTENT_SETTINGS_JAVASCRIPT_OPTIMIZER_JIT_H_

class GURL;
class HostContentSettingsMap;

namespace javascript_optimizer_jit {

// For ChromeContentBrowserClient::IsJitDisabledForSite: the JavaScript
// optimizer setting's Block runs a site without JIT, not only without the
// optimizing compilers, and its renderer then gets no executable memory
// (sandbox/policy/linux/dynamic_code_linux.h). True when the user's setting
// blocks the site, or with an empty `site_url`, a process shared by sites,
// when the user's default does. A Block that a policy or the OS sets keeps
// Chromium's meaning: no optimizing compilers. Non-web schemes, such as
// chrome://, keep their JIT.
bool IsJitOffForSite(HostContentSettingsMap* map, const GURL& site_url);

}  // namespace javascript_optimizer_jit

#endif  // CHROME_BROWSER_CONTENT_SETTINGS_JAVASCRIPT_OPTIMIZER_JIT_H_
