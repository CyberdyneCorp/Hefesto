// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Capped reads of template and script files (design D13, Q-TAPEOUT-41).
// Owner: RECIPE.

#include "hefesto/tapeout/sealring/recipe/limits.hpp"

#include <string>

#include "hefesto/tapeout/sealring/codes.hpp"

namespace hefesto::tapeout::sealring::limits {

diag::Outcome<std::string> read_capped(platform::FileSystem& fs, const platform::Path& path, FileBudget& budget) {
  if (!fs.exists(path)) {
    return diag::make(codes::kTemplateMissing, "seal ring template missing: " + path.string());
  }
  // One byte over the cap is enough to know the file is too large.
  auto text = fs.read_at_most(path, static_cast<std::size_t>(budget.per_file + 1));
  if (!text) {
    return diag::make(codes::kTemplateMissing, "seal ring template missing: " + path.string());
  }
  const std::uint64_t size = text.value().size();
  if (size > budget.per_file) {
    return diag::make(codes::kLimit, path.string() + " is larger than the 4 MiB limit");
  }
  if (budget.used + size > budget.total) {
    return diag::make(codes::kLimit, "the files read for one ring exceed the 64 MiB limit");
  }
  budget.used += size;
  return std::move(text).value();
}

}  // namespace hefesto::tapeout::sealring::limits
