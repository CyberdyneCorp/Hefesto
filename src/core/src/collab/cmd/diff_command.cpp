// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The `diff` command (openspec/changes/m10-diff-collab design D6).
//
// Owner: DIFF.

#include "hefesto/collab/cmd/diff_command.hpp"

#include <algorithm>
#include <atomic>
#include <charconv>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "hefesto/cmd/context.hpp"
#include "hefesto/cmd/host_access.hpp"
#include "hefesto/collab/cmd/comparison.hpp"
#include "hefesto/collab/cmd/sides.hpp"
#include "hefesto/collab/codes.hpp"
#include "hefesto/collab/diff/diff.hpp"
#include "hefesto/collab/git/git_service.hpp"
#include "hefesto/collab/snapshot/cell_text.hpp"
#include "hefesto/editor/editor_state.hpp"
#include "hefesto/mask/gen/progress.hpp"
#include "hefesto/mask/session.hpp"
#include "hefesto/ui/state.hpp"

namespace hefesto::collab {

namespace {

using cmd::CommandContext;
using cmd::CommandResult;
using cmd::Invocation;

constexpr std::string_view kSynopsis = "diff [-scope cell|hier|flat] [-metadata] [-json <file>] <a> [<b>]";

struct Request {
  DiffOptions options;
  std::optional<std::string> json;
  std::vector<std::string> sides;
  /// Git calls that failed while children were read; the diff then fails.
  std::shared_ptr<GitProblems> git_problems = std::make_shared<GitProblems>();
};

CommandResult usage(std::string text) {
  return CommandResult::failure(diag::make(codes::kDiffUsage, std::move(text) + "; usage: " + std::string{kSynopsis}));
}

std::optional<Scope> parse_scope(std::string_view word) {
  if (word == "cell") {
    return Scope::cell;
  }
  if (word == "hier") {
    return Scope::hier;
  }
  return word == "flat" ? std::optional{Scope::flat} : std::nullopt;
}

// Fills `request`; an error result for a usage error.
std::optional<CommandResult> parse(const Invocation& inv, Request& request) {
  const auto& args = inv.args;
  for (std::size_t i = 0; i < args.size(); ++i) {
    const std::string& a = args[i];
    const bool has_value = i + 1 < args.size();
    if (a == "-metadata") {
      request.options.metadata = true;
    } else if (a == "-scope" && has_value) {
      const auto scope = parse_scope(args[++i]);
      if (!scope) {
        return usage("Unknown scope \"" + args[i] + "\"");
      }
      request.options.scope = *scope;
    } else if (a == "-json" && has_value) {
      request.json = args[++i];
    } else if (a.starts_with('-') && a.size() > 1) {
      return usage("Unknown or incomplete option \"" + a + "\"");
    } else {
      request.sides.push_back(a);
    }
  }
  if (request.sides.empty() || request.sides.size() > 2) {
    return usage("Wrong number of sides");
  }
  return std::nullopt;
}

// The loaded cell `name`, or nullptr.
db::CellDef* loaded(const CommandContext& ctx, std::string_view name) {
  editor::EditorState* editor = ctx.editor();
  if (editor == nullptr) {
    return nullptr;
  }
  db::CellDef* def = editor->cells.find(name);
  return def != nullptr && def->flags().available ? def : nullptr;
}

// Children of a loaded side: loaded cells of the same name, else their
// files through the file resolver.
ChildResolver loaded_resolver(CommandContext& ctx) {
  ChildResolver files = file_resolver(ctx.services().files);
  return [&ctx, files](const std::string& location, const UseRec& use) -> std::optional<SideCell> {
    if (db::CellDef* def = loaded(ctx, use.child)) {
      return SideCell{write_cell_text(*ctx.editor(), *def), def->file_path().parent_path().string()};
    }
    return files(location, use);
  };
}

Side loaded_side(CommandContext& ctx, db::CellDef& def) {
  Side side;
  side.label = def.name();
  side.cell = def.name();
  side.top = SideCell{write_cell_text(*ctx.editor(), def), def.file_path().parent_path().string()};
  side.resolve = loaded_resolver(ctx);
  return side;
}

diag::Outcome<Side> saved_side(CommandContext& ctx, const std::string& word) {
  const std::string name = word.substr(6);
  db::CellDef* def = loaded(ctx, name);
  if (def == nullptr || def->file_path().empty()) {
    return diag::make(codes::kDiffSide, "Cell " + name + " is not loaded from a file; \"" + word + "\" names nothing");
  }
  return file_side(ctx.services().files, def->file_path().string(), word);
}

// `git:<revision>:<path>`; a relative path starts at the working directory,
// like the path of a file side.
diag::Outcome<Side> revision_side(CommandContext& ctx, const Request& request, const std::string& word) {
  editor::EditorState* editor = ctx.editor();
  if (editor == nullptr || editor->collab.git == nullptr) {
    return diag::make(codes::kGitUnavailable,
                      "Git revisions (\"" + word + "\") need the desktop git service, which is not available here");
  }
  auto specifier = parse_git_specifier(word);
  if (!specifier.ok()) {
    return specifier.error();
  }
  const platform::Path path = editor->cell_session.file_host().current_directory() / specifier.value().path;
  return git_side(*editor->collab.git, ctx.services().files, specifier.value().revision, path.string(), word,
                  request.git_problems);
}

diag::Outcome<Side> resolve_side(CommandContext& ctx, const Request& request, const std::string& word) {
  if (word.starts_with("git:")) {
    return revision_side(ctx, request, word);
  }
  if (word.starts_with("saved:")) {
    return saved_side(ctx, word);
  }
  if (db::CellDef* def = loaded(ctx, word)) {
    return loaded_side(ctx, *def);
  }
  return file_side(ctx.services().files, word, word);
}

// With one side, `b` is the loaded cell of the side's name.
diag::Outcome<Side> second_side(CommandContext& ctx, const Request& request, const Side& a) {
  if (request.sides.size() == 2) {
    return resolve_side(ctx, request, request.sides[1]);
  }
  db::CellDef* def = loaded(ctx, a.cell);
  if (def == nullptr) {
    return diag::make(codes::kDiffSide, "No loaded cell " + a.cell + " to compare \"" + request.sides[0] + "\" with");
  }
  return loaded_side(ctx, *def);
}

// The session's Ctrl-C flag, or nullptr without an editor.
const std::atomic<bool>* interrupt_flag(const CommandContext& ctx) {
  editor::EditorState* editor = ctx.editor();
  return editor == nullptr ? nullptr : &ui::state(*editor).interrupt_pending;
}

// The engine like the other long commands (design D6, D14): in the
// session's job host when there is one (the desktop's progress card, which
// can cancel), else in the foreground; Ctrl-C cancels either way. The
// engine asks the token per cell and per type, which is when the host's
// card ticks.
std::optional<Report> run_engine(CommandContext& ctx, const Side& a, const Side& b, const DiffOptions& options) {
  const std::atomic<bool>* interrupt = interrupt_flag(ctx);
  const auto interrupted = [interrupt] { return interrupt != nullptr && interrupt->load(); };
  editor::EditorState* editor = ctx.editor();
  if (editor == nullptr || !editor->mask.write_host) {
    return diff(a, b, options, interrupted);
  }
  std::optional<Report> out;
  (void)editor->mask.write_host("diff " + a.label, [&](const mask::Progress* progress) {
    const CancelToken token = [&] {
      if (progress != nullptr && progress->tick) {
        progress->tick();
      }
      return interrupted() || (progress != nullptr && progress->cancelled());
    };
    out = diff(a, b, options, token);
    return out ? CommandResult::success() : CommandResult::failure(diag::make(codes::kDiffCancelled, "cancelled"));
  });
  return out;
}

// A cancelled diff: Ctrl-C fails with no diagnostic of its own (the
// dispatcher reports `[Interrupted]` as it clears the flag); a Cancel of
// the job host reports COLLAB-DIFF-004.
CommandResult cancelled(const CommandContext& ctx) {
  const std::atomic<bool>* interrupt = interrupt_flag(ctx);
  if (interrupt != nullptr && interrupt->load()) {
    CommandResult result;
    result.status = cmd::Status::failed;
    result.raises = true;
    return result;
  }
  return CommandResult::failure(diag::make(codes::kDiffCancelled, "diff cancelled; nothing is reported"));
}

void print(CommandContext& ctx, std::string text) {
  if (text.empty()) {
    return;
  }
  if (text.ends_with('\n')) {
    text.pop_back();
  }
  ctx.emit(diag::make(codes::kDiffReport, std::move(text)));
}

// A `git:` side starts git, which a script, key macro, plugin or agent
// never may (docs/contributing/security.md, S-01).
std::optional<CommandResult> refuse_git_side(const CommandContext& ctx, const Invocation& inv,
                                             const Request& request) {
  const editor::EditorState* editor = ctx.editor();
  const bool git = std::any_of(request.sides.begin(), request.sides.end(),
                               [](const std::string& side) { return side.starts_with("git:"); });
  if (!git || editor == nullptr || editor->collab.git == nullptr) {
    return std::nullopt;
  }
  return cmd::refuse_host_access(inv, "diff: running git");
}

// For the shell's visual diff (Q-COLLAB-19).
void keep_comparison(CommandContext& ctx, const Request& request, const Side& a, const Side& b,
                     const Report& report) {
  editor::EditorState* editor = ctx.editor();
  if (editor != nullptr && editor->collab.keep_comparison) {
    editor->collab.comparison = std::make_shared<const Comparison>(
        Comparison{report, comparison_side(a, request.options), comparison_side(b, request.options)});
  }
}

// The JSON file, the text form and the Tcl value.
CommandResult publish(CommandContext& ctx, const Request& request, const Report& report) {
  for (const diag::Diagnostic& d : report.diagnostics) {
    ctx.emit(d);
  }
  if (request.json) {
    if (auto written = ctx.services().files.write_atomic(*request.json, to_json(report)); !written.ok()) {
      return CommandResult::failure(
          diag::make(codes::kDiffWrite, "Cannot write the diff report " + *request.json + ": " + written.error().text));
    }
  }
  print(ctx, to_text(report));
  return CommandResult::success(to_value(to_node(report)));
}

CommandResult run_diff(CommandContext& ctx, const Invocation& inv) {
  Request request;
  if (auto error = parse(inv, request)) {
    return std::move(*error);
  }
  if (auto refused = refuse_git_side(ctx, inv, request)) {
    return std::move(*refused);
  }
  request.options.magic_compat = ctx.project().compat.magic_compat;
  auto a = resolve_side(ctx, request, request.sides[0]);
  if (!a.ok()) {
    return CommandResult::failure(a.error());
  }
  auto b = second_side(ctx, request, a.value());
  if (!b.ok()) {
    return CommandResult::failure(b.error());
  }
  auto report = run_engine(ctx, a.value(), b.value(), request.options);
  if (!report) {
    return cancelled(ctx);
  }
  if (!request.git_problems->empty()) {
    return CommandResult::failure(request.git_problems->front());
  }
  keep_comparison(ctx, request, a.value(), b.value(), *report);
  return publish(ctx, request, *report);
}

cmd::Value number_value(const std::string& text) {
  std::int64_t v = 0;
  const auto [end, ec] = std::from_chars(text.data(), text.data() + text.size(), v);
  if (ec == std::errc{} && end == text.data() + text.size()) {
    return cmd::Value{v};
  }
  return cmd::Value{text};
}

}  // namespace

cmd::Value to_value(const Node& node) {
  switch (node.kind) {
    case Node::Kind::object: {
      cmd::Value::List list;
      for (const auto& [key, value] : node.fields) {
        list.emplace_back(key);
        list.push_back(to_value(value));
      }
      return cmd::Value{std::move(list)};
    }
    case Node::Kind::array: {
      cmd::Value::List list;
      for (const Node& item : node.items) {
        list.push_back(to_value(item));
      }
      return cmd::Value{std::move(list)};
    }
    case Node::Kind::string:
      return cmd::Value{node.text};
    case Node::Kind::number:
      return number_value(node.text);
    case Node::Kind::boolean:
      return cmd::Value{node.text == "true" ? 1 : 0};
    case Node::Kind::null:
      return cmd::Value{std::string{}};
  }
  return cmd::Value{};
}

bool register_diff_command(cmd::CommandRegistry& registry) {
  return !registry
              .add(cmd::CommandSpec{
                  "diff", std::string{kSynopsis},
                  "Compares two versions of a layout (a loaded cell, a cell file, saved:<cell> or "
                  "git:<rev>:<path>) and reports paint, instance, label, property and element differences; "
                  "-scope chooses one cell, the hierarchy or the flattened paint, -metadata also lists "
                  "timestamps, boxes and paths, -json writes the JSON report.",
                  run_diff})
              .has_value();
}

}  // namespace hefesto::collab
