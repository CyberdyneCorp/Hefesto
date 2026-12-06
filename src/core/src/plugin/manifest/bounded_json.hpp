// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Bounded JSON reading for plugin.json (Q-PLUGIN-16): size, nesting,
// duplicate keys and string length are checked while reading, so a crafted
// manifest never builds a large or ambiguous value. Failures are
// PLUGIN-MAN-002 naming the top-level key they occurred under ("plugin.json"
// for the whole-file caps and syntax errors).
//
// Owner: MANIFEST (m13-plugins design D3).

#pragma once

#include <cstddef>
#include <string_view>

#include <nlohmann/json.hpp>

#include "hefesto/diag/outcome.hpp"

namespace hefesto::plugin::manifest::detail {

struct JsonCaps {
  std::size_t max_bytes = 0;
  std::size_t max_depth = 0;
  std::size_t max_string_bytes = 0;  // any string or key (a backstop; per-key rules are tighter)
};

[[nodiscard]] hefesto::diag::Outcome<nlohmann::ordered_json> read_bounded_json(std::string_view bytes, const JsonCaps& caps);

/// PLUGIN-MAN-002 naming `key`.
[[nodiscard]] hefesto::diag::Diagnostic bad_key(std::string_view key, std::string_view reason);

}  // namespace hefesto::plugin::manifest::detail
