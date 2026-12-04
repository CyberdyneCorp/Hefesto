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

#pragma once

#include <algorithm>
#include <cstdint>
#include <vector>

namespace hefesto::shell {

class WindowFocusStack {
 public:
  using Id = std::uint32_t;  // a Raven window id

  explicit WindowFocusStack(Id main) : main_(main) {}

  /// `window` opened at the user's request: it is the window to make key.
  [[nodiscard]] Id opened(Id window) {
    forget(window);
    if (window != main_) open_.push_back(window);
    return window;
  }

  /// `window` closed: the window to make key, the most recently opened
  /// secondary window still open, else the main window.
  [[nodiscard]] Id closed(Id window) {
    forget(window);
    return open_.empty() ? main_ : open_.back();
  }

  [[nodiscard]] Id main() const noexcept { return main_; }
  [[nodiscard]] const std::vector<Id>& open() const noexcept { return open_; }

 private:
  void forget(Id window) { open_.erase(std::remove(open_.begin(), open_.end(), window), open_.end()); }

  Id main_;
  std::vector<Id> open_;
};

}  // namespace hefesto::shell
