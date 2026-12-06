// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The XML pull reader shared by `.lyp` and `.lyrdb` (capability
// tapeout-signoff-checklist "Sign-off input safety and limits";
// openspec/changes/m13-tapeout-signoff/design.md D9, Q-TAPEOUT-63): no
// DTD, the five predefined entities and numeric references only, depth
// cap 64, UTF-8 validated.
//
// Events: start_element (name, attributes in document order), end_element
// (name; also after a self-closing element), text (character data with
// entities decoded, and CDATA sections; whitespace-only character data is
// skipped) and end_document. Comments, processing instructions and the XML
// declaration are skipped. A `<!DOCTYPE` refuses the document
// (TAPEOUT-SIGNOFF-201) without reading it, so no entity is ever expanded.
// After an error every later next() repeats it.
//
// Owner: LAYERS.

#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "hefesto/diag/outcome.hpp"

namespace hefesto::tapeout::signoff::xml {

struct XmlLimits {
  std::size_t max_depth = 64;
};

enum class EventKind : std::uint8_t { start_element, end_element, text, end_document };

struct Event {
  EventKind kind = EventKind::end_document;
  std::string name;
  std::vector<std::pair<std::string, std::string>> attributes;
  std::string text;
};

class PullReader {
 public:
  PullReader(std::string_view document, const XmlLimits& limits = {}) noexcept
      : document_(document), limits_(limits) {}

  /// The next event, or the refusal (TAPEOUT-SIGNOFF-200..204).
  [[nodiscard]] diag::Outcome<Event> next();

  /// The current element depth (open elements).
  [[nodiscard]] std::size_t depth() const noexcept { return open_.size(); }

 private:
  diag::Outcome<Event> read_event();
  diag::Outcome<Event> markup();
  diag::Outcome<Event> start_tag();
  diag::Outcome<Event> end_tag();
  diag::Outcome<Event> cdata();
  diag::Outcome<Event> character_data();
  diag::Status skip_until(std::string_view terminator, std::string_view what);
  diag::Status attribute(Event& event);
  diag::Outcome<std::string> decode(std::string_view raw) const;
  std::string_view name();
  void skip_space() noexcept;
  diag::Diagnostic fail(std::string_view code, std::string text);

  std::string_view document_;
  XmlLimits limits_;
  std::size_t pos_ = 0;
  bool checked_utf8_ = false;
  bool seen_root_ = false;
  std::optional<std::string> pending_end_;
  std::vector<std::string> open_;
  std::optional<diag::Diagnostic> error_;
};

/// True when `text` is well-formed UTF-8 (no overlong forms, surrogates or
/// code points above U+10FFFF).
[[nodiscard]] bool is_valid_utf8(std::string_view text) noexcept;

}  // namespace hefesto::tapeout::signoff::xml
