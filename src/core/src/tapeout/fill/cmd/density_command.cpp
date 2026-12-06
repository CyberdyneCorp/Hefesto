// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// `density check|rules|report` (spec "Fill and density commands"; design
// D12, D13; Q-TAPEOUT-44, -50, -137):
// - `density check [<layout>...] [-rules <id>] [-o <dir>]` runs every rule
//   of the PDK's rule set (or `-rules <id>`) over the window's root cell, or
//   over each named layout (a GDS file is read into the session first, its
//   top cell named after the file, as check_density.py names it), and writes
//   <top>.json, <top>.txt and, for check-density rule sets,
//   <top>.check_density.log to `-o <dir>`, else to tapeout/density/ beside
//   the layout (Q-TAPEOUT-137). Result: `pass` or `fail` per layout. The run
//   goes through the session's long-operation host when there is one
//   (progress, Cancel) and stops at an interrupt (TAPEOUT-DENSITY-009).
// - `density rules` lists the rule sets of the session's PDK as Tcl lists
//   {id kind default origin}; `density rules <pdk>|<rule-set> -json <file>`
//   writes the rule set as a hefesto.density/1 rule list.
// - `density report [json|text]` prints the last report of the session.
//
// Owner: COMMANDS.

#include <array>
#include <atomic>
#include <cstdio>
#include <map>
#include <memory>
#include <mutex>
#include <string>
#include <utility>
#include <vector>

#include "hefesto/cmd/all_commands.hpp"
#include "hefesto/editor/editor_state.hpp"
#include "hefesto/mask/gen/progress.hpp"
#include "hefesto/tapeout/fill/api.hpp"
#include "hefesto/tapeout/fill/cmd/commands.hpp"
#include "hefesto/tapeout/fill/codes.hpp"
#include "hefesto/tapeout/fill/density/stepped.hpp"
#include "hefesto/tapeout/fill/report/report.hpp"
#include "hefesto/ui/state.hpp"
#include "internal.hpp"

namespace hefesto::tapeout::fill::cmd_detail {

namespace {

constexpr std::array<std::string_view, 2> kCheckValues = {"-rules", "-o"};
constexpr std::array<std::string_view, 1> kRulesValues = {"-json"};

// The last report of each session (`density report`).
class LastReports {
 public:
  void set(const editor::EditorState* editor, std::shared_ptr<const DensityReport> report) {
    const std::lock_guard<std::mutex> lock(mutex_);
    reports_[editor] = std::move(report);
  }
  std::shared_ptr<const DensityReport> get(const editor::EditorState* editor) {
    const std::lock_guard<std::mutex> lock(mutex_);
    const auto it = reports_.find(editor);
    return it == reports_.end() ? nullptr : it->second;
  }

 private:
  std::mutex mutex_;
  std::map<const editor::EditorState*, std::shared_ptr<const DensityReport>> reports_;
};

LastReports& last_reports() {
  static LastReports reports;
  return reports;
}

bool is_gds(const std::filesystem::path& path) {
  const std::string name = path.filename().string();
  for (const char* ext : {".gds", ".gds.gz", ".gds2", ".strm", ".gds2.gz"}) {
    const std::string_view e{ext};
    if (name.size() > e.size() && name.compare(name.size() - e.size(), e.size(), e) == 0) {
      return true;
    }
  }
  return false;
}

// check_density.py's top cell: the file name without its extensions.
std::string stem_of(const std::filesystem::path& path) {
  std::string name = path.filename().string();
  return name.substr(0, name.find('.'));
}

diag::Outcome<const RuleSet*> pick_rule_set(const RecipeCatalog& catalog, const std::string& variant,
                                            const Words& words) {
  const std::optional<std::string> id = words.value("-rules");
  const RuleSet* rules = id ? find_rule_set(catalog, *id) : default_rule_set(catalog, variant);
  if (rules == nullptr) {
    return diag::make(codes::kNoRuleSet, id ? "Unknown density rule set '" + *id + "'."
                                            : "No density rule set for the PDK '" + variant + "'.");
  }
  return rules;
}

// Runs check() through the session's long-operation host when present.
diag::Outcome<DensityReport> run_check(editor::EditorState& editor, DensityRequest request) {
  std::atomic<bool>& interrupt = ui::state(editor).interrupt_pending;
  request.controls.cancel = &interrupt;
  const mask::ProgressHost& job = editor.mask.write_host;
  if (!job) {
    return check(request);
  }
  diag::Outcome<DensityReport> out = diag::make(codes::kDensityCancelled, "The density check was cancelled.");
  (void)job("density " + request.top->name(), [&](const mask::Progress* progress) {
    if (progress != nullptr) {
      request.controls.progress = [progress](std::uint64_t done, std::uint64_t total) {
        progress->update(total > 0 ? static_cast<double>(done) / static_cast<double>(total) : 0.0);
      };
      request.controls.cancel = progress->cancel != nullptr ? progress->cancel : &interrupt;
    }
    out = check(request);
    return out ? CommandResult::success() : CommandResult::failure(out.error());
  });
  return out;
}

struct Target {
  db::CellDef* top = nullptr;
  std::string layout_file;            // as the reference text names it
  std::filesystem::path default_dir;  // tapeout/density beside the layout
};

diag::Outcome<Target> read_layout(cmd::CommandContext& ctx, editor::EditorState& editor, const std::string& word) {
  const std::filesystem::path path{word};
  const CommandResult read = run_nested(ctx, is_gds(path) ? std::vector<std::string>{"gds", "read", word}
                                                          : std::vector<std::string>{"load", word});
  if (!read.ok()) {
    return read.diagnostics.empty() ? diag::make(codes::kNoRuleSet, "Cannot read " + word) : read.diagnostics.front();
  }
  db::CellDef* top = editor.cells.find(stem_of(path));
  if (top == nullptr) {
    return diag::make(codes::kNoRuleSet, "No top cell '" + stem_of(path) + "' after reading " + word + ".");
  }
  return Target{top, path.filename().string(), path.parent_path() / "tapeout" / "density"};
}

diag::Outcome<Target> root_target(const editor::EditorState& editor) {
  db::CellDef* top = root_cell(editor);
  if (top == nullptr) {
    return diag::make(codes::kNoRuleSet, "density check: no layout is open.");
  }
  const std::filesystem::path file = top->file_path();
  const std::string name = file.empty() ? top->name() : file.filename().string();
  return Target{top, name, file.parent_path() / "tapeout" / "density"};
}

diag::Outcome<std::string> check_target(editor::EditorState& editor, const Target& target, const RuleSet& rules,
                                        const Words& words, platform::FileSystem& fs) {
  DensityRequest request;
  request.session = &editor;
  request.top = target.top;
  request.rules = &rules;
  diag::Outcome<DensityReport> report = run_check(editor, std::move(request));
  if (!report.ok()) {
    return report.error();
  }
  report.value().layout_file = target.layout_file;
  auto shared = std::make_shared<const DensityReport>(std::move(report).value());
  last_reports().set(&editor, shared);
  const std::optional<std::string> out = words.value("-o");
  ReportPaths paths{out ? std::filesystem::path{*out} : target.default_dir, target.top->name(), &fs};
  const diag::Status written = write_reports(*shared, paths);
  if (!written.ok()) {
    return written.error();
  }
  if (shared->stepped != nullptr && shared->stepped->too_small) {
    return too_small_error();  // after the log, as check_density.py (Q-TAPEOUT-242)
  }
  return std::string{shared->pass ? "pass" : "fail"};
}

CommandResult density_check(cmd::CommandContext& ctx, editor::EditorState& editor, const Words& words) {
  const std::string variant = pdk_variant(editor);
  diag::Outcome<RecipeCatalog> catalog = catalog_for(ctx, editor, variant);
  if (!catalog.ok()) {
    return fail(diag::make(codes::kNoRuleSet, catalog.error().text));
  }
  diag::Outcome<const RuleSet*> rules = pick_rule_set(catalog.value(), variant, words);
  if (!rules.ok()) {
    return fail(rules.error());
  }
  cmd::Value::List verdicts;
  const std::size_t count = std::max<std::size_t>(words.positional.size(), 1);
  for (std::size_t i = 0; i < count; ++i) {
    diag::Outcome<Target> target =
        words.positional.empty() ? root_target(editor) : read_layout(ctx, editor, words.positional[i]);
    diag::Outcome<std::string> verdict =
        target.ok() ? check_target(editor, target.value(), *rules.value(), words, ctx.services().files)
                    : diag::Outcome<std::string>{target.error()};
    if (!verdict.ok()) {
      return fail(verdict.error());
    }
    verdicts.emplace_back(verdict.value());
  }
  return CommandResult::success(verdicts.size() == 1 ? verdicts.front() : cmd::Value{std::move(verdicts)});
}

std::string number_or_null(const std::optional<double>& v) { return v ? python_repr(*v) : std::string{"null"}; }

std::string rule_json(const DensityRule& r) {
  const char* scope = r.scope == RuleScope::window ? "window" : r.scope == RuleScope::region ? "region" : "global";
  return "{\"id\": " + json_quote(r.id) + ", \"layer\": " + json_quote(r.layer) + ", \"scope\": \"" + scope +
         "\", \"min\": " + number_or_null(r.min) + ", \"max\": " + number_or_null(r.max) +
         ", \"window_um\": " + python_repr(static_cast<double>(r.window) / 1000.0) +
         ", \"step_um\": " + python_repr(static_cast<double>(r.step) / 1000.0) +
         ", \"blocking\": " + (r.blocking ? "true" : "false") +
         ", \"source\": " + json_quote(r.source.file + " @ " + r.source.ref + ": " + r.source.rule) + "}";
}

std::string rule_set_json(const RuleSet& set, std::string_view pdk) {
  std::string out = "{\n  \"schema\": \"" + std::string{kDensitySchema} + "\",\n  \"pdk\": " + json_quote(pdk) +
                    ",\n  \"rule_set\": " + json_quote(set.id) + ",\n  \"rule_set_origin\": " +
                    json_quote(set.origin) + ",\n  \"rules\": [";
  for (std::size_t i = 0; i < set.rules.size(); ++i) {
    out += std::string{i == 0 ? "\n" : ",\n"} + "    " + rule_json(set.rules[i]);
  }
  return out + "\n  ]\n}\n";
}

// `density rules [<pdk>|<rule-set>] [-json <file>]`.
CommandResult density_rules(cmd::CommandContext& ctx, const editor::EditorState& editor, const Words& words) {
  if (words.positional.size() > 1) {
    return usage(kDensitySynopsis);
  }
  const std::string name = words.positional.empty() ? pdk_variant(editor) : words.positional.front();
  const bool is_pdk = !family_of(name).empty();
  const std::string variant = is_pdk ? name : pdk_variant(editor);
  const std::optional<std::string> json = words.value("-json");
  if (!json && family_of(variant).empty()) {
    return CommandResult::success(cmd::Value{cmd::Value::List{}});  // a PDK without fill data: no rule sets
  }
  diag::Outcome<RecipeCatalog> catalog = catalog_for(ctx, editor, variant);
  if (!catalog.ok()) {
    return fail(diag::make(codes::kNoRuleSet, catalog.error().text));
  }
  if (json) {
    const RuleSet* set = is_pdk ? default_rule_set(catalog.value(), name) : find_rule_set(catalog.value(), name);
    if (set == nullptr) {
      return fail(diag::make(codes::kNoRuleSet, "No density rule set '" + name + "'."));
    }
    const diag::Status written = ctx.services().files.write_atomic(*json, rule_set_json(*set, variant));
    return written.ok() ? CommandResult::success(cmd::Value{set->id})
                        : fail(diag::make(codes::kDensityWrite, "Cannot write " + *json + ": " + written.error().text));
  }
  cmd::Value::List rows;
  for (const RuleSet& set : catalog.value().rule_sets) {
    rows.emplace_back(cmd::Value::List{set.id, set.kind == RuleSetKind::check_density ? "check-density" : "native",
                                       std::int64_t{set.is_default ? 1 : 0}, set.origin});
  }
  return CommandResult::success(cmd::Value{std::move(rows)});
}

CommandResult density_report(const editor::EditorState& editor, const Words& words) {
  const std::string format = words.positional.empty() ? "text" : words.positional.front();
  if (words.positional.size() > 1 || (format != "text" && format != "json")) {
    return usage(kDensitySynopsis);
  }
  const std::shared_ptr<const DensityReport> report = last_reports().get(&editor);
  if (report == nullptr) {
    return fail(diag::make(codes::kNoRuleSet, "No density report yet: run density check first."));
  }
  return CommandResult::success(cmd::Value{format == "json" ? to_json(*report) : to_table(*report)});
}

}  // namespace

CommandResult run_density(cmd::CommandContext& ctx, const cmd::Invocation& inv) {
  const std::string_view sub = inv.args.empty() ? std::string_view{} : std::string_view{inv.args.front()};
  if (sub != "check" && sub != "rules" && sub != "report") {
    return usage(kDensitySynopsis);
  }
  auto editor = cmd::require_editor(ctx);
  if (!editor) {
    return fail(editor.error());
  }
  const std::span<const std::string_view> values =
      sub == "check" ? std::span<const std::string_view>{kCheckValues}
                     : sub == "rules" ? std::span<const std::string_view>{kRulesValues} : std::span<const std::string_view>{};
  diag::Outcome<Words> words = split_words(inv.args, 1, values, {}, kDensitySynopsis);
  if (!words.ok()) {
    return fail(words.error());
  }
  if (sub == "check") {
    return density_check(ctx, *editor.value(), words.value());
  }
  if (sub == "rules") {
    return density_rules(ctx, *editor.value(), words.value());
  }
  return density_report(*editor.value(), words.value());
}

}  // namespace hefesto::tapeout::fill::cmd_detail
