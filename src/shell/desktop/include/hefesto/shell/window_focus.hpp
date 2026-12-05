// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Which window has the keyboard when a secondary window (the detached 3D
// view, the PCell dialog, the utility windows) opens or closes (capability
// hefesto-app-ux "Secondary windows and keyboard focus"): a window the user
// asked for comes to the front as the key window; when it closes, the
// window that had the keyboard before it gets it back, ending with the main
// window. Without this the system left the detached 3D window behind the
// main window, and after a secondary window closed no window was key: the
// macOS menu bar showed only the application menu and the next click on the
// main window was swallowed (macOS sign-off of 2026-12-04). Raven-free; the
// main window applies the answers with Rwindow_focus. Owner: SHELL.
//
// The answer is applied on the next frame (take_pending), not where the
// window opens: Detach view opens its window from the main window's mouse
// press, and on macOS the window server orders the clicked window to the
// front once that press has been handled, so a window ordered front inside
// the press ended up behind the main window again (re-check of 2026-12-04).
// A frame runs after the event has been handled. Cmd-W (Ctrl-W elsewhere)
// closes the key secondary window (closes_secondary_window).
//
// The answer is applied once more kRepeatDelay later (Raven v0.3.0 pin
// check, 2026-12-05): after a session that had used the native menu bar and
// dragged panels, the first Detach view still ended behind the main window
// (1 press in 12, reproduced in 3 sessions of 4) although the next-frame
// answer had run; a second Rwindow_focus 300 ms later brought it to the
// front in 9 sessions of 9. A newer answer replaces a waiting repeat.

#pragma once

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <optional>
#include <vector>

#include "hefesto/shell/canvas_controller.hpp"  // NativeModifier

namespace hefesto::shell {

class WindowFocusStack {
 public:
  using Id = std::uint32_t;  // a Raven window id

  explicit WindowFocusStack(Id main) : main_(main) {}

  /// `window` opened at the user's request: it is the window to make key
  /// (also left for take_pending).
  Id opened(Id window) {
    forget(window);
    if (window != main_) open_.push_back(window);
    pending_ = window;
    return window;
  }

  /// `window` closed: the window to make key, the most recently opened
  /// secondary window still open, else the main window (also left for
  /// take_pending).
  Id closed(Id window) {
    forget(window);
    pending_ = open_.empty() ? main_ : open_.back();
    return *pending_;
  }

  using Clock = std::chrono::steady_clock;
  /// How long after the first answer the same answer is applied again.
  static constexpr std::chrono::milliseconds kRepeatDelay{300};

  /// The window to bring to the front as the key window now that the event
  /// that opened or closed a window has been handled (the next frame), and
  /// the same window once more at `now` >= that frame + kRepeatDelay;
  /// nothing otherwise.
  [[nodiscard]] std::optional<Id> take_pending(Clock::time_point now) noexcept {
    if (pending_) {
      repeat_ = pending_;
      repeat_at_ = now + kRepeatDelay;
      pending_.reset();
      return repeat_;
    }
    if (!repeat_ || now < repeat_at_) return std::nullopt;
    const std::optional<Id> key = repeat_;
    repeat_.reset();
    return key;
  }
  /// True while an answer or its repeat is still to be taken (the caller
  /// keeps frames coming).
  [[nodiscard]] bool waiting() const noexcept { return pending_.has_value() || repeat_.has_value(); }

  [[nodiscard]] Id main() const noexcept { return main_; }
  [[nodiscard]] const std::vector<Id>& open() const noexcept { return open_; }

 private:
  void forget(Id window) { open_.erase(std::remove(open_.begin(), open_.end(), window), open_.end()); }

  Id main_;
  std::vector<Id> open_;
  std::optional<Id> pending_;
  std::optional<Id> repeat_;      // the last answer, applied again at repeat_at_
  Clock::time_point repeat_at_{};
};

/// Cmd-W on macOS, Ctrl-W elsewhere, with no other modifier: closes the
/// key secondary window, as its close button does. `key` is Raven's key
/// code (the letter's upper-case ASCII code).
[[nodiscard]] constexpr bool closes_secondary_window(int key, std::uint8_t modifiers, bool macos) noexcept {
  return key == 'W' && modifiers == (macos ? kModSuper : kModCtrl);
}

}  // namespace hefesto::shell
