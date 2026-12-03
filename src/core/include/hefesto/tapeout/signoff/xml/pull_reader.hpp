// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The XML pull reader shared by `.lyp` and `.lyrdb` (capability
// tapeout-signoff-checklist "Sign-off input safety and limits";
// openspec/changes/m13-tapeout-signoff/design.md D9, Q-TAPEOUT-63): no
// DTD, the five predefined entities and numeric references only, depth
// cap 64, UTF-8 validated. Area contract published by the round-1
// scaffold; next() answers CORE-NOTIMPL-011 until LAYERS (round 2).
//
// Owner: LAYERS (scaffold stub: SCAFFOLD).

#pragma once

#include <cstddef>
#include <cstdint>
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

  /// The next event, or the refusal (TAPEOUT-SIGNOFF-2xx).
  [[nodiscard]] diag::Outcome<Event> next();

 private:
  std::string_view document_;
  XmlLimits limits_;
};

}  // namespace hefesto::tapeout::signoff::xml
