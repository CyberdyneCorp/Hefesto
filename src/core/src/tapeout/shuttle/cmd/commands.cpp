// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The `shuttle` command and hefesto-cli --shuttle (design D10).
//
// Owner: CMD.

#include "hefesto/tapeout/shuttle/cmd/commands.hpp"

#include <fstream>
#include <iterator>
#include <map>
#include <system_error>
#include <utility>
#include <vector>

#include "hefesto/cmd/all_commands.hpp"
#include "hefesto/cmd/command.hpp"
#include "hefesto/cmd/context.hpp"
#include "hefesto/editor/editor_state.hpp"
#include "hefesto/tapeout/shuttle/meta/ihp/info_json.hpp"
#include "hefesto/tapeout/shuttle/meta/yaml/yaml.hpp"
#include "hefesto/tapeout/shuttle/package/export.hpp"
#include "hefesto/tapeout/shuttle/package/fs/atomic_writer.hpp"
#include "hefesto/tapeout/shuttle/profile/sources/registry.hpp"

namespace hefesto::tapeout::shuttle {

namespace {

namespace fs = std::filesystem;

constexpr std::string_view kUsage = "TAPEOUT-SHUTTLE-400";
constexpr std::string_view kUnknown = "TAPEOUT-SHUTTLE-401";
constexpr std::string_view kMetadata = "TAPEOUT-SHUTTLE-402";
constexpr std::string_view kSummary = "TAPEOUT-SHUTTLE-403";

constexpr std::string_view kExportUsage =
    "shuttle export <profile> <folder> ?-top cell? ?-cell design? ?-slot name? ?-zip file? ?-format gds|gds.gz|oas? "
    "?-option id? ?-netlist file? ?-abbrev a? ?-digits nnnn? ?-type t? ?-set key value? ?-project dir? ?-pdk pin? "
    "?-draft?";

std::optional<ShuttlePorts>& command_ports() {
  static std::optional<ShuttlePorts> ports;
  return ports;
}

ShuttlePorts ports_in_use() {
  return command_ports() ? *command_ports() : default_ports();
}

/// The ports of an export in the session of `ctx`: a test's, else the
/// session's adapters, with their folders in the project's cache.
ShuttlePorts export_ports(cmd::CommandContext& ctx, editor::EditorState& editor, const fs::path& project) {
  return command_ports() ? *command_ports()
                         : session_ports(ctx, editor, project / ".hefesto" / "cache" / "shuttle-sealring");
}

using Dict = cmd::Value::List;

void put(Dict& dict, std::string key, cmd::Value value) {
  dict.emplace_back(std::move(key));
  dict.push_back(std::move(value));
}

cmd::Value text_list(const std::vector<std::string>& items) {
  Dict list;
  for (const std::string& item : items) {
    list.emplace_back(item);
  }
  return list;
}

cmd::Value message_list(const std::vector<diag::Diagnostic>& messages) {
  Dict list;
  for (const diag::Diagnostic& d : messages) {
    list.emplace_back(d.code + " " + d.text);
  }
  return list;
}

cmd::CommandResult usage(std::string_view text) {
  return cmd::CommandResult::failure(diag::make(kUsage, "usage: " + std::string{text}));
}

fs::path working_directory() {
  std::error_code ec;
  return fs::current_path(ec);
}

// ---- export options ----

struct ExportArgs {
  std::string profile;
  ExportRequest request;
  fs::path project;
};

using OptionSetter = void (*)(ExportArgs&, const std::string&);

const std::map<std::string, OptionSetter, std::less<>>& value_options() {
  static const std::map<std::string, OptionSetter, std::less<>> table{
      {"-top", [](ExportArgs& a, const std::string& v) { a.request.top = v; }},
      {"-cell", [](ExportArgs& a, const std::string& v) { a.request.design_cell = v; }},
      {"-slot", [](ExportArgs& a, const std::string& v) { a.request.slot = v; }},
      {"-zip", [](ExportArgs& a, const std::string& v) { a.request.zip = fs::path{v}; }},
      {"-format", [](ExportArgs& a, const std::string& v) { a.request.layout_format = v; }},
      {"-option", [](ExportArgs& a, const std::string& v) { a.request.option = v; }},
      {"-netlist", [](ExportArgs& a, const std::string& v) { a.request.netlist = fs::path{v}; }},
      {"-abbrev", [](ExportArgs& a, const std::string& v) { a.request.ihp.abbrev = v; }},
      {"-digits", [](ExportArgs& a, const std::string& v) { a.request.ihp.digits = v; }},
      {"-type", [](ExportArgs& a, const std::string& v) { a.request.ihp.design_type = v; }},
      {"-project", [](ExportArgs& a, const std::string& v) { a.project = fs::path{v}; }},
      {"-pdk", [](ExportArgs& a, const std::string& v) { a.request.pdk_pin = v; }},
  };
  return table;
}

/// Applies the option at args[i]; returns how many words it took (0 = not an option).
std::size_t apply_option(ExportArgs& out, const std::vector<std::string>& args, std::size_t i) {
  const std::string& word = args[i];
  if (word == "-draft") {
    out.request.draft = true;
    return 1;
  }
  if (word == "-set" && i + 2 < args.size()) {
    out.request.metadata.emplace_back(args[i + 1], args[i + 2]);
    return 3;
  }
  const auto it = value_options().find(word);
  if (it == value_options().end() || i + 1 >= args.size()) {
    return 0;
  }
  it->second(out, args[i + 1]);
  return 2;
}

/// Parses `<profile> <folder> ?options?` (args[0] is the subcommand).
std::optional<ExportArgs> parse_export(const std::vector<std::string>& args) {
  if (args.size() < 3) {
    return std::nullopt;
  }
  ExportArgs out;
  out.profile = args[1];
  out.request.folder = fs::path{args[2]};
  out.project = working_directory();
  for (std::size_t i = 3; i < args.size();) {
    const std::size_t taken = apply_option(out, args, i);
    if (taken == 0) {
      return std::nullopt;
    }
    i += taken;
  }
  return out;
}

diag::Outcome<ProgramProfile> find_profile(const std::string& id, const fs::path& project,
                                           std::vector<diag::Diagnostic>& notes) {
  const ProfileRegistry registry = default_registry(project);
  auto found = registry.find(id);
  for (diag::Diagnostic& d : registry.diagnostics()) {
    notes.push_back(std::move(d));
  }
  if (!found) {
    return found.error();
  }
  return std::move(found).value().profile;
}

cmd::Value export_value(const ExportResult& r, const ProgramProfile& profile) {
  Dict dict;
  put(dict, "folder", r.folder.string());
  put(dict, "manifest", r.manifest_sha256);
  put(dict, "profile", profile.id);
  put(dict, "version", static_cast<std::int64_t>(profile.version));
  put(dict, "top", r.top);
  put(dict, "slot", r.slot);
  put(dict, "target", std::string{target_kind_name(r.target)});
  put(dict, "ready", r.readiness.ready ? 1 : 0);
  put(dict, "exit", r.readiness.exit_status);
  put(dict, "files", text_list(r.files));
  put(dict, "validation", message_list(r.validation));
  put(dict, "blocking", text_list(r.readiness.blocking));
  put(dict, "verified", r.readiness.verified_on);
  std::vector<std::string> unverified;
  for (const UnverifiedFact& f : r.readiness.unverified) {
    unverified.push_back(f.fact + " (" + f.check_against + ")");
  }
  put(dict, "unverified", text_list(unverified));
  put(dict, "external", text_list(r.readiness.external_steps));
  return dict;
}

/// Loads `cell` with the `load` command when the editor does not hold it.
bool load_with_command(cmd::CommandContext& ctx, std::string_view cell) {
  const cmd::CommandSpec* load = ctx.registry().find("load");
  if (load == nullptr) {
    return false;
  }
  return load->handler(ctx, cmd::Invocation{"load", {std::string{cell}}, cmd::Origin::script, std::nullopt}).ok();
}

void ensure_loaded(const ExportRequest& request, editor::EditorState& editor, const CellLoader& load) {
  const std::string cell = request.design_cell.empty() ? proposed_top(request) : request.design_cell;
  if (!cell.empty() && editor.cells.find(cell) == nullptr && load) {
    (void)load(cell);
  }
}

/// The shared export of the command and the CLI: the result, or the error
/// that left nothing written. Diagnostics and summary lines go to `out`.
diag::Outcome<ExportResult> run_export(ExportArgs& args, editor::EditorState& editor, const CellLoader& load,
                                       std::vector<diag::Diagnostic>& out) {
  auto profile = find_profile(args.profile, args.project, out);
  if (!profile) {
    return profile.error();
  }
  args.request.profile = std::move(profile).value();
  args.request.project_dir = args.project;
  if (args.request.ports.signoff == nullptr) {
    args.request.ports = ports_in_use();
  }
  ensure_loaded(args.request, editor, load);
  auto result = export_package(args.request, editor);
  if (!result) {
    return result.error();
  }
  out.insert(out.end(), result.value().warnings.begin(), result.value().warnings.end());
  out.insert(out.end(), result.value().validation.begin(), result.value().validation.end());
  out.insert(out.end(), result.value().signoff.diagnostics.begin(), result.value().signoff.diagnostics.end());
  for (const std::string& line : result.value().summary) {
    out.push_back(diag::make_native(kSummary, line));
  }
  return result;
}

cmd::CommandResult export_command(cmd::CommandContext& ctx, const std::vector<std::string>& args) {
  auto parsed = parse_export(args);
  if (!parsed) {
    return usage(kExportUsage);
  }
  auto editor = cmd::require_editor(ctx);
  if (!editor) {
    return cmd::CommandResult::failure(editor.error());
  }
  std::vector<diag::Diagnostic> notes;
  const CellLoader load = [&ctx](std::string_view cell) { return load_with_command(ctx, cell); };
  parsed->request.subtree = gds::command_subtree_loader(ctx, *editor.value());
  // The session's adapters (task 11.1); a test's ports win. The seal-ring
  // port writes its rings to a folder of its own under the project's cache,
  // removed when the export ends (never a fixed folder shared by users).
  parsed->request.ports = export_ports(ctx, *editor.value(), parsed->project);
  auto result = run_export(*parsed, *editor.value(), load, notes);
  if (!result) {
    cmd::CommandResult failed = cmd::CommandResult::failure(result.error());
    failed.diagnostics.insert(failed.diagnostics.begin(), notes.begin(), notes.end());
    return failed;
  }
  cmd::CommandResult done = cmd::CommandResult::success(export_value(result.value(), parsed->request.profile));
  done.diagnostics = std::move(notes);
  return done;
}

// ---- profiles ----

cmd::CommandResult profiles_command(const std::vector<std::string>& args) {
  fs::path project = working_directory();
  if (args.size() == 3 && args[1] == "-project") {
    project = fs::path{args[2]};
  } else if (args.size() != 1) {
    return usage("shuttle profiles ?-project dir?");
  }
  const ProfileRegistry registry = default_registry(project);
  Dict list;
  for (const ProfileRef& ref : registry.list()) {
    Dict row;
    put(row, "id", ref.id);
    put(row, "version", static_cast<std::int64_t>(ref.version));
    put(row, "title", ref.title);
    put(row, "pdk", ref.pdk);
    put(row, "source", std::string{origin_name(ref.origin)});
    put(row, "aliases", text_list(ref.aliases));
    put(row, "verified", ref.verified);
    list.emplace_back(std::move(row));
  }
  cmd::CommandResult done = cmd::CommandResult::success(std::move(list));
  done.diagnostics = registry.diagnostics();
  return done;
}

// ---- validate ----

cmd::CommandResult validate_command(const std::vector<std::string>& args) {
  ExportArgs parsed;
  if (auto p = parse_export(args)) {
    parsed = std::move(*p);
  } else {
    return usage("shuttle validate <profile> <folder> ?-top cell? ?-option id? ?-project dir?");
  }
  std::vector<diag::Diagnostic> notes;
  auto profile = find_profile(parsed.profile, parsed.project, notes);
  if (!profile) {
    return cmd::CommandResult::failure(profile.error());
  }
  ValidateOptions options;
  options.top = parsed.request.top;
  options.option = parsed.request.option;
  const ValidationReport report = validate_package(profile.value(), parsed.request.folder, options);
  Dict dict;
  put(dict, "folder", parsed.request.folder.string());
  put(dict, "profile", profile.value().id);
  put(dict, "version", static_cast<std::int64_t>(profile.value().version));
  put(dict, "top", report.top);
  put(dict, "clean", report.clean() ? 1 : 0);
  put(dict, "messages", message_list(report.messages));
  cmd::CommandResult done = cmd::CommandResult::success(std::move(dict));
  done.diagnostics = std::move(notes);
  done.diagnostics.insert(done.diagnostics.end(), report.messages.begin(), report.messages.end());
  return done;
}

// ---- metadata ----

std::optional<std::string> read_text(const fs::path& path) {
  std::ifstream in(path, std::ios::binary);
  if (!in) {
    return std::nullopt;
  }
  return std::string{std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
}

yaml::Path dotted(std::string_view key) {
  yaml::Path path;
  std::size_t at = 0;
  while (at <= key.size()) {
    const std::size_t dot = std::min(key.find('.', at), key.size());
    path.emplace_back(key.substr(at, dot - at));
    at = dot + 1;
  }
  return path;
}

diag::Outcome<std::string> yaml_get(const std::string& text, const std::string& key) {
  auto doc = yaml::parse(text);
  if (!doc) {
    return doc.error();
  }
  const yaml::Node* node = doc.value().get(dotted(key));
  if (node == nullptr || node->kind == yaml::NodeKind::mapping || node->kind == yaml::NodeKind::sequence) {
    return diag::make(kMetadata, "info.yaml has no scalar key " + key);
  }
  return node->value;
}

diag::Outcome<std::string> yaml_set(const std::string& text, const std::string& key, const std::string& value) {
  auto doc = yaml::parse(text);
  if (!doc) {
    return doc.error();
  }
  // Q-TAPEOUT-334: `true`/`false` and integers are written plain unless the
  // value they replace is quoted, so `uses_vapwr` stays a boolean.
  const yaml::Path path = dotted(key);
  if (auto set = doc.value().set(path, yaml::typed_scalar(doc.value().get(path), value)); !set) {
    return set.error();
  }
  return yaml::write(doc.value());
}

diag::Outcome<std::string> metadata_edit(const ProgramProfile& profile, const std::string& text,
                                         const std::vector<std::string>& args) {
  const bool ihp_file = profile.metadata->kind == MetadataKind::ihp_info_json;
  const std::string& key = args[4];
  if (args[3] == "get") {
    if (!ihp_file) {
      return yaml_get(text, key);
    }
    auto info = ihp::read(text);
    if (!info) {
      return info.error();
    }
    return ihp::get(info.value(), key);
  }
  if (!ihp_file) {
    return yaml_set(text, key, args[5]);
  }
  auto info = ihp::set(text, key, args[5]);
  if (!info) {
    return info.error();
  }
  return info.value().text;
}

cmd::CommandResult metadata_command(const std::vector<std::string>& args) {
  const bool get = args.size() == 5 && args[3] == "get";
  const bool set = args.size() == 6 && args[3] == "set";
  if (!get && !set) {
    return usage("shuttle metadata <profile> <folder> get|set <key> ?value?");
  }
  std::vector<diag::Diagnostic> notes;
  auto profile = find_profile(args[1], working_directory(), notes);
  if (!profile) {
    return cmd::CommandResult::failure(profile.error());
  }
  if (!profile.value().metadata) {
    return cmd::CommandResult::failure(diag::make(kMetadata, "profile " + profile.value().id + " has no metadata file"));
  }
  const fs::path folder{args[2]};
  const std::string& name = profile.value().metadata->path;
  const auto text = read_text(folder / name);
  if (!text) {
    return cmd::CommandResult::failure(diag::make(kMetadata, (folder / name).string() + " cannot be read"));
  }
  auto edited = metadata_edit(profile.value(), *text, args);
  if (!edited) {
    return cmd::CommandResult::failure(edited.error());
  }
  if (get) {
    return cmd::CommandResult::success(edited.value());
  }
  AtomicPackageWriter writer(folder, ManifestHeader{profile.value().id, profile.value().version});
  if (auto written = writer.write(name, edited.value()); !written) {
    return cmd::CommandResult::failure(written.error());
  }
  return cmd::CommandResult::success(args[5]);
}

cmd::CommandResult dispatch(cmd::CommandContext& ctx, const cmd::Invocation& invocation) {
  const std::vector<std::string>& args = invocation.args;
  if (args.empty()) {
    return usage("shuttle profiles|export|validate|metadata ?args?");
  }
  const std::string& sub = args.front();
  if (sub == "profiles") {
    return profiles_command(args);
  }
  if (sub == "export") {
    return export_command(ctx, args);
  }
  if (sub == "validate") {
    return validate_command(args);
  }
  if (sub == "metadata") {
    return metadata_command(args);
  }
  return cmd::CommandResult::failure(
      diag::make(kUnknown, "unknown shuttle subcommand \"" + sub + "\": profiles, export, validate or metadata"));
}

}  // namespace

void set_command_ports(std::optional<ShuttlePorts> ports) {
  command_ports() = std::move(ports);
}

bool register_shuttle_command(cmd::CommandRegistry& registry) {
  cmd::CommandSpec spec{
      "shuttle", "shuttle profiles|export|validate|metadata [args]",
      "Lists program profiles, exports a shuttle package (Tiny Tapeout, ChipFoundry, wafer.space, IHP), "
      "validates a package folder, or reads and sets one metadata field (capability tapeout-shuttle-packages).",
      dispatch};
  return !registry.add(std::move(spec)).has_value();
}

int run_cli_shuttle(const CliShuttleOptions& options, editor::EditorState& editor, diag::DiagnosticSink& sink,
                    const CellLoader& load, const gds::SubtreeLoader& subtree, cmd::CommandContext* session) {
  ExportArgs args;
  args.profile = options.profile;
  args.request.folder = options.folder;
  args.request.top = options.top.value_or(std::string{});
  args.request.slot = options.slot.value_or(std::string{});
  args.request.zip = options.zip;
  args.request.draft = options.draft;
  args.request.subtree = subtree;
  args.project = options.project.value_or(working_directory());
  if (session != nullptr) {
    args.request.ports = export_ports(*session, editor, args.project);
  }
  std::vector<diag::Diagnostic> out;
  auto result = run_export(args, editor, load, out);
  for (const diag::Diagnostic& d : out) {
    sink.emit(d);
  }
  if (!result) {
    sink.emit(result.error());
    return kExitNothingWritten;
  }
  return result.value().readiness.exit_status;
}

}  // namespace hefesto::tapeout::shuttle
