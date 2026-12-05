// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The text of a key press that a shortcut took (docs/decisions/
// raven-go-no-go.md). The window's event hook runs every key and text event
// through this filter before the widgets: a press that a shortcut consumed
// types nothing, nor do its repeats. The key-binding capture took `m` and
// focused the Command field, which then received the press's `m` (macOS
// re-check of 2026-12-04). Raven-free and testable.
//
// Since the Raven v0.3.0 pin, Raven's Cocoa backend drops AppKit's
// private-use characters of the arrow, navigation and function keys (Raven
// #89, PR #98) and sends text for an auto-repeated key (Raven #90, PR #99),
// so this filter no longer drops those characters or retypes a held key: it
// would type the repeat twice.
//
// Owner: SHELL (openspec/changes/m2-interactive-editing/design.md D2).

#pragma once

#include <cstdint>

namespace hefesto::shell {

class TextKeyFilter {
 public:
  /// A key press or repeat (Raven key code).
  void key_down(int key, bool repeat) noexcept;
  void key_up(int key) noexcept;
  /// A text event: false drops it (the text of a consumed press or of its
  /// repeats).
  [[nodiscard]] bool text(std::uint32_t /*codepoint*/) const noexcept { return !consumed_; }
  /// The last press was taken by a shortcut: its text and its repeats reach
  /// no widget until the key is released or another key is pressed.
  void consume() noexcept { consumed_ = true; }
  /// True while the held key's press was consumed.
  [[nodiscard]] bool consumed() const noexcept { return consumed_; }

 private:
  int held_key_ = 0;        // 0: none
  bool consumed_ = false;   // the held press was taken by a shortcut
};

}  // namespace hefesto::shell
