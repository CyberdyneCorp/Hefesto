// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// `flow design new`, `flow config get|set` and `flow macro add`
// (digital-flow-run "Flow commands", "Design directory and configuration
// file", "Configuration editor", "Macros in the configuration"; Q-DIGITAL-11,
// -57, -58, -59, -64). The configuration is the one of `-design <dir>` (the
// current folder by default) or the file `-config <file>`; a folder with
// several configuration files needs `-config` (DIGITAL-CONFIG-002). `set`
// checks the value against the bundled catalogue of `-version <v>` (the
// newest tested LibreLane version by default) for the configuration's flow;
// a wrong type changes nothing (DIGITAL-CONFIG-003) and an unknown key is set
// with a DIGITAL-CONFIG-004 warning. Results are Tcl lists or words; every
// failure is a coded diagnostic raised as a Tcl error. Native commands: no
// magic-compat branch.
//
// Owner: CONFIG.

#include <algorithm>
#include <cctype>
#include <filesystem>
#include <map>
#include <string>
#include <utility>
#include <vector>

#include "digital/cmd/subcommands.hpp"
#include "hefesto/cmd/all_commands.hpp"
#include "hefesto/cmd/context.hpp"
#include "hefesto/diag/codes.hpp"
#include "hefesto/digital/block/store/store.hpp"
#include "hefesto/digital/codes.hpp"
#include "hefesto/digital/config/catalogue.hpp"
#include "hefesto/digital/config/design.hpp"
#include "hefesto/editor/editor_state.hpp"

namespace hefesto::digital {

namespace {

using cmd::CommandResult;
namespace cfg = config;

// Options of one invocation: flags with one value (repeatable), bare flags,
// positional words.
struct Words {
  std::multimap<std::string, std::string> values;
  std::vector<std::string> flags;
  std::vector<std::string> positional;

  [[nodiscard]] std::string value(const std::string& name, std::string fallback = {}) const {
    const auto it = values.find(name);
    return it == values.end() ? std::move(fallback) : it->second;
  }
  [[nodiscard]] bool has(const std::string& name) const {
    return values.count(name) > 0 || std::find(flags.begin(), flags.end(), name) != flags.end();
  }
};

// Splits args[from..] by the option names in `valued` (one value each) and
// `bare`; nullopt text on an unknown or incomplete option.
diag::Outcome<Words> split_words(const cmd::Invocation& inv, std::size_t from,
                                 std::initializer_list<std::string_view> valued,
                                 std::initializer_list<std::string_view> bare) {
  Words words;
  for (std::size_t i = from; i < inv.args.size(); ++i) {
    const std::string& word = inv.args[i];
    const bool takes_value = std::find(valued.begin(), valued.end(), word) != valued.end();
    const bool is_flag = std::find(bare.begin(), bare.end(), word) != bare.end();
    if (takes_value && i + 1 < inv.args.size()) {
      words.values.emplace(word, inv.args[++i]);
    } else if (is_flag) {
      words.flags.push_back(word);
    } else if (!word.empty() && word.front() == '-' && !takes_value && word.size() > 1 &&
               !std::isdigit(static_cast<unsigned char>(word[1]))) {
      return diag::make(hefesto::diag::codes::kCmdUsage, "flow: unknown option \"" + word + "\"");
    } else if (takes_value) {
      return diag::make(hefesto::diag::codes::kCmdUsage, "flow: option \"" + word + "\" needs a value");
    } else {
      words.positional.push_back(word);
    }
  }
  return words;
}

platform::Path absolute_path(const platform::Path& path) {
  std::error_code ec;
  const platform::Path full = std::filesystem::absolute(path, ec);
  return ec ? path : full.lexically_normal();
}

// The configuration file a command acts on (Q-DIGITAL-57).
diag::Outcome<platform::Path> chosen_config(platform::FileSystem& fs, const Words& words) {
  if (words.has("-config")) {
    return absolute_path(words.value("-config"));
  }
  std::error_code ec;
  const platform::Path dir = words.has("-design") ? absolute_path(words.value("-design")) : std::filesystem::current_path(ec);
  auto found = cfg::find_design_config(fs, dir);
  if (!found) {
    return found.error();
  }
  if (!found.value().chosen) {
    diag::Diagnostic several = found.value().notes.front();
    several.severity = diag::Severity::error;
    several.text += " with -config <file>";
    return several;
  }
  return *found.value().chosen;
}

// A failure raised as a Tcl error (warning codes such as DIGITAL-CONFIG-002
// and -028 are errors when they stop a command).
CommandResult failed(diag::Diagnostic error) {
  error.severity = diag::Severity::error;
  return detail::fail(std::move(error));
}

CommandResult with_notes(CommandResult result, const std::vector<diag::Diagnostic>& notes) {
  result.diagnostics.insert(result.diagnostics.end(), notes.begin(), notes.end());
  return result;
}

// --- flow design new -------------------------------------------------------------------

CommandResult design_new(cmd::CommandContext& ctx, const cmd::Invocation& inv) {
  constexpr std::string_view kUsage =
      "Usage: flow design new <dir> [-name <n>] [-verilog <file>]... [-clock-port <port>] [-clock-period <ns>] "
      "[-yaml]";
  auto words = split_words(inv, 2, {"-name", "-verilog", "-clock-port", "-clock-period"}, {"-yaml"});
  if (inv.args.size() < 2 || inv.args[1] != "new" || !words || words.value().positional.size() != 1) {
    return detail::usage(std::string{kUsage});
  }
  const Words& w = words.value();
  cfg::NewDesignRequest request;
  request.dir = absolute_path(w.positional.front());
  request.name = w.value("-name");
  for (auto [it, end] = w.values.equal_range("-verilog"); it != end; ++it) {
    request.verilog.emplace_back(it->second);
  }
  request.clock_port = w.value("-clock-port", "clk");
  request.clock_period = w.value("-clock-period", "10");
  request.format = w.has("-yaml") ? cfg::ConfigFormat::yaml : cfg::ConfigFormat::json;
  auto file = cfg::new_design(ctx.services().files, request);
  if (!file) {
    return failed(file.error());
  }
  return CommandResult::success(cmd::Value{file.value().string()});
}

// --- flow config get|set -----------------------------------------------------------------

// The key word as a path: `pdk::sky130*.FP_CORE_UTIL` names FP_CORE_UTIL in
// the `pdk::sky130*` section (LibreLane variable names hold no dot;
// Q-DIGITAL-72).
cfg::ConfigPath key_path(const std::string& key) {
  cfg::ConfigPath path;
  std::size_t from = 0;
  for (std::size_t dot = key.find('.'); dot != std::string::npos; dot = key.find('.', from)) {
    path.push_back(key.substr(from, dot - from));
    from = dot + 1;
  }
  path.push_back(key.substr(from));
  return path;
}

CommandResult config_get(cmd::CommandContext& ctx, const Words& w) {
  auto path = chosen_config(ctx.services().files, w);
  if (!path) {
    return failed(path.error());
  }
  auto doc = cfg::load_config(ctx.services().files, path.value());
  if (!doc) {
    return failed(doc.error());
  }
  if (doc.value().read_only()) {
    return failed(*doc.value().read_only_reason());
  }
  const cfg::ConfigNode* node = doc.value().get(key_path(w.positional[1]));
  if (node == nullptr) {
    return failed(diag::make(cfg::kConfigNoKey, path.value().string() + " has no key " + w.positional[1]));
  }
  return CommandResult::success(cmd::Value{cfg::tcl_text(*node)});
}

CommandResult config_set(cmd::CommandContext& ctx, const Words& w) {
  auto path = chosen_config(ctx.services().files, w);
  if (!path) {
    return failed(path.error());
  }
  auto doc = cfg::load_config(ctx.services().files, path.value());
  if (!doc) {
    return failed(doc.error());
  }
  const std::string version = w.value("-version", std::string{cfg::kNewestTestedVersion});
  const cfg::VariableCatalogue* catalogue = cfg::load_catalogue(version, cfg::config_flow(doc.value()));
  const cfg::ConfigPath key = key_path(w.positional[1]);
  auto value = cfg::value_from_word(w.positional[2], catalogue != nullptr ? catalogue->find(key.back()) : nullptr);
  if (!value) {
    return failed(value.error());
  }
  auto warnings = cfg::set_variable(doc.value(), key, value.value(), catalogue);
  if (!warnings) {
    return failed(warnings.error());
  }
  if (auto saved = cfg::save_config(ctx.services().files, path.value(), doc.value()); !saved) {
    return failed(saved.error());
  }
  return with_notes(CommandResult::success(cmd::Value{cfg::tcl_text(*doc.value().get(key))}), warnings.value());
}

CommandResult config_command(cmd::CommandContext& ctx, const cmd::Invocation& inv) {
  constexpr std::string_view kUsage =
      "Usage: flow config get <key> | set <key> <value> [-design <dir> | -config <file>] [-version <v>]";
  auto words = split_words(inv, 1, {"-design", "-config", "-version"}, {});
  if (!words) {
    return failed(words.error());
  }
  const Words& w = words.value();
  const auto& p = w.positional;
  if (p.size() == 2 && p[0] == "get") {
    return config_get(ctx, w);
  }
  if (p.size() == 3 && p[0] == "set") {
    return config_set(ctx, w);
  }
  return detail::usage(std::string{kUsage});
}

// --- flow macro add ------------------------------------------------------------------------

diag::Outcome<const BlockRecord*> stored_block(cmd::CommandContext& ctx, const std::string& name) {
  auto editor = cmd::require_editor(ctx);
  if (!editor) {
    return editor.error();
  }
  BlockStore* store = find_block_store(*editor.value());
  if (store == nullptr || !store->indexed()) {
    std::error_code ec;
    (void)open_project_blocks(*editor.value(), std::filesystem::current_path(ec), &ctx.services().files);
  }
  const BlockRecord* record = block_store(*editor.value()).find(name);
  if (record == nullptr) {
    return diag::make(codes::kBadName, "no block named " + name + " in the project");
  }
  if (!record->manifest) {
    return record->error ? *record->error : diag::make(codes::kBadManifest, "block " + name + " is unavailable");
  }
  return record;
}

CommandResult macro_add(cmd::CommandContext& ctx, const cmd::Invocation& inv) {
  constexpr std::string_view kUsage =
      "Usage: flow macro add <block> [<instance> <x> <y> <orientation>] [-design <dir> | -config <file>]";
  auto words = split_words(inv, 1, {"-design", "-config"}, {});
  if (!words) {
    return failed(words.error());
  }
  const auto& p = words.value().positional;
  if ((p.size() != 2 && p.size() != 6) || p[0] != "add") {
    return detail::usage(std::string{kUsage});
  }
  auto record = stored_block(ctx, p[1]);
  if (!record) {
    return failed(record.error());
  }
  auto path = chosen_config(ctx.services().files, words.value());
  if (!path) {
    return failed(path.error());
  }
  auto doc = cfg::load_config(ctx.services().files, path.value());
  if (!doc) {
    return failed(doc.error());
  }
  std::vector<MacroInstance> instances;
  if (p.size() == 6) {
    instances.push_back(MacroInstance{p[2], p[3], p[4], p[5]});
  }
  const Manifest& manifest = *record.value()->manifest;
  auto entry = cfg::macros_entry_value(manifest, absolute_path(record.value()->dir), path.value().parent_path(), instances);
  if (!entry) {
    return failed(entry.error());
  }
  if (auto ok = cfg::add_macro(doc.value(), manifest.name, entry.value()); !ok) {
    return failed(ok.error());
  }
  if (auto saved = cfg::save_config(ctx.services().files, path.value(), doc.value()); !saved) {
    return failed(saved.error());
  }
  return CommandResult::success(cmd::Value{cfg::compact_json(entry.value())});
}

}  // namespace

namespace detail {

cmd::Handler flow_config_handler(std::string_view subcommand) {
  if (subcommand == "design") {
    return design_new;
  }
  return subcommand == "config" ? cmd::Handler{config_command} : cmd::Handler{macro_add};
}

}  // namespace detail

}  // namespace hefesto::digital
