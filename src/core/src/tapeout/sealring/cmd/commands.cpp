// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The `sealring` command ("Seal ring command"; design D9; Q-TAPEOUT-39,
// -40, -41). Hefesto-native (Magic has no command of that name), so there
// is no magic-compat branch: every error is a coded diagnostic raised as a
// Tcl error, and nothing is written when the command fails. Round 1:
// `recipes` and sky130 `generate`; `wrap`, `find` and the IHP and gf180mcu
// generators answer CORE-NOTIMPL-011 until round 2 (tasks 8.x, 9.2).
// Round 2: IHP generation, `wrap` and `find` (place_commands.cpp).
// Generation runs under the session's progress host (the M5 job host the
// desktop sets on `editor.mask.write_host`: progress card, frames, Cancel)
// and its interrupt. `generate` writes the files and does not read the ring
// cell into the session, as the reference generator runs outside Magic
// (TAPEOUT-SEAL-13's `getcell` then reads it as Magic's does; proposed
// decision, round 1 fix pass). `-dir` defaults to the project folder, the
// session's working folder (as R7-SIMCORE-4 defines it).
// Owner: CMD.

#include "hefesto/tapeout/sealring/cmd/commands.hpp"

#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "hefesto/cmd/all_commands.hpp"
#include "hefesto/cmd/command.hpp"
#include "hefesto/cmd/context.hpp"
#include "hefesto/editor/editor_state.hpp"
#include "hefesto/mask/gen/progress.hpp"
#include "hefesto/tapeout/sealring/codes.hpp"
#include "hefesto/tapeout/sealring/ihp/ihp.hpp"
#include "hefesto/tapeout/sealring/place/place.hpp"
#include "hefesto/tapeout/sealring/recipe/recipe.hpp"
#include "hefesto/tapeout/sealring/sky130/sky130.hpp"
#include "hefesto/tech/technology.hpp"
#include "hefesto/ui/diag_codes.hpp"
#include "hefesto/ui/state.hpp"
#include "tapeout/sealring/cmd/subcommands.hpp"

namespace hefesto::tapeout::sealring {

namespace {

using cmd::CommandResult;

constexpr std::string_view kUsageText =
    "Usage: sealring recipes | generate <recipe> <width> [<height>] [-outer] [-separation <um>] [-dir <path>] "
    "[-force] [-exact] [-magic] | wrap [<recipe>] [-force] | find [<cell>]";

CommandResult fail(diag::Diagnostic error) {
  return CommandResult::raised(std::move(error));
}

CommandResult usage(std::string text = std::string{kUsageText}) {
  return fail(diag::make(codes::kUsage, std::move(text)));
}

// `generate`'s words, before any check against the recipe.
struct GenerateArgs {
  std::vector<std::string> positional;
  bool outer = false, force = false, exact = false, magic = false;
  std::optional<std::string> separation;
  std::optional<std::string> dir;
};

bool set_flag(GenerateArgs& args, std::string_view word) {
  if (word == "-outer") {
    args.outer = true;
  } else if (word == "-force") {
    args.force = true;
  } else if (word == "-exact") {
    args.exact = true;
  } else if (word == "-magic") {
    args.magic = true;
  } else {
    return false;
  }
  return true;
}

std::optional<std::string>* value_option(GenerateArgs& args, std::string_view word) {
  if (word == "-separation") {
    return &args.separation;
  }
  if (word == "-dir") {
    return &args.dir;
  }
  return nullptr;
}

// A word starting with '-' followed by a letter is an option; "-12" is a number.
bool is_option(std::string_view word) {
  return word.size() > 1 && word.front() == '-' && !(word[1] >= '0' && word[1] <= '9') && word[1] != '.';
}

diag::Outcome<GenerateArgs> parse_generate(const std::vector<std::string>& words) {
  GenerateArgs args;
  for (std::size_t i = 1; i < words.size(); ++i) {
    const std::string& word = words[i];
    if (!is_option(word)) {
      args.positional.push_back(word);
    } else if (set_flag(args, word)) {
      continue;
    } else if (auto* slot = value_option(args, word); slot != nullptr) {
      if (i + 1 >= words.size()) {
        return diag::make(codes::kUsage, "sealring generate: option \"" + word + "\" needs a value");
      }
      *slot = words[++i];
    } else {
      return diag::make(codes::kUsage, "sealring generate: unknown option \"" + word + "\"");
    }
  }
  if (args.positional.size() < 2 || args.positional.size() > 3) {
    return diag::make(codes::kUsage, std::string{kUsageText});
  }
  return args;
}

diag::Status check_applies(const Recipe& recipe, const GenerateArgs& args) {
  const auto refuse = [&](std::string_view option) {
    return diag::make(codes::kUsage, "sealring generate: option \"" + std::string{option} +
                                         "\" does not apply to recipe " + recipe.name);
  };
  if (args.outer && recipe.kind == Kind::ihp_side_corner) {
    return refuse("-outer");
  }
  if (args.separation && recipe.kind != Kind::ihp_side_corner) {
    return refuse("-separation");
  }
  if (args.magic && recipe.kind != Kind::ihp_side_corner) {
    return refuse("-magic");
  }
  return diag::Done{};
}

diag::Outcome<RingRequest> build_request(const Recipe& recipe, const GenerateArgs& args) {
  RingRequest request;
  request.recipe = recipe.name;
  auto width = parse_decimal(args.positional[1]);
  if (!width) {
    return width.error();
  }
  auto height = parse_decimal(args.positional.size() > 2 ? args.positional[2] : args.positional[1]);
  if (!height) {
    return height.error();
  }
  if (args.separation) {
    auto separation = parse_decimal(*args.separation, Quantity::separation);
    if (!separation) {
      return separation.error();
    }
    request.separation = separation.value();
  }
  request.width = width.value();
  request.height = height.value();
  request.outer = args.outer;
  request.exact = args.exact;
  request.force = args.force;
  request.magic_assembly = args.magic;
  request.dir = args.dir.value_or(std::string{});
  return request;
}

// The recipe, its checked request and the session that runs it.
struct Prepared {
  Recipe recipe;
  RingRequest request;
  std::vector<diag::Diagnostic> warnings;
};

diag::Outcome<Prepared> prepare(const editor::EditorState& editor, const std::vector<std::string>& words) {
  auto args = parse_generate(words);
  if (!args) {
    return args.error();
  }
  const std::string& tech_name = editor.technology->name();
  auto recipe = find_recipe(recipes_for(*editor.technology), args.value().positional[0], tech_name);
  if (!recipe) {
    return recipe.error();
  }
  if (auto applies = check_applies(recipe.value(), args.value()); !applies) {
    return applies.error();
  }
  if (auto policy = check_program_policy(program_seal_policy(editor)); !policy) {
    return policy.error();
  }
  auto request = build_request(recipe.value(), args.value());
  if (!request) {
    return request.error();
  }
  auto valid = validate(recipe.value(), request.value());
  if (!valid) {
    return valid.error();
  }
  Prepared prepared{recipe.value(), valid.value(), {}};
  prepared.warnings = request_warnings(prepared.recipe, prepared.request);
  return prepared;
}

// A failure of generation. The session's interrupt fails with no
// diagnostic of its own: the dispatcher reports UI-INTERRUPT-001
// ("[Interrupted]") as it clears the flag. A Cancel of the job host leaves
// that flag clear, so its UI-INTERRUPT-001 is reported here.
CommandResult generation_failure(const editor::EditorState& editor, const diag::Diagnostic& error) {
  if (error.code == ui::codes::kInterrupted && ui::state(editor).interrupt_pending.load()) {
    CommandResult result;
    result.status = cmd::Status::failed;
    result.raises = true;
    return result;
  }
  return fail(error);
}

std::string job_name(const Prepared& prepared) {
  switch (prepared.recipe.kind) {
    case Kind::sky130_quadrant:
      return std::string{sky130::kTop} + ".gds";
    case Kind::ihp_side_corner:
      return prepared.request.magic_assembly ? std::string{ihp::kTop} + ".mag" : std::string{ihp::kPcellTop} + ".gds";
    case Kind::native_gf180:
      return prepared.recipe.top_cell + ".gds";
  }
  return prepared.recipe.top_cell;
}

diag::Outcome<GeneratedRing> run_generator(cmd::CommandContext& ctx, editor::EditorState& editor,
                                           const Prepared& prepared) {
  sky130::GenerationHost host{ctx.registry(), ctx.services(), ctx.project().compat.magic_compat};
  CancelToken cancel{&ui::state(editor).interrupt_pending};
  const mask::ProgressHost& job = editor.mask.write_host;
  if (!job) {
    return place::generate_ring(prepared.recipe, prepared.request, editor, host, cancel);
  }
  // The job host reports progress and may cancel; the outcome is kept here.
  diag::Outcome<GeneratedRing> out = cancelled();
  (void)job(job_name(prepared), [&](const mask::Progress* progress) {
    if (progress != nullptr) {
      host.progress = [progress](double fraction) { progress->update(fraction); };
      cancel.job = progress->cancel;
    }
    out = place::generate_ring(prepared.recipe, prepared.request, editor, host, cancel);
    return out ? CommandResult::success() : CommandResult::failure(out.error());
  });
  return out;
}

CommandResult run_generate(cmd::CommandContext& ctx, editor::EditorState& editor, const cmd::Invocation& inv) {
  auto prepared = prepare(editor, inv.args);
  if (!prepared) {
    return fail(prepared.error());
  }
  auto ring = run_generator(ctx, editor, prepared.value());
  if (!ring) {
    return generation_failure(editor, ring.error());
  }
  CommandResult result = CommandResult::success(cmd::Value{ring.value().top_cell});
  result.diagnostics = std::move(prepared.value().warnings);
  return result;
}

CommandResult run_recipes(const editor::EditorState& editor, const cmd::Invocation& inv) {
  if (inv.args.size() != 1) {
    return usage();
  }
  const bool supplied = program_seal_policy(editor).supplied_by_program;
  cmd::Value::List rows;
  for (const Recipe& recipe : recipes_for(*editor.technology)) {
    rows.emplace_back(cmd::Value::List{recipe.name, std::string{kind_name(recipe.kind)},
                                       Decimal::nanometers(recipe.ring_per_side_nm).to_string(),
                                       std::int64_t{supplied ? 1 : 0}});
  }
  return CommandResult::success(cmd::Value{std::move(rows)});
}

CommandResult run_sealring(cmd::CommandContext& ctx, const cmd::Invocation& inv) {
  auto editor = cmd::require_editor(ctx);
  if (!editor) {
    return fail(editor.error());
  }
  const std::string_view sub = inv.args.empty() ? std::string_view{} : std::string_view{inv.args[0]};
  if (sub == "recipes") {
    return run_recipes(*editor.value(), inv);
  }
  if (sub == "generate") {
    return run_generate(ctx, *editor.value(), inv);
  }
  if (sub == "wrap") {
    return detail::run_wrap(ctx, *editor.value(), inv);
  }
  if (sub == "find") {
    return detail::run_find(*editor.value(), inv);
  }
  return usage();
}

}  // namespace

bool register_sealring_commands(cmd::CommandRegistry& registry) {
  cmd::CommandSpec spec{
      "sealring",
      "sealring recipes | generate <recipe> <width> [<height>] [options] | wrap [<recipe>] [-force] | find [<cell>]",
      "Lists the technology's seal ring recipes, generates a seal ring's cell files, wraps the top cell in a "
      "ring, or finds a placed ring (capability tapeout-seal-ring).",
      run_sealring};
  return !registry.add(std::move(spec)).has_value();
}

}  // namespace hefesto::tapeout::sealring
