// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#ifndef EXTENSIONS_COMMON_USER_SCRIPT_ORIGIN_H_
#define EXTENSIONS_COMMON_USER_SCRIPT_ORIGIN_H_

class GURL;

namespace extensions {

class UserScript;

// Whether `script` can match a page of `url`'s origin: UserScript::MatchesURL()
// for any path, without the script's exclusions. For the scripts of every
// extension, not only of Firefox add-ons.
//
// ScriptInjectionTracker asks this to know which extensions' scripts may speak
// for a page's process, and the browser ends a process that speaks for another
// one. So this must hold for each script that the renderer runs, whose page may
// change its path (history.pushState()) before the script does. A script that
// can't match the origin must not count, or a taken-over process could speak
// for its extension.
bool UserScriptMayMatchOrigin(const UserScript& script, const GURL& url);

}  // namespace extensions

#endif  // EXTENSIONS_COMMON_USER_SCRIPT_ORIGIN_H_
