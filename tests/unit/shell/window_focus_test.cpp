// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The key window around secondary windows (hefesto-app-ux "Secondary windows
// and keyboard focus"; WindowFocusStack). Owner: SHELL.

#include <catch2/catch_test_macros.hpp>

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
