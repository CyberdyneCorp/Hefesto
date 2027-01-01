// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors

#include "options.hpp"

#include <algorithm>
#include <cctype>
#include <charconv>
#include <iterator>
#include <system_error>
#include <utility>

namespace hefesto::cli {

namespace {

class ArgParser {
 public:
  explicit ArgParser(std::span<const std::string_view> args) : args_(args) {}

  ParsedArgs run() {
    while (!result_.error && index_ < args_.size()) {
      const std::string_view arg = args_[index_++];
      if (options_ended_ || arg == "-" || arg.empty() || arg.front() != '-') {
        add_positional(arg);
      } else {
        parse_option(arg);
      }
    }
    check_ops();
    check_shuttle();
    check_fill();
    check_netlist();
    check_block_import();
    check_signoff();
    check_flow_run();
    check_digital_results();
    return std::move(result_);
  }

 private:
  void add_positional(std::string_view arg) {
    using Kind = ScriptSource::Kind;
    if (is_layout_file(arg)) {
      result_.options.files.emplace_back(arg);
      return;
    }
    const Kind kind = arg == "-" ? Kind::standard_input : Kind::file;
    result_.options.sources.push_back({kind, std::string{arg}});
  }

  // Value of an option given as "--name=value" or "--name value" / "-x value".
  std::optional<std::string_view> value_of(std::string_view arg, std::string_view name) {
    if (arg.size() > name.size() && arg[name.size()] == '=') {
      return arg.substr(name.size() + 1);
    }
    if (index_ >= args_.size()) {
      fail(std::string{name} + " needs an argument");
      return std::nullopt;
    }
    return args_[index_++];
  }

  [[nodiscard]] static bool is_option(std::string_view arg, std::string_view name) {
    return arg == name || (arg.size() > name.size() && arg.substr(0, name.size()) == name && arg[name.size()] == '=');
  }

  void parse_option(std::string_view arg) {
    if (parse_signoff_option(arg)) {  // --signoff, --profile, --out
      return;
    }
    if (parse_flag(arg)) {
      return;
    }
    if (is_option(arg, "-T")) {
      set_value(arg, "-T", [this](std::string_view v) { result_.options.tech = std::string{v}; });
    } else if (is_option(arg, "-c")) {
      set_value(arg, "-c", [this](std::string_view v) {
        result_.options.sources.push_back({ScriptSource::Kind::inline_text, std::string{v}});
      });
    } else if (is_option(arg, "--diagnostics")) {
      set_value(arg, "--diagnostics", [this](std::string_view v) { set_format(v); });
    } else if (is_option(arg, "--log-dir")) {
      set_value(arg, "--log-dir", [this](std::string_view v) { result_.options.log_dir = std::filesystem::path{v}; });
    } else if (is_option(arg, "--project")) {
      set_value(arg, "--project", [this](std::string_view v) { result_.options.project = std::filesystem::path{v}; });
    } else if (is_option(arg, "--pdk-root")) {
      set_value(arg, "--pdk-root", [this](std::string_view v) { result_.options.pdk_root = std::filesystem::path{v}; });
    } else if (is_option(arg, "--setting")) {
      set_value(arg, "--setting", [this](std::string_view v) { add_setting(v); });
    } else if (is_option(arg, "--trust-pdk")) {
      set_value(arg, "--trust-pdk", [this](std::string_view v) { result_.options.trust_pdk.emplace_back(v); });
    } else if (is_option(arg, "--script-time-limit")) {
      set_value(arg, "--script-time-limit", [this](std::string_view v) { set_time_limit(v); });
    } else if (is_option(arg, "--strip-reflibs")) {
      set_value(arg, "--strip-reflibs",
                [this](std::string_view v) { result_.options.strip_reflibs = std::filesystem::path{v}; });
    } else if (!parse_netlist_option(arg) && !parse_shuttle_option(arg) && !parse_block_import_option(arg) &&
               !parse_fill_option(arg) && !parse_flow_run_option(arg) && !parse_digital_results_option(arg) &&
               !parse_ops_option(arg) && !parse_plugin_flag(arg)) {
      fail("unknown option '" + std::string{arg} + "'");
    }
  }

  // --netlist, -o, --pdk and --lvs; false when `arg` is none of them.
  bool parse_netlist_option(std::string_view arg) {
    if (is_option(arg, "--netlist")) {
      set_value(arg, "--netlist", [this](std::string_view v) { netlist_.schematic = std::string{v}; });
      netlist_given_ = true;
    } else if (is_option(arg, "-o")) {
      set_value(arg, "-o", [this](std::string_view v) { netlist_.output = std::string{v}; });
    } else if (is_option(arg, "--pdk")) {
      set_value(arg, "--pdk", [this](std::string_view v) { netlist_.pdk = std::string{v}; });
    } else if (arg == "--lvs") {
      netlist_.lvs = true;
    } else {
      return false;
    }
    return true;
  }

  // -o, --lvs and --pdk belong to --netlist, which runs no scripts; the
  // --pdk of --signoff is moved there.
  void check_netlist() {
    if (result_.error) {
      return;
    }
    if (signoff_given_ && !netlist_given_) {
      signoff_.pdk = std::exchange(netlist_.pdk, std::nullopt);
    }
    if (netlist_given_) {
      if (!result_.options.sources.empty() || !result_.options.files.empty() || result_.options.magic_mode) {
        fail("--netlist takes no scripts, layout files or --magic");
        return;
      }
      result_.options.netlist = netlist_;
    } else if (netlist_ != NetlistRequest{}) {
      fail("-o, --lvs and --pdk need --netlist");
    }
  }

  // --signoff <file>, --profile and --out (tapeout-signoff-checklist "Sign-off
  // command and headless mode"); false when `arg` is none of them.
  bool parse_signoff_option(std::string_view arg) {
    if (is_option(arg, "--signoff")) {
      set_value(arg, "--signoff", [this](std::string_view v) { signoff_.input = std::filesystem::path{v}; });
      signoff_given_ = true;
    } else if (is_option(arg, "--profile")) {
      set_value(arg, "--profile", [this](std::string_view v) { signoff_.profile = std::string{v}; });
    } else if (is_option(arg, "--out")) {
      set_value(arg, "--out", [this](std::string_view v) { signoff_.out = std::filesystem::path{v}; });
    } else {
      return false;
    }
    return true;
  }

  // --signoff takes no scripts, layout files or other modes; --profile and
  // --out need it.
  void check_signoff() {
    if (result_.error) {
      return;
    }
    const Options& o = result_.options;
    if (!signoff_given_) {
      if (signoff_ != SignoffModeOptions{}) {
        fail("--profile and --out need --signoff");
      }
      return;
    }
    if (!o.sources.empty() || !o.files.empty() || o.magic_mode || o.netlist || o.shuttle || o.block_import ||
        density_given_ || fill_given_ || flow_mode()) {
      fail("--signoff takes no scripts, layout files, --magic, --netlist, --shuttle, --block-import, --density, "
           "--fill, --flow-run, --flow-results or --macro-export");
      return;
    }
    result_.options.signoff = signoff_;
  }

  // --shuttle, --top, --slot, --zip and --draft; false when `arg` is none
  // of them (-o is read by parse_netlist_option and moved here).
  bool parse_shuttle_option(std::string_view arg) {
    if (is_option(arg, "--shuttle")) {
      set_value(arg, "--shuttle", [this](std::string_view v) { shuttle_.profile = std::string{v}; });
      shuttle_given_ = true;
    } else if (is_option(arg, "--top")) {
      set_value(arg, "--top", [this](std::string_view v) { shuttle_.top = std::string{v}; });
    } else if (is_option(arg, "--slot")) {
      set_value(arg, "--slot", [this](std::string_view v) { shuttle_.slot = std::string{v}; });
    } else if (is_option(arg, "--zip")) {
      set_value(arg, "--zip", [this](std::string_view v) { shuttle_.zip = std::filesystem::path{v}; });
    } else if (arg == "--draft") {
      shuttle_.draft = true;
    } else {
      return false;
    }
    return true;
  }

  // --shuttle needs -o <folder> and takes no scripts, layout files, --magic
  // or --netlist; --top, --slot, --zip and --draft need --shuttle.
  void check_shuttle() {
    if (result_.error) {
      return;
    }
    if (!shuttle_given_) {
      if (shuttle_ != tapeout::shuttle::CliShuttleOptions{}) {
        fail("--top, --slot, --zip and --draft need --shuttle");
      }
      return;
    }
    const auto& o = result_.options;
    if (netlist_given_ || !o.sources.empty() || !o.files.empty() || o.magic_mode) {
      fail("--shuttle takes no scripts, layout files, --magic or --netlist");
    } else if (!netlist_.output) {
      fail("--shuttle needs -o <folder>");
    } else {
      shuttle_.folder = std::filesystem::path{*netlist_.output};
      netlist_.output.reset();
      shuttle_.project = o.project;
      result_.options.shuttle = shuttle_;
    }
  }

  void set_time_limit(std::string_view text) {
    std::uint32_t seconds = 0;
    const auto [end, error] = std::from_chars(text.data(), text.data() + text.size(), seconds);
    if (error != std::errc{} || end != text.data() + text.size()) {
      fail("--script-time-limit: not a number of seconds: '" + std::string{text} + "'");
      return;
    }
    result_.options.script_time_limit = seconds;
  }

  // Options without an argument; false when `arg` is not one of them.
  bool parse_flag(std::string_view arg) {
    auto& o = result_.options;
    if (arg == "--help" || arg == "-h") {
      o.show_help = true;
    } else if (arg == "--version") {
      o.show_version = true;
    } else if (arg == "--diagnostic-codes") {
      o.show_codes = true;
    } else if (arg.starts_with("--diagnostic-codes=")) {
      o.show_codes = true;
      o.codes_area = std::string{arg.substr(std::string_view{"--diagnostic-codes="}.size())};
    } else if (arg == "--interactive") {
      o.interactive = true;
    } else if (arg == "--no-log") {
      o.no_log = true;
    } else if (arg == "--netgen") {
      o.netgen_mode = true;
      o.diagnostics = diag::Format::magic;
    } else if (arg == "--") {
      options_ended_ = true;
    } else if (arg == "--magic") {
      o.magic_mode = true;
      o.magic_args.assign(args_.begin() + static_cast<std::ptrdiff_t>(index_), args_.end());
      index_ = args_.size();
    } else {
      return false;
    }
    return true;
  }

  template <typename Apply>
  void set_value(std::string_view arg, std::string_view name, Apply apply) {
    if (const auto value = value_of(arg, name)) {
      apply(*value);
    }
  }

  void set_format(std::string_view value) {
    if (const auto fmt = diag::parse_format(value)) {
      result_.options.diagnostics = *fmt;
    } else {
      fail("--diagnostics expects text, json or magic, got '" + std::string{value} + "'");
    }
  }

  void add_setting(std::string_view text) {
    const auto equals = text.find('=');
    if (equals == std::string_view::npos || equals == 0) {
      fail("--setting expects <name>=<value>, got '" + std::string{text} + "'");
      return;
    }
    result_.options.settings.emplace_back(std::string{text.substr(0, equals)}, std::string{text.substr(equals + 1)});
  }

  void fail(std::string text) {
    if (!result_.error) {
      result_.error = std::move(text);
    }
  }

  // --block-import <source> and --name <n> (m10-digital-flow task 5.6);
  // false when `arg` is neither.
  bool parse_block_import_option(std::string_view arg) {
    if (is_option(arg, "--block-import")) {
      set_value(arg, "--block-import", [this](std::string_view v) { block_import_.source = std::string{v}; });
      block_import_given_ = true;
    } else if (is_option(arg, "--name")) {
      set_value(arg, "--name", [this](std::string_view v) { block_import_.name = std::string{v}; });
    } else {
      return false;
    }
    return true;
  }

  // --block-import takes no scripts, layout files, --magic, --netlist or
  // --shuttle; --name needs --block-import.
  void check_block_import() {
    if (result_.error) {
      return;
    }
    const auto& o = result_.options;
    if (!block_import_given_) {
      if (block_import_.name) {
        fail("--name needs --block-import");
      }
      return;
    }
    if (netlist_given_ || shuttle_given_ || !o.sources.empty() || !o.files.empty() || o.magic_mode) {
      fail("--block-import takes no scripts, layout files, --magic, --netlist or --shuttle");
      return;
    }
    block_import_.project = o.project ? o.project->string() : std::string{};
    result_.options.block_import = block_import_;
  }

  // --density, --fill, --rules, -keep and -gds_layers; false when `arg` is
  // none of them (-o is read by parse_netlist_option and moved here).
  bool parse_fill_option(std::string_view arg) {
    if (is_option(arg, "--density")) {
      set_value(arg, "--density", [this](std::string_view v) { density_.layout = std::filesystem::path{v}; });
      density_given_ = true;
    } else if (is_option(arg, "--fill")) {
      set_value(arg, "--fill", [this](std::string_view v) { fill_.layout = std::filesystem::path{v}; });
      fill_given_ = true;
    } else if (is_option(arg, "--rules")) {
      set_value(arg, "--rules", [this](std::string_view v) { density_.rules = std::string{v}; });
    } else if (is_option(arg, "-gds_layers")) {
      set_value(arg, "-gds_layers", [this](std::string_view v) { fill_.gds_layers = std::string{v}; });
    } else if (arg == "-keep") {
      fill_.keep = true;
    } else {
      return false;
    }
    return true;
  }

  // --flow-run <design dir>, --allow-external-flow and the run options
  // (m10-digital-flow task 9.10); false when `arg` is none of them.
  bool parse_flow_run_option(std::string_view arg) {
    if (is_option(arg, "--flow-run")) {
      set_value(arg, "--flow-run", [this](std::string_view v) { flow_run_.design = std::string{v}; });
      flow_run_given_ = true;
      return true;
    }
    if (arg == "--allow-external-flow") {
      flow_run_.allow_external_flow = true;
      flow_run_words_ = true;
      return true;
    }
    static constexpr std::string_view kRunOptions[] = {"-tag", "-flow", "-from", "-to",      "-skip", "-only",
                                                       "-j",   "-pdk",  "-scl",  "-install", "-rerun", "-resume"};
    for (const std::string_view name : kRunOptions) {
      if (arg == name) {
        if (const auto value = value_of(arg, name)) {
          flow_run_words_ = true;
          flow_run_args_.emplace_back(name);
          flow_run_args_.emplace_back(*value);
        }
        return true;
      }
    }
    return false;
  }

  // The run options need --flow-run, which takes no scripts, layout files or
  // other modes; they are parsed as `flow run` parses them.
  void check_flow_run() {
    if (result_.error) {
      return;
    }
    const auto& o = result_.options;
    if (!flow_run_given_) {
      if (flow_run_words_) {
        fail("--allow-external-flow and the run options need --flow-run");
      }
      return;
    }
    if (netlist_given_ || shuttle_given_ || block_import_given_ || tapeout_mode() || !o.sources.empty() ||
        !o.files.empty() || o.magic_mode) {
      fail("--flow-run takes no scripts, layout files, --magic, --netlist, --shuttle, --block-import, --density, "
           "--fill or --signoff");
      return;
    }
    if (parse_run_words()) {
      result_.options.flow_run = flow_run_;
    }
  }

  // The run options, as `flow run` reads them (-resume <tag> resumes that run).
  bool parse_run_words() {
    for (std::size_t i = 0; i + 1 < flow_run_args_.size(); i += 2) {
      if (!digital::run::set_run_option(flow_run_.options, flow_run_args_[i], flow_run_args_[i + 1])) {
        fail(flow_run_args_[i] + ": bad value '" + flow_run_args_[i + 1] + "'");
        return false;
      }
    }
    return true;
  }

  // --flow-results <run dir>, --json and --macro-export <cell> <dir>
  // (m10-digital-flow tasks 11.9, 12.7); false when `arg` is none of them.
  bool parse_digital_results_option(std::string_view arg) {
    if (is_option(arg, "--flow-results")) {
      set_value(arg, "--flow-results", [this](std::string_view v) { flow_results_.run_dir = std::string{v}; });
      flow_results_given_ = true;
    } else if (arg == "--json") {
      flow_results_.json = true;
    } else if (is_option(arg, "--macro-export")) {
      set_value(arg, "--macro-export", [this](std::string_view v) { macro_export_.cell = std::string{v}; });
      if (index_ < args_.size()) {
        macro_export_.dir = std::string{args_[index_++]};
      } else {
        fail("--macro-export expects <cell> <dir>");
      }
      macro_export_given_ = true;
    } else {
      return false;
    }
    return true;
  }

  // The operations flags (m13-operations design D3): --new-project,
  // --template, --crash-reports, --telemetry, --check-system and
  // --check-updates; false when `arg` is none of them (--pdk is read by
  // parse_netlist_option and moved to --new-project by check_ops).
  bool parse_ops_option(std::string_view arg) {
    auto& o = result_.options;
    if (is_option(arg, "--new-project")) {
      set_value(arg, "--new-project", [this](std::string_view v) { new_project_.folder = std::string{v}; });
      ++ops_groups_;
      new_project_given_ = true;
    } else if (is_option(arg, "--template")) {
      set_value(arg, "--template", [this](std::string_view v) { new_project_.template_id = std::string{v}; });
    } else if (is_option(arg, "--crash-reports")) {
      set_value(arg, "--crash-reports", [&o](std::string_view v) { o.crash_reports = {std::string{v}}; });
      ++ops_groups_;
    } else if (is_option(arg, "--telemetry")) {
      set_value(arg, "--telemetry", [&o](std::string_view v) { o.telemetry = {std::string{v}}; });
      ++ops_groups_;
    } else if (arg == "--check-system") {
      o.check_system = true;
      ++ops_groups_;
    } else if (arg == "--check-updates") {
      o.check_updates = std::vector<std::string>{};
      ++ops_groups_;
    } else {
      return false;
    }
    return true;
  }

  // --density and --fill take no scripts, layout files, --magic, --netlist
  // or --shuttle, and not each other; --rules needs --density, -keep and
  // -gds_layers need --fill.
  void check_fill() {
    if (result_.error) {
      return;
    }
    if (!density_given_ && !fill_given_) {
      if (density_.rules || fill_.keep || fill_.gds_layers) {
        fail("--rules needs --density; -keep and -gds_layers need --fill");
      }
      return;
    }
    const auto& o = result_.options;
    if ((density_given_ && fill_given_) || netlist_given_ || shuttle_given_ || flow_mode() || !o.sources.empty() ||
        !o.files.empty() || o.magic_mode) {
      fail("--density and --fill take no scripts, layout files, --magic, --netlist, --shuttle, a flow mode "
           "(--flow-run, --flow-results, --macro-export) or each other");
      return;
    }
    const std::optional<std::filesystem::path> out =
        netlist_.output ? std::optional{std::filesystem::path{*netlist_.output}} : std::nullopt;
    netlist_.output.reset();
    if (density_given_) {
      density_.output_dir = out;
      result_.options.density = density_;
    } else {
      fill_.output_dir = out;
      result_.options.fill = fill_;
    }
  }

  bool density_given_ = false;
  tapeout::fill::CliDensityOptions density_;
  bool fill_given_ = false;
  tapeout::fill::CliFillOptions fill_;

  bool flow_run_given_ = false;
  bool flow_run_words_ = false;
  std::vector<std::string> flow_run_args_;
  digital::run::CliFlowRunOptions flow_run_;
  // Each takes no scripts, layout files, --magic or other run modes; --json needs --flow-results.
  void check_digital_results() {
    if (result_.error) {
      return;
    }
    const auto& o = result_.options;
    if (flow_results_.json && !flow_results_given_) {
      fail("--json needs --flow-results");
      return;
    }
    const bool other_mode = netlist_given_ || shuttle_given_ || block_import_given_ || tapeout_mode() ||
                            !o.sources.empty() || !o.files.empty() || o.magic_mode;
    if ((flow_results_given_ || macro_export_given_) && (other_mode || (flow_results_given_ && macro_export_given_))) {
      fail("--flow-results and --macro-export take no scripts, layout files, --magic or other run modes "
           "(--density, --fill and --signoff included)");
      return;
    }
    if (flow_results_given_) {
      result_.options.flow_results = flow_results_;
    }
    if (macro_export_given_) {
      result_.options.macro_export = macro_export_;
    }
  }

  bool flow_results_given_ = false;
  digital::results::CliFlowResultsOptions flow_results_;
  bool macro_export_given_ = false;
  digital::macro::CliMacroExportOptions macro_export_;

  // The tapeout modes (--density, --fill, --signoff) and the flow modes
  // (--flow-run, --flow-results, --macro-export) exclude one another.
  [[nodiscard]] bool tapeout_mode() const { return density_given_ || fill_given_ || signoff_given_; }
  [[nodiscard]] bool flow_mode() const { return flow_run_given_ || flow_results_given_ || macro_export_given_; }

  // One operations flag at most, with no scripts, layout files, --magic,
  // --netlist, --shuttle, --block-import, a tapeout mode or a flow mode; the
  // script words after it are its arguments.
  void check_ops() {
    if (result_.error) {
      return;
    }
    if (ops_groups_ == 0) {
      if (new_project_.template_id) {
        fail("--template needs --new-project");
      }
      return;
    }
    auto& o = result_.options;
    if (ops_groups_ > 1 || netlist_given_ || shuttle_given_ || block_import_given_ || tapeout_mode() ||
        flow_mode() || o.magic_mode || !o.files.empty()) {
      fail("--new-project, --crash-reports, --telemetry, --check-system and --check-updates exclude one another "
           "and take no layout files, --magic, --netlist, --shuttle, --block-import, --density, --fill, "
           "--signoff, --flow-run, --flow-results or --macro-export");
      return;
    }
    std::vector<std::string> words;
    for (const auto& source : o.sources) {
      if (source.kind != ScriptSource::Kind::file) {
        fail("an operations flag takes no -c commands or standard input");
        return;
      }
      words.push_back(source.value);
    }
    o.sources.clear();
    assign_ops_words(std::move(words));
  }

  // Hands the words after an operations flag to its group.
  void assign_ops_words(std::vector<std::string> words) {
    auto& o = result_.options;
    if (new_project_given_ || o.check_system) {
      if (!words.empty()) {
        fail("--new-project and --check-system take no further words");
        return;
      }
      if (new_project_given_) {
        new_project_.pdk = std::exchange(netlist_.pdk, std::nullopt);
        new_project_.pdk_root = o.pdk_root;
        o.new_project = new_project_;
      }
      return;
    }
    auto& group = o.crash_reports ? *o.crash_reports : (o.telemetry ? *o.telemetry : *o.check_updates);
    group.insert(group.end(), std::make_move_iterator(words.begin()), std::make_move_iterator(words.end()));
  }

  int ops_groups_ = 0;
  bool new_project_given_ = false;
  ops::cmd::CliNewProjectOptions new_project_;

  // m13-plugins task 6.6: the plugin flags (plugin_mode.hpp).
  bool parse_plugin_flag(std::string_view arg) {
    std::optional<std::string> error;
    const bool taken = parse_plugin_option(
        arg, [this, arg](std::string_view name) { return value_of(arg, name); }, result_.options.plugins, error);
    if (error) {
      fail(*error);
    }
    return taken;
  }

  bool block_import_given_ = false;
  digital::CliBlockImportOptions block_import_;
  std::span<const std::string_view> args_;
  std::size_t index_ = 0;
  bool options_ended_ = false;
  bool netlist_given_ = false;
  NetlistRequest netlist_;
  bool shuttle_given_ = false;
  tapeout::shuttle::CliShuttleOptions shuttle_;
  bool signoff_given_ = false;
  SignoffModeOptions signoff_;
  ParsedArgs result_;
};

}  // namespace

bool is_layout_file(std::string_view word) {
  const auto dot = word.rfind('.');
  if (dot == std::string_view::npos || word.find('/', dot) != std::string_view::npos) {
    return false;
  }
  std::string ext{word.substr(dot)};
  std::transform(ext.begin(), ext.end(), ext.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
  return ext == ".mag" || ext == ".lef" || ext == ".def" || ext == ".cif" || ext == ".gds";
}

bool is_mcp_command(std::span<const std::string_view> args) noexcept {
  return !args.empty() && args.front() == "mcp";
}

ParsedArgs parse_args(std::span<const std::string_view> args) {
  return ArgParser{args}.run();
}

std::string usage_text() {
  return std::string{"usage: hefesto-cli [options] [script | layout-file ...]\n"
         "       hefesto-cli [options] --magic [magic options] [file ...]\n"
         "       hefesto-cli [options] --netlist <file.sch> [-o <out>] [--lvs] [--pdk <name>]\n"
         "       hefesto-cli [options] --shuttle <profile> -o <folder> [--top <cell>] [--slot <name>]\n"
         "                   [--zip <file>] [--draft]\n"
         "       hefesto-cli [options] --block-import <source> [--name <n>]\n"
         "       hefesto-cli [options] --signoff <file> [--profile <id|file>] [--pdk <variant>]\n"
         "                   [--out <dir>]\n"
         "       hefesto-cli [options] --density <layout> [--rules <id>] [-o <dir>]\n"
         "       hefesto-cli [options] --fill <layout> [-keep] [-gds_layers x99|x28] [-o <dir>]\n"
         "       hefesto-cli [options] --flow-run <design dir> --allow-external-flow [run options]\n"
         "       hefesto-cli mcp [enable|disable|status] --project <dir> ...\n"
         "                   MCP server for external agents ('hefesto-cli mcp --help')\n"
         "\n"
         "Runs Hefesto command scripts headless. Startup (settings, technology,\n"
         "layout files) runs first; then scripts and -c commands run in\n"
         "command-line order; '-' reads a script from standard input. Words\n"
         "ending in .mag, .lef, .def, .cif or .gds are layout files.\n"
         "\n"
         "options:\n"
         "  -T <tech>                 technology to load at startup (name or .tech path)\n"
         "  --project=<dir>           project folder (default: . when it has hefesto.project)\n"
         "  --pdk-root=<dir>          PDK root (default: setting pdk-root, $PDK_ROOT, ~/.ciel)\n"
         "  --setting <name>=<value>  session setting (highest settings layer)\n"
         "  --trust-pdk <selector>    let this PDK's scripts run (rc files, device scripts);\n"
         "                            a family (sky130), variant (sky130A), variant@hash or\n"
         "                            family/variant@version; repeatable. Batch runs decline\n"
         "                            every other PDK script unless the PDK store trusts it\n"
         "  --script-time-limit <s>   stop a Tcl evaluation after <s> seconds (default: none)\n"
         "  --magic ...               Magic's command line, read as Magic's script host reads\n"
         "                            it: -T, -d, -rcfile, -norcfile, -r, --version, --commit,\n"
         "                            --prefix, cells and a .tcl script, evaluated as Tcl in\n"
         "                            the sandboxed interpreter; Tcl commands from standard input\n"
         "  -c <commands>             run commands, e.g. -c \"echo hi; version\"\n"
         "  --interactive             then read commands from standard input at a prompt\n"
         "                            ('%' idle, ']' while background DRC is busy); implied\n"
         "                            by --magic on a terminal without -c or scripts\n"
         "  --diagnostics=text|json|magic\n"
         "                            diagnostic format on stderr (default text); magic prints\n"
         "                            Magic's console text and each script command's result\n"
         "                            (golden replay against Magic)\n"
         "  --netlist <file.sch>      netlist the schematic (SPICE) and exit; the netlist\n"
         "                            goes to stdout, or to -o <out>; --lvs sets the LVS\n"
         "                            options; --pdk <name> selects the PDK first\n"
         "  --shuttle <profile>       export a shuttle package (Tiny Tapeout, ChipFoundry,\n"
         "                            wafer.space, IHP) of the project to -o <folder>;\n"
         "                            --top <cell>, --slot <name>, --zip <file>, --draft\n"
         "                            as `shuttle export`; exits 0 written and ready,\n"
         "                            1 written but not ready, 2 nothing written\n"
         "  --block-import <source>   import a hardened block (a run's final/ folder, a\n"
         "                            configuration's MACROS entry, or a LEF/GDS file)\n"
         "                            into the project's blocks/; --name <n> names it;\n"
         "                            exits 0 imported, 1 refused\n"
         "  --density <layout>        run the PDK's density rules (--rules <id> picks a rule\n"
         "                            set) as `density check`, writing the reports to -o <dir>\n"
         "                            or tapeout/density/; exits 0 pass, 10 a rule fails, 1 error\n"
         "  --fill <layout>           generate fill as `fillgen run` (-keep, -gds_layers x99|x28,\n"
         "                            -o <dir>); exits 0, 10 a window stays below its minimum, 1\n"
         "  --flow-run <design dir>   run the user's LibreLane installation on a flow design\n"
         "                            headless; needs --allow-external-flow; run options\n"
         "                            as `flow run` (-tag, -flow, -from, -to, -skip, -only,\n"
         "                            -j, -pdk, -scl, -install, -rerun, -resume <tag>); exits\n"
         "                            0 succeeded,\n"
         "                            10 failed or completed with errors, 1 other errors\n"
         "  --new-project <folder>    create a project from a template: --template <id>,\n"
         "                            --pdk <name>[@<version>] (as `project new`)\n"
         "  --crash-reports <sub>     list | show <id> | send <id> | delete <id>|all the\n"
         "                            pending crash reports (never prompts)\n"
         "  --telemetry <sub>         show | delete | status of the telemetry queue\n"
         "  --check-system            check this computer against the system requirements\n"
         "  --check-updates [<file>]  check a signed update manifest (with <file>.sig next\n"
         "                            to it); never downloads\n"
         "  --strip-reflibs <dir>     remove the GDS_START/GDS_END lines of every .mag\n"
         "                            file in <dir> (reference-library stripper) and exit\n"
         "  --log-dir=<dir>           session log directory (default: app storage)\n"
         "  --no-log                  do not write a session log\n"
         "  --netgen                  run scripts in the LVS console (netgen's banner, exit <n>)\n"
         "  --diagnostic-codes[=AREA] print a diagnostic code table (Markdown); AREA is\n"
         "                            core (default), tech, db, cell, display, view, pdk,\n"
         "                            app, undo, select, connect, ui, wiring, drc, script,\n"
         "                            pcell, tools, gui or hints\n"
         "  --version                 print the version and exit\n"
         "  -h, --help                print this help and exit\n"} +
         plugin_usage_text() +
         "  plugin list [--json] | info <id> | enable <id> | disable <id>\n"
         "                            as the first word: manage installed plugins, no session\n"
         "\n"
         "exit status: 0 success, 1 a command or script failed, 2 usage error,\n"
         "             10 the --netlist run reported a netlist failure\n";
}

}  // namespace hefesto::cli
