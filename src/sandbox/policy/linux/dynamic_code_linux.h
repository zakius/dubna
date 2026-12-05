// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#ifndef SANDBOX_POLICY_LINUX_DYNAMIC_CODE_LINUX_H_
#define SANDBOX_POLICY_LINUX_DYNAMIC_CODE_LINUX_H_

#include "sandbox/linux/bpf_dsl/bpf_dsl.h"

namespace sandbox::policy {

// For RendererProcessPolicy, in a renderer the browser started without JIT:
// one whose --js-flags have --jitless, which IsJitDisabledForSite gives, even
// if a later flag turns JIT back on. Its mmap, mmap2, mprotect and
// pkey_mprotect make no new executable memory: no executable anonymous
// mapping, no mapping both writable and executable, and no page made
// executable later. A call that would crashes the renderer. A library still
// loads: its file maps executable but never writable. A memfd's file mapping
// can still be executable, as Mojo needs memfd_create.

// Whether `sysno` is one of those calls, in such a renderer.
bool RestrictsDynamicCode(int sysno);

// The rule for such a call: a crash, or else `otherwise`, the policy's rule.
bpf_dsl::ResultExpr RestrictDynamicCode(int sysno,
                                        bpf_dsl::ResultExpr otherwise);

}  // namespace sandbox::policy

#endif  // SANDBOX_POLICY_LINUX_DYNAMIC_CODE_LINUX_H_
