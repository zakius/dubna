// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#include "sandbox/policy/linux/dynamic_code_linux.h"

#include <sys/mman.h>

#include <string>
#include <string_view>

#include "base/command_line.h"
#include "base/strings/string_split.h"
#include "sandbox/linux/seccomp-bpf-helpers/sigsys_handlers.h"
#include "sandbox/linux/seccomp-bpf-helpers/syscall_sets.h"
#include "sandbox/linux/system_headers/linux_syscalls.h"

namespace sandbox::policy {

using bpf_dsl::AllOf;
using bpf_dsl::AnyOf;
using bpf_dsl::Arg;
using bpf_dsl::BoolExpr;
using bpf_dsl::If;
using bpf_dsl::ResultExpr;

namespace {

bool StartedJitless() {
  std::string flags =
      base::CommandLine::ForCurrentProcess()->GetSwitchValueASCII("js-flags");
  for (std::string_view flag : base::SplitStringPiece(
           flags, ",", base::TRIM_WHITESPACE, base::SPLIT_WANT_NONEMPTY)) {
    if (flag == "--jitless") {
      return true;
    }
  }
  return false;
}

}  // namespace

bool RestrictsDynamicCode(int sysno) {
  bool call = SyscallSets::IsMmap(sysno) || sysno == __NR_mprotect ||
              sysno == __NR_pkey_mprotect;
  return call && StartedJitless();
}

ResultExpr RestrictDynamicCode(int sysno, ResultExpr otherwise) {
  // The same argument in all four calls.
  const Arg<int> prot(2);
  const BoolExpr executable = (prot & PROT_EXEC) == PROT_EXEC;
  if (!SyscallSets::IsMmap(sysno)) {
    return If(executable, CrashSIGSYS()).Else(otherwise);
  }
  const Arg<int> flags(3);
  const BoolExpr anonymous = (flags & MAP_ANONYMOUS) == MAP_ANONYMOUS;
  const BoolExpr writable = (prot & PROT_WRITE) == PROT_WRITE;
  return If(AllOf(executable, AnyOf(anonymous, writable)), CrashSIGSYS())
      .Else(otherwise);
}

}  // namespace sandbox::policy
