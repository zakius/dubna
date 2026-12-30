// Copyright 2026 The oganesson Authors
// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only

#include "chrome/browser/extensions/api/tabs/firefox_window_state.h"

#include <utility>

#include "base/functional/bind.h"
#include "base/functional/callback.h"
#include "base/location.h"
#include "base/memory/weak_ptr.h"
#include "base/time/time.h"
#include "base/timer/timer.h"
#include "chrome/browser/profiles/profile.h"
#include "chrome/browser/ui/browser_window/public/browser_window_interface.h"
#include "extensions/browser/extension_function.h"
#include "extensions/common/extension.h"
#include "extensions/common/firefox_add_on.h"
#include "ui/base/base_window.h"

namespace extensions {

namespace {

using api::windows::WindowState;

// How often to look at the window's state.
constexpr base::TimeDelta kInterval = base::Milliseconds(10);
// The longest the response waits.
constexpr base::TimeDelta kTimeLimit = base::Seconds(1);

// Whether `window` is in `state`, or `state` is none that takes a moment.
bool HasState(const ui::BaseWindow& window, WindowState state) {
  switch (state) {
    case WindowState::kMinimized:
      return window.IsMinimized();
    case WindowState::kMaximized:
      return window.IsMaximized();
    case WindowState::kFullscreen:
      return window.IsFullscreen();
    default:
      return true;
  }
}

// Waits for the state, responds, and deletes itself.
class Waiter {
 public:
  Waiter(base::WeakPtr<BrowserWindowInterface> window,
         WindowState state,
         base::OnceClosure respond)
      : window_(std::move(window)),
        state_(state),
        respond_(std::move(respond)),
        deadline_(base::TimeTicks::Now() + kTimeLimit) {
    timer_.Start(FROM_HERE, kInterval,
                 base::BindRepeating(&Waiter::Check, base::Unretained(this)));
  }
  Waiter(const Waiter&) = delete;
  Waiter& operator=(const Waiter&) = delete;

 private:
  void Check() {
    if (window_ && !HasState(*window_->GetWindow(), state_) &&
        base::TimeTicks::Now() < deadline_) {
      if (state_ == WindowState::kMinimized) {
        window_->GetWindow()->Minimize();
      }
      return;
    }
    timer_.Stop();
    std::move(respond_).Run();
    delete this;
  }

  base::WeakPtr<BrowserWindowInterface> window_;
  const WindowState state_;
  base::OnceClosure respond_;
  const base::TimeTicks deadline_;
  base::RepeatingTimer timer_;
};

}  // namespace

bool WaitForFirefoxWindowState(const ExtensionFunction& function,
                               WindowState state,
                               BrowserWindowInterface& window,
                               base::OnceClosure respond) {
  if (!function.extension() || !IsFirefoxAddOn(*function.extension()) ||
      HasState(*window.GetWindow(), state) ||
      // The add-on gets no window it may not see.
      (window.GetProfile()->IsOffTheRecord() &&
       !function.include_incognito_information())) {
    return false;
  }
  // Deletes itself.
  new Waiter(window.GetWeakPtr(), state, std::move(respond));
  return true;
}

}  // namespace extensions
