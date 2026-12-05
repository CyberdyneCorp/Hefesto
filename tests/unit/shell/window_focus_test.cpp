// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The key window around secondary windows (hefesto-app-ux "Secondary windows
// and keyboard focus"; WindowFocusStack). Owner: SHELL.

#include <catch2/catch_test_macros.hpp>

#include <optional>
#include <vector>

#include "hefesto/shell/window_focus.hpp"

using hefesto::shell::WindowFocusStack;

#define FOCUS_REQ "[cap:hefesto-app-ux][req:Secondary windows and keyboard focus]"

// Regression (macOS sign-off 2026-12-04): Detach view opened the 3D window
// behind the main window, and after the PCell dialog or the detached window
// closed no window was key.
TEST_CASE("a secondary window opens as the key window and gives the keyboard back when it closes", FOCUS_REQ) {
  WindowFocusStack focus{1};
  CHECK(focus.opened(7) == 7);  // Detach view: the "· 3D" window comes to the front
  CHECK(focus.closed(7) == 1);  // closed: the main window is key again
  CHECK(focus.open().empty());
}

TEST_CASE("closing one of several secondary windows returns to the newest one still open", FOCUS_REQ) {
  WindowFocusStack focus{1};
  CHECK(focus.opened(7) == 7);  // the detached 3D window
  CHECK(focus.opened(9) == 9);  // then the PCell dialog
  CHECK(focus.closed(9) == 7);
  CHECK(focus.opened(9) == 9);
  CHECK(focus.closed(7) == 9);  // the older one closes first: the dialog stays key
  CHECK(focus.closed(9) == 1);
  CHECK(focus.closed(4) == 1);  // an unknown window changes nothing
  CHECK(focus.opened(9) == 9);
  CHECK(focus.opened(9) == 9);  // opened twice is listed once
  CHECK(focus.open() == std::vector<WindowFocusStack::Id>{9});
}

// Regression (macOS re-check of 2026-12-04, after PR #177): the detached 3D
// window was key but still behind the main window. Detach view opens it from
// the main window's mouse press, and the window server orders the clicked
// window to the front once the press has been handled; the main window
// brings the window forward on the next frame instead (take_pending).
TEST_CASE("the window to bring forward is applied after the event that opened or closed it", FOCUS_REQ) {
  using Pending = std::optional<WindowFocusStack::Id>;
  const WindowFocusStack::Clock::time_point t0{};
  WindowFocusStack focus{1};
  CHECK_FALSE(focus.take_pending(t0).has_value());  // nothing opened: the frame changes nothing
  CHECK_FALSE(focus.waiting());
  (void)focus.opened(7);                         // Detach view, inside the click
  CHECK(focus.take_pending(t0) == Pending{7});   // the next frame: in front, key
  (void)focus.opened(9);
  (void)focus.closed(9);  // opened and closed before a frame: the last answer wins
  CHECK(focus.take_pending(t0) == Pending{7});
  (void)focus.closed(7);
  CHECK(focus.take_pending(t0) == Pending{1});
}

// Regression (Raven v0.3.0 pin check, 2026-12-05): after the native menu bar
// and panel drags had been used, the first Detach view of the session still
// ended behind the main window once in 12 presses. The answer is applied
// again kRepeatDelay later, once; later frames leave the order to the user.
TEST_CASE("the window to bring forward is applied again once, a moment later", FOCUS_REQ) {
  using Pending = std::optional<WindowFocusStack::Id>;
  using std::chrono::milliseconds;
  const WindowFocusStack::Clock::time_point t0{};
  WindowFocusStack focus{1};
  (void)focus.opened(7);
  CHECK(focus.take_pending(t0) == Pending{7});
  CHECK(focus.waiting());
  CHECK_FALSE(focus.take_pending(t0 + milliseconds(100)).has_value());  // too early
  CHECK(focus.take_pending(t0 + WindowFocusStack::kRepeatDelay) == Pending{7});
  CHECK_FALSE(focus.waiting());
  CHECK_FALSE(focus.take_pending(t0 + milliseconds(900)).has_value());  // once
  // A newer answer replaces a waiting repeat.
  (void)focus.opened(9);
  CHECK(focus.take_pending(t0) == Pending{9});
  (void)focus.closed(9);
  CHECK(focus.take_pending(t0 + milliseconds(50)) == Pending{7});
  CHECK(focus.take_pending(t0 + milliseconds(50) + WindowFocusStack::kRepeatDelay) == Pending{7});
  CHECK_FALSE(focus.waiting());
}

TEST_CASE("Cmd-W closes the key secondary window, Ctrl-W off macOS", FOCUS_REQ) {
  using hefesto::shell::closes_secondary_window;
  using hefesto::shell::kModCtrl;
  using hefesto::shell::kModShift;
  using hefesto::shell::kModSuper;
  CHECK(closes_secondary_window('W', kModSuper, true));
  CHECK(closes_secondary_window('W', kModCtrl, false));
  CHECK_FALSE(closes_secondary_window('W', kModCtrl, true));  // Ctrl-W is not the macOS chord
  CHECK_FALSE(closes_secondary_window('W', kModSuper, false));
  CHECK_FALSE(closes_secondary_window('W', 0, true));  // a plain w (a macro key in the 3D view)
  CHECK_FALSE(closes_secondary_window('W', kModSuper | kModShift, true));
  CHECK_FALSE(closes_secondary_window('Q', kModSuper, true));
}
