// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The `edit` tools (see edit_tools.hpp). Arguments are decoded completely
// before the first command runs, so a refused argument (off-grid, unknown
// layer, too many rectangles) changes nothing.
// Owner: TOOLS round 1 (openspec/changes/m11-agent-mcp-server design D3).

#include "hefesto/mcp/tools/edit/edit_tools.hpp"

#include <functional>
#include <map>
#include <string>
#include <vector>

#include "hefesto/cmd/prompt.hpp"
#include "hefesto/db/cell.hpp"
#include "hefesto/editor/editor_state.hpp"
#include "hefesto/mcp/codes.hpp"
#include "hefesto/mcp/tools/catalogue/catalogue.hpp"
#include "hefesto/mcp/tools/catalogue/support.hpp"

namespace hefesto::mcp::edit {

namespace {

using tools::CallContext;
using tools::ToolResult;

/// The result of a layout-changing tool: names the edit cell as changed.
ToolResult changed(ToolResult r, const db::CellDef* def) {
  if (!r.is_error && def != nullptr) {
    r.cells_changed.push_back(def->name());
  }
  return r;
}

ToolResult open_cell(CallContext& ctx, const Json& args) {
  support::Runner run{ctx};
  (void)run.run("load", {support::string_arg(args, "cell"), "-fail"});
  return run.finish_with_last();
}

ToolResult edit_cell(CallContext& ctx, const Json& args) {
  const bool has_cell = args.contains("cell");
  if (has_cell == args.contains("instance")) {
    return support::error(codes::kSchemaMismatch, "edit_cell takes exactly one of `cell` and `instance`.");
  }
  support::Runner run{ctx};
  if (has_cell) {
    (void)run.run("load", {support::string_arg(args, "cell"), "-fail"});
  } else {
    (void)run.run("edit", {support::string_arg(args, "instance")});
  }
  return run.finish_with_last();
}

ToolResult new_cell(CallContext& ctx, const Json& args) {
  const std::string cell = support::string_arg(args, "cell");
  support::Runner run{ctx};
  if (run.run("cellname", {"create", cell})) {
    (void)run.run("load", {cell});
  }
  ToolResult r = run.finish_with_last();
  if (!r.is_error) {
    r.cells_changed.push_back(cell);
  }
  return r;
}

ToolResult set_box(CallContext& ctx, const Json& args) {
  const auto rect = support::rect_arg(ctx, args.at("rect"));
  if (!rect) {
    return support::error(rect.error());
  }
  support::Runner run{ctx};
  if (run.run("box", support::box_args(rect.value()))) {
    (void)run.run("box", {"values"});
  }
  return run.finish_with_last();
}

/// `layers` joined by commas, or `*` (every layer).
diag::Outcome<std::string> layer_list(CallContext& ctx, const Json& args) {
  if (!args.contains("layers")) {
    return std::string{"*"};
  }
  std::string list;
  for (const Json& layer : args.at("layers")) {
    const auto name = support::layer_arg(ctx, layer);
    if (!name) {
      return name.error();
    }
    list += (list.empty() ? "" : ",") + name.value();
  }
  return list;
}

/// The commands that make the selection `sel` (mode area, cell, current or
/// clear), run through `run`. False when a command failed; an argument
/// error is returned in `refused`.
bool make_selection(CallContext& ctx, support::Runner& run, const Json& sel, std::optional<diag::Diagnostic>& refused) {
  const std::string mode = support::string_arg(sel, "mode");
  if (mode == "clear") {
    return run.run("select", {"clear"});
  }
  if (mode == "cell") {
    return run.run("select", {"cell", support::string_arg(sel, "instance")});
  }
  if (mode != "area") {
    return true;  // current
  }
  if (!sel.contains("rect")) {
    refused = diag::make(codes::kSchemaMismatch, "select mode area needs `rect`.");
    return false;
  }
  const auto rect = support::rect_arg(ctx, sel.at("rect"));
  const auto layers = layer_list(ctx, sel);
  if (!rect || !layers) {
    refused = !rect ? rect.error() : layers.error();
    return false;
  }
  return run.run("box", support::box_args(rect.value())) && run.run("select", {"area", layers.value()});
}

ToolResult select(CallContext& ctx, const Json& args) {
  support::Runner run{ctx};
  std::optional<diag::Diagnostic> refused;
  (void)make_selection(ctx, run, args, refused);
  return refused ? support::error(*refused) : run.finish_with_last();
}

/// Decodes `rects` (at most kMaxRects, MCP-LIMIT-004).
diag::Outcome<std::vector<db::Rect>> rects_arg(CallContext& ctx, const Json& args) {
  const Json& list = args.at("rects");
  if (list.size() > catalogue::kMaxRects) {
    return diag::make(codes::kTooManyItems, "At most 10000 rectangles per call.");
  }
  std::vector<db::Rect> rects;
  rects.reserve(list.size());
  for (const Json& r : list) {
    auto rect = support::rect_arg(ctx, r);
    if (!rect) {
      return rect.error();
    }
    rects.push_back(rect.value());
  }
  return rects;
}

/// `box values <r>; <command> <word>` per rectangle (paint and erase).
ToolResult per_rect(CallContext& ctx, const Json& args, const std::string& command, const std::string& word) {
  const auto def = support::edit_cell(ctx, args);
  if (!def) {
    return support::error(def.error());
  }
  const auto rects = rects_arg(ctx, args);
  if (!rects) {
    return support::error(rects.error());
  }
  support::Runner run{ctx};
  for (const db::Rect& r : rects.value()) {
    if (!run.run("box", support::box_args(r)) || !run.run(command, {word})) {
      break;
    }
  }
  return changed(run.finish_with_last(), def.value());
}

ToolResult paint(CallContext& ctx, const Json& args) {
  const auto layer = support::layer_arg(ctx, args.at("layer"));
  if (!layer) {
    return support::error(layer.error());
  }
  return per_rect(ctx, args, "paint", layer.value());
}

ToolResult erase(CallContext& ctx, const Json& args) {
  const auto layers = layer_list(ctx, args);
  if (!layers) {
    return support::error(layers.error());
  }
  return per_rect(ctx, args, "erase", layers.value());
}

/// The words after the text of `label`: the long form when any of font,
/// size, rotate or offset is given, else `[justify [layer]]`.
diag::Outcome<std::vector<std::string>> label_words(CallContext& ctx, const Json& args) {
  std::vector<std::string> words{support::string_arg(args, "text")};
  const std::string justify = support::string_arg(args, "justify", args.contains("layer") ? "center" : "");
  std::string layer;
  if (args.contains("layer")) {
    const auto l = support::layer_arg(ctx, args.at("layer"));
    if (!l) {
      return l.error();
    }
    layer = l.value();
  }
  const bool long_form = args.contains("font") || args.contains("size") || args.contains("rotate") ||
                         args.contains("offset");
  if (long_form) {
    words.push_back(support::string_arg(args, "font", "default"));
    db::Coord size = 0;
    if (args.contains("size")) {
      const auto s = support::length_arg(ctx, args.at("size"));
      if (!s) {
        return s.error();
      }
      size = s.value();
    }
    db::Point offset{};
    if (args.contains("offset")) {
      const auto o = support::point_arg(ctx, args.at("offset"));
      if (!o) {
        return o.error();
      }
      offset = o.value();
    }
    words.insert(words.end(), {support::iu_arg(size), std::to_string(support::int_arg(args, "rotate", 0)),
                               support::iu_arg(offset.x), support::iu_arg(offset.y),
                               justify.empty() ? std::string{"center"} : justify});
  } else if (!justify.empty()) {
    words.push_back(justify);
  }
  if (!layer.empty()) {
    words.push_back(layer);
  }
  return words;
}

ToolResult label(CallContext& ctx, const Json& args) {
  const auto def = support::edit_cell(ctx, args);
  if (!def) {
    return support::error(def.error());
  }
  if (support::string_arg(args, "text").empty()) {
    return support::error(codes::kSchemaMismatch, "The label text is empty.");
  }
  const auto rect = support::rect_arg(ctx, args.at("rect"), true);
  const auto words = label_words(ctx, args);
  if (!rect || !words) {
    return support::error(!rect ? rect.error() : words.error());
  }
  support::Runner run{ctx};
  if (run.run("box", support::box_args(rect.value()))) {
    (void)run.run("label", words.value());
  }
  return changed(run.finish_with_last(), def.value());
}

ToolResult port(CallContext& ctx, const Json& args) {
  const auto def = support::edit_cell(ctx, args);
  if (!def) {
    return support::error(def.error());
  }
  const std::string name = support::string_arg(args, "label");
  std::vector<std::string> make{name, "make"};
  if (args.contains("index")) {
    make.push_back(std::to_string(support::int_arg(args, "index", 0)));
  }
  for (const Json& d : args.value("direction", Json::array())) {
    make.push_back(d.get<std::string>());
  }
  support::Runner run{ctx};
  bool ok = run.run("port", make);
  for (const char* key : {"class", "use"}) {
    if (ok && args.contains(key)) {
      ok = run.run("port", {name, key, support::string_arg(args, key)});
    }
  }
  return changed(run.finish_with_last(), def.value());
}

/// copy and move: the selection, then `<command> dx dy` or `<command> to x y`.
ToolResult copy_or_move(CallContext& ctx, const Json& args, const std::string& command) {
  const auto def = support::edit_cell(ctx, args);
  if (!def) {
    return support::error(def.error());
  }
  if (args.contains("by") == args.contains("to")) {
    return support::error(codes::kSchemaMismatch, command + " takes exactly one of `by` and `to`.");
  }
  const bool to = args.contains("to");
  const auto p = support::point_arg(ctx, args.at(to ? "to" : "by"));
  if (!p) {
    return support::error(p.error());
  }
  std::vector<std::string> words;
  if (to) {
    words.emplace_back("to");
  }
  words.push_back(support::iu_arg(p.value().x));
  words.push_back(support::iu_arg(p.value().y));
  support::Runner run{ctx};
  std::optional<diag::Diagnostic> refused;
  if (make_selection(ctx, run, args.at("select"), refused)) {
    (void)run.run(command, words);
  }
  return refused ? support::error(*refused) : changed(run.finish_with_last(), def.value());
}

ToolResult copy(CallContext& ctx, const Json& args) { return copy_or_move(ctx, args, "copy"); }
ToolResult move(CallContext& ctx, const Json& args) { return copy_or_move(ctx, args, "move"); }

ToolResult delete_tool(CallContext& ctx, const Json& args) {
  const auto def = support::edit_cell(ctx, args);
  if (!def) {
    return support::error(def.error());
  }
  support::Runner run{ctx};
  std::optional<diag::Diagnostic> refused;
  if (make_selection(ctx, run, args.at("select"), refused)) {
    (void)run.run("delete");
  }
  return refused ? support::error(*refused) : changed(run.finish_with_last(), def.value());
}

ToolResult place_instance(CallContext& ctx, const Json& args) {
  const auto def = support::edit_cell(ctx, args);
  if (!def) {
    return support::error(def.error());
  }
  const auto at = support::point_arg(ctx, args.at("at"));
  if (!at) {
    return support::error(at.error());
  }
  std::vector<std::string> getcell{support::string_arg(args, "child")};
  if (args.contains("orientation")) {
    getcell.push_back(support::string_arg(args, "orientation"));
  }
  support::Runner run{ctx};
  bool ok = run.run("box", {"position", support::iu_arg(at.value().x), support::iu_arg(at.value().y)}) &&
            run.run("getcell", getcell);
  if (ok && args.contains("id")) {
    (void)run.run("identify", {support::string_arg(args, "id")});
  }
  return changed(run.finish_with_last(), def.value());
}

ToolResult undo_redo(CallContext& ctx, const Json& args, const std::string& command) {
  support::Runner run{ctx};
  (void)run.run(command, {std::to_string(support::int_arg(args, "steps", 1))});
  return run.finish_with_last();
}

ToolResult undo(CallContext& ctx, const Json& args) { return undo_redo(ctx, args, "undo"); }
ToolResult redo(CallContext& ctx, const Json& args) { return undo_redo(ctx, args, "redo"); }

/// Answers `yes` to `save`'s "File ... already exists. Overwrite it" while
/// a save_cell with `overwrite` true runs (the explicit argument that answers
/// the question, Q-AGENT-14); every other question goes to the host that
/// was installed before.
class OverwriteAnswer final : public cmd::PromptHost {
 public:
  explicit OverwriteAnswer(editor::EditorState& editor) : editor_(editor), previous_(editor.prompt) {
    editor_.prompt = this;
  }
  ~OverwriteAnswer() override { editor_.prompt = previous_; }
  OverwriteAnswer(const OverwriteAnswer&) = delete;
  OverwriteAnswer& operator=(const OverwriteAnswer&) = delete;

  [[nodiscard]] std::size_t ask(std::string_view question, std::span<const std::string> answers,
                                std::size_t default_answer) override {
    return try_ask(question, answers, default_answer).value_or(default_answer);
  }
  [[nodiscard]] std::optional<std::size_t> try_ask(std::string_view question, std::span<const std::string> answers,
                                                   std::size_t default_answer) override {
    if (question.find("already exists") != std::string_view::npos) {
      for (std::size_t i = 0; i < answers.size(); ++i) {
        if (answers[i] == "yes") {
          return i;
        }
      }
    }
    if (previous_ == nullptr) {
      return std::nullopt;
    }
    return previous_->try_ask(question, answers, default_answer);
  }

 private:
  editor::EditorState& editor_;
  cmd::PromptHost* previous_;
};

/// `file` (project-relative) as `save` resolves it: in the session's working
/// directory, the project folder of `hefesto-cli mcp`.
platform::Path in_working_directory(CallContext& ctx, const std::string& file) {
  if (ctx.editor != nullptr && ctx.editor->cell_session.host != nullptr) {
    const platform::Path cwd = ctx.editor->cell_session.host->current_directory();
    if (!cwd.empty()) {
      return cwd / file;
    }
  }
  return file;
}

ToolResult save_cell(CallContext& ctx, const Json& args) {
  const auto def = support::edit_cell(ctx, args);
  if (!def) {
    return support::error(def.error());
  }
  const std::string path = support::string_arg(args, "path", def.value()->name() + ".mag");
  if (path.empty()) {
    return support::error(codes::kSchemaMismatch, "The path is empty.");
  }
  if (const diag::Status checked = support::relative_path(path); !checked.ok()) {
    return support::error(checked.error());
  }
  const bool overwrite = args.value("overwrite", false);
  const std::string file = path.ends_with(".mag") || path.ends_with(".tcl") ? path : path + ".mag";
  if (!overwrite && ctx.files != nullptr && ctx.files->exists(in_working_directory(ctx, file))) {
    return support::error(codes::kPromptRefused, "File " + file + " already exists; save_cell replaces it only with "
                                                 "\"overwrite\": true.");
  }
  std::optional<OverwriteAnswer> answer;
  if (overwrite && ctx.editor != nullptr) {
    answer.emplace(*ctx.editor);
  }
  support::Runner run{ctx};
  (void)run.run("save", {path});
  // Saving changes no layout: no cell is reported as changed, so the
  // provenance hook does not modify the cell that was just written.
  return run.finish_with_last();
}

const std::map<std::string, tools::ToolFn, std::less<>>& functions() {
  static const std::map<std::string, tools::ToolFn, std::less<>> kFunctions = {
      {"open_cell", open_cell}, {"edit_cell", edit_cell}, {"new_cell", new_cell},
      {"set_box", set_box},     {"select", select},       {"paint", paint},
      {"erase", erase},         {"label", label},         {"port", port},
      {"copy", copy},           {"move", move},           {"delete", delete_tool},
      {"place_instance", place_instance},                 {"undo", undo},
      {"redo", redo},           {"save_cell", save_cell},
  };
  return kFunctions;
}

}  // namespace

void register_edit_tools(tools::Registry& registry) {
  for (const catalogue::ToolSpec& spec : catalogue::edit_specs()) {
    // The registry runs each call inside run_with_undo_step (one step
    // `MCP <tool> (<client>)`, rolled back on cancel or deadline).
    support::add(registry, spec, functions().at(spec.name));
  }
}

}  // namespace hefesto::mcp::edit
