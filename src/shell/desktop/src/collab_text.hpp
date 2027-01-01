// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Text shared by the collab view models: coordinates in lambda, and a word
// of a command line.
//
// Owner: SHELL (COLLAB).

#pragma once

#include <string>

#include "hefesto/collab/report/report.hpp"
#include "hefesto/db/cell.hpp"
#include "hefesto/pcell/framework/tcl_list.hpp"

namespace hefesto::shell::collab_text {

/// "(0,0)–(5,10)" in lambda.
inline std::string box(const collab::Box& b, const collab::Grid& grid) {
  const auto v = [&grid](std::int64_t n) { return collab::lambda_text(n, grid); };
  return "(" + v(b.l) + "," + v(b.b) + ")–(" + v(b.r) + "," + v(b.t) + ")";
}

/// The cell file of `def`; empty when it has none. A cell created by `load`
/// of a missing file records the name with its extension.
inline std::string cell_file(const db::CellDef& def) {
  const std::string path = def.file_path().generic_string();
  return path.empty() || path.ends_with(".mag") ? path : path + ".mag";
}

/// `word` as one word of a command line, whatever it holds.
inline std::string word(const std::string& text) {
  return pcell::tcl_list_element(text);
}

}  // namespace hefesto::shell::collab_text
