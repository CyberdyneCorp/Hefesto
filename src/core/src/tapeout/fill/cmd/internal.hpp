// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Shared helpers of the `fillgen` and `density` commands (design D12):
// option words, the session's PDK variant and catalog, the root cell, and
// nested commands. Private to fill/cmd/.
//
// Owner: COMMANDS.

#pragma once

#include <filesystem>
#include <map>
#include <optional>
#include <set>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "hefesto/cmd/command.hpp"
#include "hefesto/cmd/context.hpp"
#include "hefesto/db/cell.hpp"
#include "hefesto/diag/outcome.hpp"
#include "hefesto/tapeout/fill/recipe/catalog.hpp"

namespace hefesto::editor {
struct EditorState;
}

namespace hefesto::tapeout::fill::cmd_detail {

using cmd::CommandResult;

[[nodiscard]] CommandResult fail(diag::Diagnostic error);
[[nodiscard]] CommandResult usage(std::string_view synopsis);

/// The words after a subcommand: positional words, `-name value` options
/// and `-flag` switches.
struct Words {
  std::vector<std::string> positional;
  std::map<std::string, std::string, std::less<>> values;
  std::set<std::string, std::less<>> flags;

  [[nodiscard]] std::optional<std::string> value(std::string_view name) const;
  [[nodiscard]] bool flag(std::string_view name) const { return flags.contains(name); }
};

/// Splits `args` from index `first`. CMD-USAGE-001 (with `synopsis`) for an
/// unknown option or one missing its value.
[[nodiscard]] diag::Outcome<Words> split_words(const std::vector<std::string>& args, std::size_t first,
                                               std::span<const std::string_view> value_options,
                                               std::span<const std::string_view> flag_options,
                                               std::string_view synopsis);

/// The PDK variant of the session's technology (its name; IHP's `sg13g2`
/// and `sg13cmos5l` become `ihp-sg13g2` and `ihp-sg13cmos5l`).
[[nodiscard]] std::string pdk_variant(const editor::EditorState& editor);

/// The recipes and rule sets of `variant` (lookup order of Q-TAPEOUT-45:
/// the file of the setting tapeout.fill.recipes, the PDK pack beside the
/// session's technology, then the bundled file).
[[nodiscard]] diag::Outcome<RecipeCatalog> catalog_for(cmd::CommandContext& ctx, const editor::EditorState& editor,
                                                       std::string_view variant);

/// Shows the data files the catalog left out, each as a warning with its
/// code: the run goes on with the next file of the lookup order.
void show_rejected(cmd::CommandContext& ctx, const std::vector<diag::Diagnostic>& rejected);

/// The current window's root cell, else the edit cell; nullptr if none.
[[nodiscard]] db::CellDef* root_cell(const editor::EditorState& editor);

/// Runs `words` as a nested command (exact name).
[[nodiscard]] CommandResult run_nested(cmd::CommandContext& ctx, const std::vector<std::string>& words);

[[nodiscard]] CommandResult run_density(cmd::CommandContext& ctx, const cmd::Invocation& inv);
[[nodiscard]] CommandResult run_fillgen(cmd::CommandContext& ctx, const cmd::Invocation& inv);

}  // namespace hefesto::tapeout::fill::cmd_detail
