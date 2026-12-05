// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The window key hook's text filter (TextKeyFilter). Raven 0.2.2 typed
// AppKit's private-use characters for the arrow and function keys on macOS
// and sent no text for a held key; Hefesto dropped the one and retyped the
// other. Since the Raven v0.3.0 pin Raven does both itself (Raven #89/#90,
// PRs #98/#99), so the filter only keeps the text of a press a shortcut
// took from reaching a widget.

#include <catch2/catch_test_macros.hpp>

#include "hefesto/shell/input_router.hpp"
#include "hefesto/shell/text_key_filter.hpp"

using namespace hefesto::shell;

// Regression (Raven v0.3.0 pin): Raven's Cocoa backend now sends the text of
// each auto-repeated key. Had the filter still retyped the held key's text,
// every repeat would type twice; it passes Raven's repeat text once and adds
// none of its own.
TEST_CASE("a held key's repeated text passes through once", "[cap:hefesto-input-and-touch][req:Command entry on every platform]") {
  TextKeyFilter filter;
  filter.key_down('A', false);
  CHECK(filter.text('a'));
  filter.key_down('A', true);
  CHECK(filter.text('a'));  // Raven's repeat text, the only one
  filter.key_down('A', true);
  CHECK(filter.text('a'));
  filter.key_up('A');
  // Accents and emoji pass; Raven itself drops AppKit's function-key text.
  filter.key_down('E', false);
  CHECK(filter.text(0x00E9U));
  CHECK(filter.text(0x1F600U));
  filter.key_down(raven_key::kLeft, false);
  CHECK_FALSE(filter.consumed());
}

// Regression (macOS re-check of 2026-12-04): `panel keys show`, Add binding,
// press `m`. The capture took the press and focused the Command field, and
// the press's text then typed `m` there, so Replace bound `m` to `m`. The
// window's key hook marks a press its shortcut takes (consume): nothing of
// it reaches a widget.
TEST_CASE("a key press taken by a shortcut types nothing in the field it focused",
          "[cap:ui-tools-and-input][req:Default key bindings]") {
  SECTION("the capture's key: its text is dropped, the next press types") {
    TextKeyFilter filter;
    filter.key_down('M', false);
    CHECK_FALSE(filter.consumed());
    filter.consume();  // the key-binding capture took `m`
    CHECK(filter.consumed());
    CHECK_FALSE(filter.text('m'));  // not typed in the Command field
    filter.key_down('M', true);
    CHECK(filter.consumed());       // the hook swallows the repeat itself
    CHECK_FALSE(filter.text('m'));  // and the repeat's text
    filter.key_up('M');
    CHECK_FALSE(filter.consumed());
    filter.key_down('F', false);  // the user types the command
    CHECK(filter.text('f'));
    filter.key_down('F', true);
    CHECK(filter.text('f'));
  }
  SECTION("a new press ends the consumed one without its release") {
    TextKeyFilter filter;
    filter.key_down('M', false);
    filter.consume();
    CHECK_FALSE(filter.text('m'));
    filter.key_down('X', false);
    CHECK_FALSE(filter.consumed());
    CHECK(filter.text('x'));
    filter.key_down('M', true);  // an older key's repeat is not the consumed press
    CHECK_FALSE(filter.consumed());
  }
  SECTION("releasing another key keeps the consumed press") {
    TextKeyFilter filter;
    filter.key_down('M', false);
    filter.consume();
    filter.key_up('Q');
    CHECK(filter.consumed());
    CHECK_FALSE(filter.text('m'));
  }
}
