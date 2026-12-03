// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Bounded JSON parsing for program profiles (Q-TAPEOUT-24): a SAX handler
// that checks the depth, array and string limits and refuses a repeated key
// on every event, and forwards the event to nlohmann's DOM builder only when
// it passes, so an over-limit value is never added to the document. The
// lexer itself builds a string token before the handler sees it; the 1 MiB
// size check, made before parsing, bounds that token. Private to
// tapeout/shuttle/profile.
//
// Owner: PROFILE.

#pragma once

#include <optional>
#include <string_view>

#include <nlohmann/json.hpp>

#include "hefesto/diag/diagnostic.hpp"
#include "hefesto/tapeout/shuttle/profile/reader.hpp"

namespace hefesto::tapeout::shuttle::detail {

/// Parses `text` within `limits` (size first, then the SAX limits). On
/// success the document is in `out`; otherwise the TAPEOUT-SHUTTLE
/// diagnostic naming the limit or the syntax error is returned.
[[nodiscard]] std::optional<diag::Diagnostic> parse_bounded(std::string_view text, const ProfileLimits& limits,
                                                            nlohmann::json& out);

}  // namespace hefesto::tapeout::shuttle::detail
