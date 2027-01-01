// Copyright 2027 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#include "chrome/browser/extensions/api/messaging/firefox_native_host_exit.h"

#include <utility>

#include "base/functional/bind.h"
#include "base/location.h"
#include "base/process/process.h"
#include "base/task/task_traits.h"
#include "base/task/thread_pool.h"
#include "base/time/time.h"
#include "build/build_config.h"

#if BUILDFLAG(IS_POSIX)
#include <signal.h>
#endif

namespace extensions {

namespace {

// Firefox's GRACEFUL_SHUTDOWN_TIME.
constexpr base::TimeDelta kExitTime = base::Seconds(3);

void WaitAndKill(base::Process process) {
  if (!process.WaitForExitWithTimeout(kExitTime, /*exit_code=*/nullptr)) {
#if BUILDFLAG(IS_POSIX)
    // Not Terminate(), whose SIGTERM an application may ignore too.
    kill(process.Handle(), SIGKILL);
    process.WaitForExit(/*exit_code=*/nullptr);
#else
    process.Terminate(/*exit_code=*/0, /*wait=*/false);
#endif
  }
}

}  // namespace

void EndFirefoxNativeHost(base::Process process) {
  // Most applications are gone at once.
  if (process.WaitForExitWithTimeout(base::TimeDelta(),
                                     /*exit_code=*/nullptr)) {
    return;
  }
  // BLOCK_SHUTDOWN is what makes the browser wait.
  base::ThreadPool::PostTask(FROM_HERE,
                             {base::MayBlock(), base::WithBaseSyncPrimitives(),
                              base::TaskPriority::USER_VISIBLE,
                              base::TaskShutdownBehavior::BLOCK_SHUTDOWN},
                             base::BindOnce(&WaitAndKill, std::move(process)));
}

}  // namespace extensions
