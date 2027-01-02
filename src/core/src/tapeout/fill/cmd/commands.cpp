// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The `fillgen` and `density` commands (Q-TAPEOUT-44; design D12):
// registration and the helpers both share. The subcommands are in
// density_command.cpp and fillgen_command.cpp; a missing or unknown
// subcommand is a usage error (CMD-USAGE-001).
//
// Owner: COMMANDS (registration: SCAFFOLD).

#include "hefesto/tapeout/fill/cmd/commands.hpp"

#include <algorithm>
#include <string>
#include <utility>

#include "hefesto/cmd/all_commands.hpp"
#include "hefesto/cmd/registry.hpp"
#include "hefesto/diag/codes.hpp"
#include "hefesto/editor/editor_state.hpp"
#include "hefesto/tapeout/fill/codes.hpp"
#include "internal.hpp"

namespace hefesto::tapeout::fill {

namespace cmd_detail {

CommandResult fail(diag::Diagnostic error) { return CommandResult::raised(std::move(error)); }

CommandResult usage(std::string_view synopsis) {
  return fail(diag::make(diag::codes::kCmdUsage, "usage: " + std::string{synopsis}));
}

std::optional<std::string> Words::value(std::string_view name) const {
  const auto it = values.find(name);
  return it == values.end() ? std::nullopt : std::optional{it->second};
}

namespace {

bool listed(std::span<const std::string_view> names, std::string_view word) {
  return std::find(names.begin(), names.end(), word) != names.end();
}

}  // namespace

diag::Outcome<Words> split_words(const std::vector<std::string>& args, std::size_t first,
                                 std::span<const std::string_view> value_options,
                                 std::span<const std::string_view> flag_options, std::string_view synopsis) {
  Words out;
  for (std::size_t i = first; i < args.size(); ++i) {
    const std::string& word = args[i];
    if (word.size() < 2 || word.front() != '-') {
      out.positional.push_back(word);
    } else if (listed(flag_options, word)) {
      out.flags.insert(word);
    } else if (listed(value_options, word) && i + 1 < args.size()) {
      out.values[word] = args[++i];
    } else {
      return diag::make(diag::codes::kCmdUsage,
                        "usage: " + std::string{synopsis} + " (bad option \"" + word + "\")");
    }
  }
  return out;
}

std::string pdk_variant(const editor::EditorState& editor) {
  const std::string& name = editor.technology->name();
  if (name == "sg13g2" || name == "sg13cmos5l") {
    return "ihp-" + name;
  }
  return name;
}

diag::Outcome<RecipeCatalog> catalog_for(cmd::CommandContext& ctx, const editor::EditorState& editor,
                                         std::string_view variant) {
  CatalogSources sources;
  sources.fs = &ctx.services().files;
  sources.pdk_variant = std::string{variant};
  // <variant>/libs.tech/magic/<tech>.tech: the variant root is three up.
  const std::filesystem::path tech{editor.technology->file_name()};
  if (!tech.empty() && variant == pdk_variant(editor)) {
    sources.pdk_root = tech.parent_path().parent_path().parent_path();
  }
  // A relative name is read from the working folder: the project's.
  if (const auto file = editor.settings.effective(kRecipesSetting); file && !file->value.empty()) {
    sources.project_file = std::filesystem::path{file->value};
  }
  return load_catalog(sources, Limits{});
}

void show_rejected(cmd::CommandContext& ctx, const std::vector<diag::Diagnostic>& rejected) {
  for (diag::Diagnostic d : rejected) {
    d.severity = diag::Severity::warning;
    ctx.emit(d);
  }
}

db::CellDef* root_cell(const editor::EditorState& editor) {
  if (const view::LayoutWindow* window = editor.windows.current(); window != nullptr && window->root() != nullptr) {
    return window->root();
  }
  return editor.edit_cell;
}

CommandResult run_nested(cmd::CommandContext& ctx, const std::vector<std::string>& words) {
  const cmd::CommandLookup found =
      ctx.registry().resolve(words.front(), cmd::kLayoutClient, true, cmd::NameLookup::exact);
  if (found.status != cmd::LookupStatus::found) {
    return CommandResult::failure(diag::make(diag::codes::kCmdDispatch, "invalid command name \"" + words.front() + "\""));
  }
  const cmd::Invocation invocation{found.spec->name, {words.begin() + 1, words.end()}, cmd::Origin::internal, {}};
  CommandResult result = found.spec->handler(ctx, invocation);
  for (const diag::Diagnostic& d : result.diagnostics) {
    if (d.severity != diag::Severity::error) {
      ctx.emit(d);
    }
  }
  return result;
}

}  // namespace cmd_detail

diag::Outcome<SessionRecipe> session_recipe(cmd::CommandContext& ctx, const editor::EditorState& editor,
                                            const std::optional<std::string>& id) {
  SessionRecipe out;
  out.variant = cmd_detail::pdk_variant(editor);
  diag::Outcome<RecipeCatalog> catalog = cmd_detail::catalog_for(ctx, editor, out.variant);
  if (!catalog.ok()) {
    return catalog.error();
  }
  const Recipe* recipe = id ? find_recipe(catalog.value(), *id) : default_recipe(catalog.value(), out.variant);
  if (recipe == nullptr) {
    return diag::make(codes::kNoRecipe, id ? "Unknown fill recipe '" + *id + "'."
                                           : "No fill recipe for the PDK '" + out.variant + "'.");
  }
  out.recipe = *recipe;
  if (const auto shapes = editor.settings.effective(kMaxShapesSetting)) {
    diag::Outcome<std::uint64_t> parsed = parse_max_shapes(shapes->value);
    if (!parsed.ok()) {
      return parsed.error();
    }
    out.limits.max_shapes = parsed.value();
  }
  out.rejected = catalog.value().rejected;
  if (const RuleSet* rules = find_rule_set(catalog.value(), recipe->rule_set); rules != nullptr) {
    out.rules = *rules;
  }
  return out;
}

bool register_commands(cmd::CommandRegistry& registry) {
  cmd::CommandSpec fillgen{
      "fillgen", std::string{kFillgenSynopsis},
      "Generate, clear and inspect metal, poly and diffusion fill; list recipes; mark uses \"no fill over\" "
      "(capability tapeout-fill-and-density).",
      cmd_detail::run_fillgen};
  cmd::CommandSpec density{
      "density", std::string{kDensitySynopsis},
      "Run the PDK's density rules and write the reports; list rule sets; print the last report "
      "(capability tapeout-fill-and-density).",
      cmd_detail::run_density};
  bool ok = !registry.add(std::move(fillgen)).has_value();
  ok = !registry.add(std::move(density)).has_value() && ok;
  return ok;
}

std::vector<std::string> cli_density_words(const CliDensityOptions& options) {
  std::vector<std::string> words{"density", "check", options.layout.string()};
  if (options.rules) {
    words.insert(words.end(), {"-rules", *options.rules});
  }
  if (options.output_dir) {
    words.insert(words.end(), {"-o", options.output_dir->string()});
  }
  return words;
}

std::vector<std::string> cli_fill_words(const CliFillOptions& options) {
  std::vector<std::string> words{"fillgen", "run", options.layout.string()};
  if (options.recipe) {
    words.insert(words.end(), {"-recipe", *options.recipe});
  }
  if (options.gds_layers) {
    words.insert(words.end(), {"-gds_layers", *options.gds_layers});
  }
  if (options.keep) {
    words.emplace_back("-keep");
  }
  if (options.output_dir) {
    words.insert(words.end(), {"-o", options.output_dir->string()});
  }
  return words;
}

int cli_status(const cmd::CommandResult& result) {
  if (!result.ok()) {
    return kCliError;
  }
  const std::string verdict = result.value.to_string();
  return verdict.find("fail") != std::string::npos ? kCliRuleFailure : kCliPass;
}

}  // namespace hefesto::tapeout::fill
