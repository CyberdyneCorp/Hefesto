// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The `xschem` Tcl compatibility command (capability schematic-command
// "xschem compatibility command"; Q-SCHEM-10). Pure reads of the active
// document (`get`, `getprop instance|rect`, the property helpers) work on
// the session directly; everything that changes a document, reads files or
// needs the editor runs `::magic::schematic` in the same interpreter, so it
// is dispatched, logged and undone like any other `schematic` command.
// Since M9 R5 (SCHEMSIM, task 16.1) `simulate` runs `schematic simulate
// -wait` and loads the job's stored result, `raw_read` loads a raw file, and
// `raw` and `raw_clear` query and unload the loaded results
// (schem/sim/raw_data.hpp, kept per interpreter); since M9 R7 (task 16.2)
// `annotate_op` turns operating-point annotation on (schem/sim/annotate.hpp).
// `search` and `selected_set` match and format in xschem_search.cpp. Bus expansions take their text from
// the session's budget (Q-SCHEM-41). The interpreter also gets the
// `abs_sym_path` and `rel_sym_path` procedures, resolved against the active
// document (Q-SCHEM-30).
//
// Owner: CMD.

#include <algorithm>
#include <array>
#include <charconv>
#include <cstdint>
#include <iterator>
#include <map>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "hefesto/diag/sink.hpp"
#include "hefesto/schem/file/properties.hpp"
#include "hefesto/schem/file/read_write.hpp"
#include "hefesto/schem/lib/reference.hpp"
#include "hefesto/schem/net/bus.hpp"
#include "hefesto/schem/net/substitute.hpp"
#include "hefesto/schem/not_implemented.hpp"
#include "hefesto/schem/sim/deck.hpp"
#include "hefesto/schem/sim/raw_data.hpp"
#include "hefesto/schem/sim/annotate.hpp"
#include "hefesto/schem/sim/simulate.hpp"
#include "hefesto/schem/sym/tokens.hpp"
#include "hefesto/sim/result/raw.hpp"
#include "hefesto/script/interp.hpp"
#include "internal.hpp"

namespace hefesto::schem {

namespace {

using namespace cmdimpl;
using Args = std::span<const std::string>;

constexpr std::array<std::string_view, 42> kSubcommands{
    "annotate_op", "change_sch_path", "clear",     "copy",           "descend",      "expandlabel",
    "get",         "get_tok",         "getprop",   "go_back",        "hilight_instname", "hilight_netname",
    "instance",    "instance_list",   "load",      "load_new_window", "logic_set",   "netlist",
    "paste",       "place_symbol",    "raw",       "raw_clear",      "raw_read",     "rebuild_connectivity",
    "redraw",      "reset_caches",    "resolved_net", "save",        "saveas",       "search",
    "select",      "selected_set",    "set",       "setprop",        "simulate",     "subst_tok",
    "translate",   "unhilight_all",   "unselect_all", "update_all_sym_bboxes", "version", "zoom_full"};

// The process exit status of a run whose `xschem netlist` reported failure,
// as xschem's (Q-SCHEM-61; schematic-command "Headless use").
constexpr int kNetlistFailedStatus = 10;

// `xschem set` variables that only change xschem's drawing or GUI state.
constexpr std::array<std::string_view, 9> kGuiVariables{"cadgrid",   "cadsnap",           "draw_window",
                                                        "line_width", "no_draw",          "no_undo",
                                                        "rectcolor", "semaphore",         "show_hidden_texts"};

cmd::CommandResult unsupported(std::string_view what) {
  return fail(kXschemUnsupported, "xschem command '" + std::string{what} + "' is not supported");
}

cmd::CommandResult wrong_args(std::string_view sub) {
  return fail(kUsage, "xschem " + std::string{sub} + ": wrong number of arguments");
}

cmd::CommandResult needs_editor(std::string_view sub) {
  return fail(kXschemNeedsEditor, "xschem command '" + std::string{sub} + "' needs the editor");
}

cmd::CommandResult done(cmd::Value value = {}) {
  return cmd::CommandResult::success(std::move(value));
}

// `value` with the warnings of the run attached.
cmd::CommandResult done_with(cmd::Value value, std::vector<diag::Diagnostic> warnings) {
  cmd::CommandResult result = done(std::move(value));
  result.diagnostics = std::move(warnings);
  return result;
}

// The file services the session's last `schematic` command recorded; the
// local file system before any (no document is open then).
platform::FileSystem& session_files(Session& session) {
  static platform::LocalFileSystem local;
  return session.files != nullptr ? *session.files : local;
}

// The project's xschem-compat as the session's last `schematic` command
// recorded it; ON (the default) before any.
bool session_compat(const Session& session) {
  return session.compat == nullptr || session.compat->xschem_compat;
}

// The bus expansion of `name` under the session's budget, with its warning
// (SCHEM-NET-002 or -006) added to `warnings`.
BusExpansion session_bus(std::string_view name, Session& session, std::vector<diag::Diagnostic>& warnings) {
  BusExpansion bus = parse_bus(name, &session.bus_budget);
  if (auto warning = bus_diagnostic(bus, name)) warnings.push_back(std::move(*warning));
  return bus;
}

std::optional<long long> parse_int(std::string_view text) {
  long long value = 0;
  const auto [end, ec] = std::from_chars(text.data(), text.data() + text.size(), value);
  if (ec != std::errc{} || end != text.data() + text.size()) return std::nullopt;
  return value;
}

// Whether `text` addresses an instance by index: decimal digits only.
bool all_digits(std::string_view text) {
  return !text.empty() && std::all_of(text.begin(), text.end(), [](char c) { return c >= '0' && c <= '9'; });
}

// Element `n` of the instance name `name` (1 the leftmost, -1 the
// rightmost, 0 the leftmost; other values count from that end); nullopt
// when out of range.
std::optional<std::string> vector_element(const std::vector<std::string>& bits, long long n) {
  const auto size = static_cast<long long>(bits.size());
  const long long index = n == 0 ? 0 : (n > 0 ? n - 1 : size + n);
  if (index < 0 || index >= size) return std::nullopt;
  return bits[static_cast<std::size_t>(index)];
}

// The first `instance <name>` entry of a `schematic selection` result.
std::optional<std::string> first_selected_instance(const cmd::Value& selection) {
  const auto* list = std::get_if<cmd::Value::List>(&selection.data());
  if (list == nullptr) return std::nullopt;
  for (const cmd::Value& entry : *list) {
    const std::string text = entry.to_string();
    if (text.rfind("instance ", 0) == 0) return text.substr(9);
  }
  return std::nullopt;
}

// `head` followed by `tail`.
std::vector<std::string> words(std::vector<std::string> head, Args tail) {
  head.insert(head.end(), tail.begin(), tail.end());
  return head;
}

struct XschemState {
  std::string netlist_name;    // `xschem set netlist_name`, used by the next `xschem netlist`
  std::string last_descended;  // the instance of the last `xschem descend`
  std::optional<RawResults> raw;  // M9 R5: the loaded simulation results
  std::int64_t executions = 0;    // M9 R10: `xschem simulate` runs (xschem's execution ID)
};

class Xschem {
 public:
  Xschem(script::Interpreter& interp, Session& session) : interp_(interp), session_(session) {}

  cmd::CommandResult run(const cmd::Invocation& inv) {
    if (inv.args.empty()) return unsupported("");
    const std::string& sub = inv.args.front();
    const auto it = handlers().find(sub);
    if (it == handlers().end()) return unsupported(sub);
    return (this->*(it->second))(Args(inv.args).subspan(1));
  }

  // The end of a headless session (Session::at_session_end, M9 R13).
  void end_session() { unload_raw(); }

 private:
  using Method = cmd::CommandResult (Xschem::*)(Args);

  static const std::map<std::string_view, Method>& handlers() {
    static const std::map<std::string_view, Method> table{
        {"annotate_op", &Xschem::annotate_op},       {"change_sch_path", &Xschem::change_sch_path},
        {"clear", &Xschem::clear},            {"copy", &Xschem::copy},
        {"descend", &Xschem::descend},        {"expandlabel", &Xschem::expandlabel},
        {"get", &Xschem::get},                {"get_tok", &Xschem::get_tok},
        {"getprop", &Xschem::getprop},        {"go_back", &Xschem::go_back},
        {"hilight_instname", &Xschem::hilight_instname}, {"hilight_netname", &Xschem::hilight_netname},
        {"instance", &Xschem::instance},      {"instance_list", &Xschem::instance_list},
        {"load", &Xschem::load},
        {"load_new_window", &Xschem::load_new_window}, {"logic_set", &Xschem::nothing},
        {"netlist", &Xschem::netlist},        {"paste", &Xschem::paste},
        {"place_symbol", &Xschem::place_symbol},
        {"raw", &Xschem::raw},                {"raw_clear", &Xschem::raw_clear},
        {"raw_read", &Xschem::raw_read},      {"rebuild_connectivity", &Xschem::rebuild_connectivity},
        {"redraw", &Xschem::nothing},         {"reset_caches", &Xschem::reset_caches},
        {"resolved_net", &Xschem::resolved_net},
        {"save", &Xschem::save},              {"saveas", &Xschem::saveas},
        {"search", &Xschem::search},
        {"select", &Xschem::select},          {"selected_set", &Xschem::selected_set},
        {"set", &Xschem::set},                {"setprop", &Xschem::setprop},
        {"simulate", &Xschem::simulate},      {"subst_tok", &Xschem::subst_tok},
        {"translate", &Xschem::translate},    {"unhilight_all", &Xschem::unhilight_all},
        {"unselect_all", &Xschem::unselect_all}, {"update_all_sym_bboxes", &Xschem::nothing},
        {"version", &Xschem::version},        {"zoom_full", &Xschem::nothing},
    };
    return table;
  }

  // Runs `::magic::schematic <words>` in the interpreter; a failure raises.
  cmd::CommandResult schematic(std::vector<std::string> words) {
    const cmd::Invocation inv{"::magic::schematic", std::move(words), cmd::Origin::script, std::nullopt};
    cmd::CommandResult result = interp_.evaluate(cmd::format_command_line(inv));
    if (!result.ok()) result.raises = true;
    return result;
  }

  Document* document() {
    OpenDocument* open = active_document(session_);
    return open == nullptr ? nullptr : &open->document;
  }

  // An editor window runs the session of the last `schematic` command
  // (cmd::ScriptSession::editor_attached, Q-SCHEM-72).
  [[nodiscard]] bool editor_attached() const {
    return session_.script != nullptr && session_.script->editor_attached;
  }
  [[nodiscard]] const cmd::ScriptSession::EditorHooks& hooks() const { return session_.script->editor_hooks; }

  // The editor's save dialog for `doc` (Q-SCHEM-72); nullopt when cancelled
  // or when the editor installed no dialog.
  std::optional<platform::Path> choose_save_file(const Document& doc) {
    if (!hooks().save_file) return std::nullopt;
    platform::FilePickerRequest request;
    request.mode = platform::FilePickerRequest::Mode::save;
    request.title = "Save as";
    request.initial_directory = doc.path.parent_path();
    request.initial_file = current_name(doc);
    const bool symbol = doc.kind == FileKind::symbol;
    request.file_types = {{symbol ? "xschem symbols" : "xschem schematics", symbol ? "*.sym" : "*.sch"}};
    return hooks().save_file(request);
  }

  // ---- no-ops, M9 and the editor -------------------------------------------
  cmd::CommandResult nothing(Args /*args*/) { return done(); }
  cmd::CommandResult place_symbol(Args /*args*/) { return needs_editor("place_symbol"); }
  cmd::CommandResult version(Args args) { return args.empty() ? done(std::string{kWriterVersion}) : wrong_args("version"); }

  // ---- simulation results (M9 R5; schem/sim/raw_data.hpp) -----------------
  // `xschem annotate_op` (M9 R7, task 16.2): annotation from the loaded
  // results when they are an `op` plot, else `schematic annotate on` (the
  // last simulated job's operating point). No results to annotate raises
  // SCHEM-SIM-006. Result: empty.
  cmd::CommandResult annotate_op(Args args) {
    if (!args.empty()) return wrong_args("annotate_op");
    if (state_.raw && raw_sim_type(state_.raw->plot) == "op") {
      auto values = op_values(*state_.raw);
      if (!values.ok()) return fail(values.error());
      session_.annotation = std::make_shared<const OpValues>(std::move(values).value());
      return done();
    }
    cmd::CommandResult on = schematic({"annotate", "on"});
    return on.ok() ? done() : on;
  }

  cmd::CommandResult raw(Args args) {
    auto value = raw_query(state_.raw, args, raw_formats(session_compat(session_)));
    return value.ok() ? done(std::move(value).value()) : fail(value.error());
  }

  cmd::CommandResult raw_clear(Args args) {
    if (!args.empty()) return wrong_args("raw_clear");
    unload_raw();
    return done();
  }

  // M9 R10 (R7-GOLDEN-1..3): xschem's console lines, with xschem-compat ON
  // and no editor (as the driver-check report).
  [[nodiscard]] bool xschem_console() const {
    return session_compat(session_) && session_.script != nullptr && !editor_attached();
  }
  void console_stderr(std::string_view text) {
    if (!text.empty() && xschem_console() && session_.script->write_stderr) session_.script->write_stderr(text);
  }
  void console_stdout(std::string_view text) {
    if (xschem_console() && session_.script->write_stdout) session_.script->write_stdout(text);
  }

  // Unloads the results (with xschem-compat ON, `free_rawfile(): clearing
  // data` when something was loaded).
  void unload_raw() {
    if (state_.raw) console_stderr(kRawUnloadLine);
    state_.raw.reset();
  }

  void load_raw(RawResults loaded) {
    console_stderr(raw_load_lines(loaded, raw_formats(session_compat(session_))));
    state_.raw = std::move(loaded);
  }

  // The raw file `name`: absolute as given; relative in the netlist folder,
  // then the document's folder, else as given.
  platform::Path raw_file(const std::string& name) {
    const platform::Path file{name};
    if (file.is_absolute()) return file;
    platform::FileSystem& fs = session_files(session_);
    const Document* doc = document();
    for (const platform::Path& folder : {netlist_dir(), doc == nullptr ? platform::Path{} : doc->path.parent_path()}) {
      if (!folder.empty() && fs.exists(folder / file)) return folder / file;
    }
    return file;
  }

  // `xschem raw_read <file> [<type>]`: the loaded results become the first
  // plot of the file (of analysis `<type>` when given). xschem-compat OFF:
  // on failure the results loaded before are kept and the call raises
  // SCHEM-SIM-006. ON (R7-GOLDEN-1, approved 2026-12-02; M9 R10): the
  // results loaded before are unloaded first, the result is 1 when the
  // file was loaded and 0 otherwise, without an error (no file named: 0).
  cmd::CommandResult raw_read(Args args) {
    const bool compat = session_compat(session_);
    if (args.size() > 2 || (args.empty() && !compat)) return wrong_args("raw_read");
    if (compat) return raw_read_compat(args);
    auto loaded = read_raw_results(session_files(session_), raw_file(args[0]), args.size() == 2 ? args[1] : "");
    if (!loaded.ok()) return fail(loaded.error());
    load_raw(std::move(loaded).value());
    return done();
  }

  cmd::CommandResult raw_read_compat(Args args) {
    unload_raw();
    if (args.empty()) return done(0);
    const platform::Path file = raw_file(args[0]);
    if (!session_files(session_).exists(file)) {
      console_stderr("raw_read(): failed to open file " + file.generic_string() + " for reading\n");
      return done(0);
    }
    auto loaded = read_raw_results(session_files(session_), file, args.size() == 2 ? args[1] : "");
    if (!loaded.ok()) return done(0);
    load_raw(std::move(loaded).value());
    return done(1);
  }

  // `xschem simulate [<callback>]`: `schematic simulate -wait`, then
  // `<callback>` runs at the global level. xschem-compat OFF: the job's
  // stored result becomes the loaded results before the callback, and the
  // result is the job id. ON (R7-GOLDEN-2, approved 2026-12-02; M9 R10):
  // `Simulation started: execution ID: <n>` on stdout, nothing is loaded
  // (the callback loads the results with `xschem raw_read`), and the result
  // is empty (R10-SCHEM-1: also without a callback).
  cmd::CommandResult simulate(Args args) {
    if (args.size() > 1) return wrong_args("simulate");
    cmd::CommandResult job = schematic({"simulate", "-wait"});
    if (!job.ok()) return job;
    const std::string id = job.value.to_string();
    const bool compat = session_compat(session_);
    if (compat) {
      console_stdout("Simulation started: execution ID: " + std::to_string(state_.executions++) + "\n");
      write_xschem_rawfile();
    } else if (cmd::CommandResult loaded = load_stored_result(); !loaded.ok()) {
      return loaded;
    }
    if (args.size() == 1 && !args[0].empty()) {
      cmd::CommandResult callback = interp_.evaluate(args[0]);
      if (!callback.ok()) {
        callback.raises = true;
        return callback;
      }
    }
    return compat ? done() : done(id);
  }

  // M9 R13 (row R13-SCHEM-1, xschem-compat ON; SCHEM-SIM-09): the job's
  // stored result is also written where xschem's simulator leaves its raw
  // file, `<netlist folder>/<schematic name>.raw`, for the callback's
  // `xschem raw_read`. Nothing is written when the job stored no result
  // or no schematic is open; a failed copy is not an error (the callback's
  // `raw_read` then returns 0, as for a run that wrote nothing).
  void write_xschem_rawfile() {
    const Document* doc = document();
    if (session_.last_simulation_result.empty() || doc == nullptr || doc->path.empty()) return;
    platform::FileSystem& fs = session_files(session_);
    auto data = fs.read_at_most(session_.last_simulation_result, static_cast<std::size_t>(sim::kMaxRawImportBytes));
    if (!data.ok()) return;
    const platform::Path target = netlist_dir() / (doc->path.stem().generic_string() + ".raw");
    (void)fs.write_atomic(target, data.value());
  }

  // Fix pass (review of PR #155): the job's stored result, where the store
  // wrote it; when it could not be stored nothing is loaded; a result that
  // cannot be read raises SCHEM-SIM-006 before the callback, and the
  // results loaded before are kept.
  cmd::CommandResult load_stored_result() {
    if (session_.last_simulation_result.empty()) {
      state_.raw.reset();
      return done();
    }
    auto loaded = read_raw_results(session_files(session_), session_.last_simulation_result, "");
    if (!loaded.ok()) return fail(loaded.error());
    state_.raw = std::move(loaded).value();
    return done();
  }

  // ---- property helpers ----------------------------------------------------
  cmd::CommandResult expandlabel(Args args) {
    if (args.size() != 1) return wrong_args("expandlabel");
    std::vector<diag::Diagnostic> warnings;
    const BusExpansion bus = session_bus(args[0], session_, warnings);
    return done_with(cmd::Value::List{join_bits(bus.bits, ","), static_cast<std::int64_t>(bus.width())},
                     std::move(warnings));
  }

  // `xschem get_tok <s> <key> [<n>]` (Q-SCHEM-62 (a)): `<n>` 1 returns the
  // value as stored (a quoted value keeps its quotes); any other third
  // argument, an integer or not, acts as 0, the decoded value, as without
  // `<n>`; both modes.
  cmd::CommandResult get_tok(Args args) {
    if (args.size() < 2 || args.size() > 3) return wrong_args("get_tok");
    const bool as_written = args.size() == 3 && parse_int(args[2]) == 1;
    return done(get_token(args[0], args[1], as_written ? ValueForm::raw : ValueForm::decoded).value_or(std::string{}));
  }

  cmd::CommandResult subst_tok(Args args) {
    if (args.size() != 3) return wrong_args("subst_tok");
    return done(set_token(args[0], args[1], std::string_view{args[2]}));
  }

  // `xschem translate <inst> <text>`: the text substituted for the instance
  // `<inst>` ("Text substitution tokens"), addressed as for getprop; `-1`
  // substitutes with no instance, which gives the text unchanged; any other
  // instance that does not exist raises "instance not found", in both modes
  // (schematic-command "Translate with and without an instance").
  cmd::CommandResult translate(Args args) {
    if (args.size() != 2) return wrong_args("translate");
    const Document* doc = document();
    if (doc == nullptr) return no_document();
    if (args[0] == "-1") return done(args[1]);
    (void)follow_script_library_path(interp_, session_, session_files(session_));
    const auto index = instance_index(*doc, args[0]);
    if (!index) return fail(kNoObject, "xschem translate: instance not found");
    const std::size_t i = *index;
    diag::CollectingSink warnings;
    const SymbolLookup lookup = symbol_lookup(*doc);
    TextTokenContext context;
    context.instance = &doc->instances[i];
    context.symbol =
        &session_.symbols.resolve(Reference{instance_lookup_reference(doc->instances[i])}, *doc, lookup.context(warnings));
    context.index = i;
    context.schematic = doc->path;
    context.top_schematic = doc->path;
    context.warnings = &warnings;
    // `@@<pin>` and `@#<n>`: the net on the pin (golden case SCHEM-PR-04).
    // One connectivity for all tokens, built on the first.
    context.net = pin_net_lookup(session_, *doc, i);
    std::string text = substitute_text(args[1], context);
    return done_with(std::move(text), warnings.take());
  }

  // What a symbol lookup outside a `schematic` command reads: the session's
  // search path, and the project's file services and xschem-compat that the
  // last `schematic` command recorded, so a symbol cached here is read as
  // the project's netlist and `getprop symbol` read it.
  struct SymbolLookup {
    const SearchPath& search_path;
    platform::FileSystem& fs;
    bool xschem_compat;
    [[nodiscard]] ResolveContext context(diag::DiagnosticSink& sink) const {
      return ResolveContext{search_path, fs, &sink, xschem_compat};
    }
  };
  SymbolLookup symbol_lookup(const Document& /*doc*/) {
    return SymbolLookup{session_.search_path, session_files(session_), session_compat(session_)};
  }

  // ---- get / set -----------------------------------------------------------
  cmd::CommandResult get(Args args) {
    if (args.size() != 1) return wrong_args("get");
    const std::string& key = args[0];
    if (key == "netlist_type") return done("spice");
    if (key == "raw_level") return done(0);
    if (key == "topwindow") return done(".");
    if (key == "current_win_path") return done(".drw");
    if (key == "version") return done(std::string{kWriterVersion});
    if (key == "sch_path") return schematic({"hierarchy", "path"});
    static constexpr std::array<std::string_view, 5> kDocumentKeys{"current_name", "schname", "netlist_dir",
                                                                   "instances", "wires"};
    if (std::find(kDocumentKeys.begin(), kDocumentKeys.end(), key) != kDocumentKeys.end()) {
      return get_document_key(key);
    }
    return unsupported("get " + key);
  }

  // The keys read from the active document. A document never saved is
  // named `untitled.sch` (`untitled.sym`), as `xschem clear` names it.
  cmd::CommandResult get_document_key(const std::string& key) {
    const Document* doc = document();
    if (doc == nullptr) return no_document();
    if (key == "instances") return done(static_cast<std::int64_t>(doc->instances.size()));
    if (key == "wires") return done(static_cast<std::int64_t>(doc->wires.size()));
    if (key == "current_name") return done(current_name(*doc));
    if (key == "schname") return done(doc->path.generic_string());
    return done(netlist_dir().generic_string());
  }

  static std::string current_name(const Document& doc) {
    if (!doc.path.empty()) return doc.path.filename().generic_string();
    return doc.kind == FileKind::symbol ? "untitled.sym" : "untitled.sch";
  }

  platform::Path netlist_dir() {
    if (session_.xschemrc) {
      const auto it = session_.xschemrc->variables.find("netlist_dir");
      if (it != session_.xschemrc->variables.end() && !it->second.empty()) return platform::Path{it->second};
    }
    const Document* doc = document();
    return doc == nullptr ? platform::Path{} : doc->path.parent_path();
  }

  cmd::CommandResult set(Args args) {
    if (args.size() != 2) return wrong_args("set");
    const std::string& var = args[0];
    if (var == "netlist_type") {
      if (args[1] == "spice") return done();
      return fail(kXschemNetlistType, "xschem set netlist_type: only spice is supported");
    }
    if (var == "netlist_name") {
      state_.netlist_name = args[1];
      return done();
    }
    if (var == "schprop") return schematic({"setprop", "schematic", "S", args[1]});
    if (var == "schsymbolprop") return schematic({"setprop", "schematic", "K", args[1]});
    // The header text: one undo step, and none when it is the same (EDIT).
    if (var == "header_text") return quiet(schematic({"setprop", "schematic", args[1]}));
    if (std::find(kGuiVariables.begin(), kGuiVariables.end(), var) != kGuiVariables.end()) return done();
    return unsupported("set " + var);
  }

  // ---- getprop / setprop ---------------------------------------------------
  cmd::CommandResult getprop(Args args) {
    if (args.empty()) return wrong_args("getprop");
    if (args[0] == "instance" && (args.size() == 2 || args.size() == 3)) return getprop_instance(args.subspan(1));
    if (args[0] == "rect" && (args.size() == 3 || args.size() == 4)) return getprop_rect(args.subspan(1));
    if (args[0] == "symbol" && (args.size() == 2 || args.size() == 3)) return schematic(words({"getprop"}, args));
    return wrong_args("getprop");
  }

  // `<inst>` of the xschem table: an index (from 0, in file order) when it
  // is all decimal digits, otherwise an instance name, so an instance named
  // `3` is reached only by its index ("Instance addressed by index").
  static std::optional<std::size_t> instance_index(const Document& doc, const std::string& inst) {
    if (!all_digits(inst)) return find_instance(doc, inst);
    const auto n = parse_int(inst);
    if (n && static_cast<std::size_t>(*n) < doc.instances.size()) return static_cast<std::size_t>(*n);
    return std::nullopt;
  }

  cmd::CommandResult getprop_instance(Args args) {
    const Document* doc = document();
    if (doc == nullptr) return no_document();
    const auto index = instance_index(*doc, args[0]);
    if (!index) return fail(kNoObject, "xschem getprop: instance not found:" + args[0]);
    const auto key = args.size() > 1 ? std::optional<std::string>{args[1]} : std::nullopt;
    return done(property_value(doc->instances[*index].props, key));
  }

  cmd::CommandResult getprop_rect(Args args) {
    const Document* doc = document();
    if (doc == nullptr) return no_document();
    const auto layer = parse_int(args[0]);
    const auto n = parse_int(args[1]);
    long long seen = 0;
    for (const BoxRecord& box : doc->boxes) {
      if (!layer || !n || box.layer != *layer || seen++ != *n) continue;
      const auto key = args.size() > 2 ? std::optional<std::string>{args[2]} : std::nullopt;
      return done(property_value(box.props, key));
    }
    return fail(kNoObject, "xschem getprop rect: no such box");
  }

  // `-fast` and `-fastundo` are accepted before the object kind; Hefesto
  // always records the undo step (it has no redraw to skip).
  cmd::CommandResult setprop(Args args) {
    if (!args.empty() && (args[0] == "-fast" || args[0] == "-fastundo")) args = args.subspan(1);
    if (!args.empty() && args[0] == "rect") return setprop_rect(args.subspan(1));
    if (args.size() < 3 || args.size() > 4 || args[0] != "instance") return wrong_args("setprop");
    return schematic(words({"setprop"}, args));
  }

  // `xschem setprop rect <layer> <n> <key> [<value>]`: `schematic setprop
  // box` (one undo step, none when the value is the same); result empty. A
  // missing box raises as `getprop rect` does.
  cmd::CommandResult setprop_rect(Args args) {
    if (args.size() < 3 || args.size() > 4) return wrong_args("setprop");
    const Document* doc = document();
    if (doc == nullptr) return no_document();
    const auto layer = parse_int(args[0]);
    const auto n = parse_int(args[1]);
    const auto on_layer = [&layer](const BoxRecord& box) { return box.layer == *layer; };
    if (!layer || !n || *n < 0 || std::count_if(doc->boxes.begin(), doc->boxes.end(), on_layer) <= *n) {
      return fail(kNoObject, "xschem setprop rect: no such box");
    }
    return quiet(schematic(words({"setprop", "box"}, args)));
  }

  // `result` with an empty value when it succeeded.
  static cmd::CommandResult quiet(cmd::CommandResult result) {
    if (result.ok()) result.value = cmd::Value{};
    return result;
  }

  // ---- documents and hierarchy ---------------------------------------------
  cmd::CommandResult load(Args args) {
    if (args.empty() || args.size() > 2) return wrong_args("load");
    return schematic({"open", args[0], "-window", "current"});
  }

  cmd::CommandResult load_new_window(Args args) {
    if (args.size() > 1) return wrong_args("load_new_window");
    if (args.empty() || args[0].empty()) return schematic({"new", "schematic"});
    return schematic({"open", args[0], "-window", "new"});
  }

  cmd::CommandResult save(Args args) {
    if (args.size() > 1) return wrong_args("save");
    const Document* doc = document();
    if (doc == nullptr) return no_document();
    if (!doc->modified) return done();
    const cmd::CommandResult saved = schematic({"save"});
    return saved.ok() ? done() : saved;
  }

  // `xschem netlist` (Q-SCHEM-61 (a)). With xschem-compat ON it returns
  // xschem's value, 0 on success and 1 after a run that reports failure,
  // without raising: the file is written anyway (as xschem writes it) and
  // the run's exit status becomes 10. With xschem-compat OFF a failure
  // raises, as `schematic netlist` does. An interrupted run raises in both.
  cmd::CommandResult netlist(Args args) {
    if (!args.empty()) return wrong_args("netlist");
    const Document* doc = document();
    if (doc == nullptr) return no_document();
    const std::string name = state_.netlist_name.empty() ? doc->path.stem().generic_string() + ".spice"
                                                         : std::exchange(state_.netlist_name, std::string{});
    const bool compat = session_compat(session_);
    std::vector<std::string> command{"netlist", (netlist_dir() / name).generic_string()};
    if (compat) command.emplace_back("-force");
    using Outcome = Session::NetlistOutcome;
    session_.last_netlist = Outcome::none;
    cmd::CommandResult result = schematic(std::move(command));
    if (result.ok()) return done(0);
    const Outcome outcome = session_.last_netlist;
    if (outcome == Outcome::none || outcome == Outcome::interrupted) return result;  // raises in both modes
    // ON: xschem's failure value 1 (also when the file could not be written)
    // and exit status 10 (Q-SCHEM-61). OFF raises, and a run that reported
    // an error still leaves exit status 10 for a later plain `quit`
    // (Q-SCHEM-71, approved 2026-11-28).
    if (compat || outcome == Outcome::failed) mark_netlist_failed();
    return compat ? done(1) : result;
  }

  void mark_netlist_failed() {
    if (session_.script != nullptr && session_.script->exit_status == 0) {
      session_.script->exit_status = kNetlistFailedStatus;
    }
  }

  // `xschem saveas <file> [schematic|symbol]`: `schematic save <file>`
  // without asking; the kind word is accepted and changes nothing (the
  // document is written as the kind it is, whatever the word or the
  // extension). 1 when the file is written, 0 otherwise.
  // Without `<file>` the editor's save dialog asks for one (Q-SCHEM-72;
  // cancelled: 0); with no editor it raises.
  cmd::CommandResult saveas(Args args) {
    if (args.size() > 2) return wrong_args("saveas");
    if (args.empty() && !editor_attached()) return needs_editor("saveas");
    const Document* doc = document();
    if (doc == nullptr) return no_document();
    const std::optional<platform::Path> file =
        args.empty() ? choose_save_file(*doc) : std::optional<platform::Path>{platform::Path{args[0]}};
    if (!file) return done(0);
    return done(schematic({"save", file->generic_string(), "-force"}).ok() ? 1 : 0);
  }

  // `xschem clear [force] [schematic|symbol]`: the active document becomes
  // a new empty unsaved one. Without `force` a modified document is saved
  // first with xschem-compat ON (as xschem does in a run without its GUI;
  // one never saved is dropped), and refused with xschem-compat OFF
  // ("clear without force"; Hefesto has no prompt in a script run).
  cmd::CommandResult clear(Args args) {
    const bool force = !args.empty() && args[0] == "force";
    const Args rest = args.subspan(force ? 1 : 0);
    if (rest.size() > 1) return wrong_args("clear");
    const std::string kind = !rest.empty() && rest[0] == "symbol" ? "symbol" : "schematic";
    if (document() != nullptr) {
      bool cancelled = false;
      cmd::CommandResult closed = force ? done() : save_before_clear(cancelled);
      if (cancelled) return done();  // the editor's question was cancelled: nothing changes
      if (closed.ok()) closed = schematic({"close", "-discard"});
      if (!closed.ok()) return closed;
    }
    const cmd::CommandResult created = schematic({"new", kind});
    return created.ok() ? done() : created;
  }

  // "clear without force": with an editor a modified document is asked
  // about; without one it is saved first with xschem-compat ON (one never
  // saved is dropped), refused with it OFF.
  cmd::CommandResult save_before_clear(bool& cancelled) {
    const Document& doc = *document();
    if (!doc.modified) return done();
    if (editor_attached()) return ask_before_clear(doc, cancelled);
    if (!session_compat(session_)) return fail(kUnsaved, "schematic: unsaved changes");
    return doc.path.empty() ? done() : schematic({"save"});
  }

  // Q-SCHEM-72 (approved 2026-11-28, both modes): the editor asks as it does
  // before closing a modified document: save (through the save dialog when
  // the document has no file), discard, or cancel (the default, also when
  // the editor installed no question).
  cmd::CommandResult ask_before_clear(const Document& doc, bool& cancelled) {
    static const std::array<std::string, 3> kAnswers{"save", "discard", "cancel"};
    const std::string question = "Save the changes to " + current_name(doc) + "?";
    const std::size_t answer = hooks().ask ? hooks().ask(question, kAnswers, 2) : 2;
    cancelled = answer > 1;
    if (answer != 0) return done();
    if (!doc.path.empty()) return schematic({"save"});
    const std::optional<platform::Path> file = choose_save_file(doc);
    cancelled = !file;
    return file ? schematic({"save", file->generic_string(), "-force"}) : done();
  }

  // `xschem instance <sym> <x> <y> <rot> <flip> [<props>]`: `schematic place`.
  cmd::CommandResult instance(Args args) {
    if (args.size() < 5 || args.size() > 6) return wrong_args("instance");
    std::vector<std::string> command{"place", args[0], args[1], args[2], "-rot", args[3], "-flip", args[4]};
    if (args.size() == 6) {
      command.emplace_back("-props");
      command.push_back(args[5]);
    }
    const cmd::CommandResult placed = schematic(std::move(command));
    return placed.ok() ? done() : placed;
  }

  // `xschem copy`: the selection to the clipboard (`schematic clipboard copy`).
  cmd::CommandResult copy(Args args) {
    if (!args.empty()) return wrong_args("copy");
    const cmd::CommandResult copied = schematic({"clipboard", "copy"});
    return copied.ok() ? done() : copied;
  }

  // `xschem paste <x> <y>`: `schematic paste`; without a point the editor
  // starts its interactive Paste at the pointer (Q-SCHEM-72), and a run with
  // no editor raises.
  cmd::CommandResult paste(Args args) {
    if (args.empty()) return paste_interactive();
    if (args.size() != 2) return wrong_args("paste");
    const cmd::CommandResult pasted = schematic({"paste", args[0], args[1]});
    return pasted.ok() ? done() : pasted;
  }

  cmd::CommandResult paste_interactive() {
    if (!editor_attached()) return needs_editor("paste");
    if (hooks().paste_at_pointer && hooks().paste_at_pointer()) return done();
    return fail(kXschemNeedsEditor, "xschem paste: the editor cannot start a paste");
  }

  cmd::CommandResult go_back(Args args) { return args.empty() ? schematic({"ascend"}) : wrong_args("go_back"); }

  cmd::CommandResult descend(Args args) {
    if (args.size() > 3) return wrong_args("descend");
    const long long n = args.empty() ? 1 : parse_int(args[0]).value_or(1);
    std::optional<std::string> inst = args.size() == 3 ? std::optional<std::string>{args[2]} : std::nullopt;
    if (!inst) {
      const cmd::CommandResult selection = schematic({"selection"});
      if (!selection.ok()) return selection;
      inst = first_selected_instance(selection.value);
    }
    // 1 when it descended, 0 otherwise (nothing selected, not an instance,
    // no schematic, the depth limit), never raising, in both modes (golden
    // case SCHEM-SIM-03); `schematic descend` keeps returning the path.
    if (!inst) return done(0);
    const cmd::CommandResult result = descend_into(*inst, n);
    return done_with(result.ok() ? 1 : 0, warnings_of(result));
  }

  // The warnings of a result, without its errors.
  static std::vector<diag::Diagnostic> warnings_of(const cmd::CommandResult& result) {
    std::vector<diag::Diagnostic> warnings;
    std::copy_if(result.diagnostics.begin(), result.diagnostics.end(), std::back_inserter(warnings),
                 [](const diag::Diagnostic& d) { return d.severity != diag::Severity::error; });
    return warnings;
  }

  // The hierarchy path the session shows (its descents, top first).
  [[nodiscard]] HierPath current_path() const {
    HierPath path;
    for (const HierFrame& frame : session_.edit.hierarchy) path.elements.push_back(frame.element);
    return path;
  }

  // `xschem resolved_net [<net>]`: the topmost name of the net of the
  // current level; without `<net>` the net of the one selected wire, label
  // or pin, and the empty string for any other selection. Both modes.
  cmd::CommandResult resolved_net(Args args) {
    if (args.size() > 1) return wrong_args("resolved_net");
    const Document* doc = document();
    if (doc == nullptr) return no_document();
    const std::string net = args.empty() ? selected_net(*doc) : args[0];
    if (net.empty()) return done(std::string{});
    return done(schem::resolved_net(session_, current_path(), net));
  }

  // The net of the selection when it is exactly one wire, or one label or
  // port instance; empty otherwise.
  std::string selected_net(const Document& doc) {
    const cmd::CommandResult selection = schematic({"selection"});
    const auto* list = std::get_if<cmd::Value::List>(&selection.value.data());
    if (!selection.ok() || list == nullptr || list->size() != 1) return {};
    const std::string entry = list->front().to_string();
    if (entry.rfind("wire ", 0) == 0) {
      const auto index = parse_int(std::string_view{entry}.substr(5));
      return index && *index >= 0 ? wire_net(session_, doc, static_cast<std::size_t>(*index)) : std::string{};
    }
    if (entry.rfind("instance ", 0) != 0) return {};
    const auto index = find_instance(doc, entry.substr(9));
    return index ? single_pin_net(session_, doc, *index) : std::string{};
  }

  cmd::CommandResult descend_into(const std::string& inst, long long n) {
    std::vector<std::string> command{"descend", inst};
    std::vector<diag::Diagnostic> warnings;
    const BusExpansion bus = session_bus(inst, session_, warnings);
    if (bus.bits.size() > 1) {
      const auto element = vector_element(bus.bits, n);
      if (!element) return fail(kNoObject, "xschem descend: no element " + std::to_string(n) + " of " + inst);
      command.push_back(*element);
    }
    cmd::CommandResult result = schematic(std::move(command));
    if (result.ok()) state_.last_descended = inst;
    result.diagnostics.insert(result.diagnostics.begin(), warnings.begin(), warnings.end());
    return result;
  }

  cmd::CommandResult change_sch_path(Args args) {
    if (args.empty() || args.size() > 2) return wrong_args("change_sch_path");
    if (state_.last_descended.empty()) return fail(kNoObject, "xschem change_sch_path: no instance descended into");
    const auto n = parse_int(args[0]);
    if (!n) return wrong_args("change_sch_path");
    const cmd::CommandResult up = schematic({"ascend"});
    return up.ok() ? descend_into(state_.last_descended, *n) : up;
  }

  // ---- selection and highlighting ------------------------------------------
  // `xschem select instance|wire|text <id> [clear] [fast]`: `schematic
  // select` (with `-remove` for `clear`) of the object `<id>`, an instance
  // addressed as for getprop (an index when all digits, otherwise a name),
  // a wire or text by its index; `fast` is accepted. 1 when the object
  // exists, 0 otherwise. Both modes (M8 round 10: the instance index was
  // passed on as a name, and `clear`/`fast` were usage errors). Other forms
  // go to `schematic select` as written.
  cmd::CommandResult select(Args args) {
    if (args.size() < 2 || (args[0] != "instance" && args[0] != "wire" && args[0] != "text")) {
      return schematic(words({"select"}, args));
    }
    bool remove = false;
    for (const std::string& flag : args.subspan(2)) {
      if (flag != "clear" && flag != "fast") return wrong_args("select");
      remove = remove || flag == "clear";
    }
    const Document* doc = document();
    if (doc == nullptr) return no_document();
    const std::optional<std::string> id = select_id(*doc, args[0], args[1]);
    if (!id) return done(0);
    std::vector<std::string> command{"select", args[0], *id};
    if (remove) command.emplace_back("-remove");
    const cmd::CommandResult changed = schematic(std::move(command));
    return changed.ok() ? done(1) : changed;
  }

  // The word `schematic select <kind>` addresses object `<id>` of an
  // `xschem select` by: an instance's name (found as getprop finds it), the
  // index of a wire or text; nullopt when no such object exists. An
  // instance whose name is empty or an earlier instance's cannot be
  // addressed by name and is reported as missing.
  static std::optional<std::string> select_id(const Document& doc, const std::string& kind, const std::string& id) {
    if (kind == "instance") {
      const auto index = instance_index(doc, id);
      if (!index) return std::nullopt;
      std::string name = get_token(doc.instances[*index].props, "name").value_or(std::string{});
      if (name.empty() || find_instance(doc, name) != index) return std::nullopt;
      return name;
    }
    const auto n = all_digits(id) ? parse_int(id) : std::nullopt;
    const std::size_t count = kind == "wire" ? doc.wires.size() : doc.texts.size();
    if (!n || static_cast<std::size_t>(*n) >= count) return std::nullopt;
    return std::to_string(*n);
  }

  cmd::CommandResult unselect_all(Args args) {
    if (args.size() > 1) return wrong_args("unselect_all");
    const cmd::CommandResult result = schematic({"select", "clear"});
    return result.ok() ? done() : result;
  }

  // The selection of the active document, after `schematic selection` has
  // dropped the objects that no longer exist.
  const Selection* current_selection() {
    const OpenDocument* open = active_document(session_);
    if (open == nullptr || !schematic({"selection"}).ok()) return nullptr;
    return &session_.edit.selections[open->id];
  }

  // `xschem selected_set [inst|rect|text]` (scenario "Search result and
  // selected_set formats").
  cmd::CommandResult selected_set(Args args) {
    if (args.size() > 1) return wrong_args("selected_set");
    const std::string what = args.empty() ? "inst" : args[0];
    if (what != "inst" && what != "rect" && what != "text") return wrong_args("selected_set");
    const Selection* selection = current_selection();
    if (selection == nullptr) return no_document();
    const Document& doc = *document();
    if (what == "rect") return done(selected_boxes(doc, *selection));
    if (what == "text") return done(selected_texts(doc, *selection));
    return done(selected_instance_names(doc, *selection));
  }

  // `xschem search regex|exact <select> <key> <value> [no_match_case]
  // [nodraw]`: 1 when anything matched, 0 otherwise.
  cmd::CommandResult search(Args args) {
    const auto request = parse_xschem_search(args);
    if (!request) return wrong_args("search");
    OpenDocument* open = active_document(session_);
    if (open == nullptr) return no_document();
    const Document& doc = open->document;
    (void)follow_script_library_path(interp_, session_, session_files(session_));
    diag::CollectingSink warnings;
    const SymbolLookup lookup = symbol_lookup(doc);
    const SearchSymbol symbol_of = [&](std::size_t i) -> const Symbol* {
      return &session_.symbols.resolve(Reference{instance_lookup_reference(doc.instances[i])}, doc, lookup.context(warnings));
    };
    const auto found = xschem_search_matches(interp_, doc, *request, symbol_of);
    if (!found) return fail(found.error());
    cmd::CommandResult applied = apply_search(*request, found.value());
    if (!applied.ok()) return applied;
    return done_with(found.value().empty() ? 0 : 1, warnings.take());
  }

  // `<select>` 1 adds the matches to the selection, -1 takes them out of it,
  // 0 highlights the matched instances and the nets of the matched wires.
  // Every change goes through a `schematic select` or `schematic hilight`
  // command, so it is dispatched and logged like any other (M8 round 9 fix
  // pass: the selection was edited directly).
  cmd::CommandResult apply_search(const XschemSearch& request, const std::vector<ObjectRef>& found) {
    const std::map<ObjectKind, std::vector<std::string>> ids = search_ids(*document(), found);
    if (request.select == 0) return hilight_matches(ids);
    for (const auto& [kind, words] : ids) {
      std::vector<std::string> command{"select", std::string{search_kind_word(kind)}};
      command.insert(command.end(), words.begin(), words.end());
      if (request.select < 0) command.emplace_back("-remove");
      const cmd::CommandResult changed = schematic(command);
      if (!changed.ok()) return changed;
    }
    return done();
  }

  cmd::CommandResult hilight_matches(const std::map<ObjectKind, std::vector<std::string>>& ids) {
    if (const auto names = ids.find(ObjectKind::instance); names != ids.end()) {
      for (const std::string& name : names->second) {
        const cmd::CommandResult lit = schematic({"hilight", "instance", name});
        if (!lit.ok()) return lit;
      }
    }
    const auto wires = ids.find(ObjectKind::wire);
    if (wires == ids.end()) return done();
    std::vector<std::string> command{"hilight", "wire"};
    command.insert(command.end(), wires->second.begin(), wires->second.end());
    const cmd::CommandResult lit = schematic(command);
    return lit.ok() ? done() : lit;
  }

  // The `schematic select` word of a kind `xschem search` matches.
  static std::string_view search_kind_word(ObjectKind kind) {
    switch (kind) {
      case ObjectKind::instance:
        return "instance";
      case ObjectKind::wire:
        return "wire";
      case ObjectKind::text:
        return "text";
      default:
        return "box";
    }
  }

  // The matches as `schematic select` addresses them, per kind: an instance
  // by its name, any other object by its index. An instance with no name,
  // or whose name an earlier instance also carries, cannot be addressed by
  // `schematic select` and is left out.
  static std::map<ObjectKind, std::vector<std::string>> search_ids(const Document& doc,
                                                                   const std::vector<ObjectRef>& found) {
    std::map<ObjectKind, std::vector<std::string>> ids;
    for (const ObjectRef& ref : found) {
      if (ref.kind != ObjectKind::instance) {
        ids[ref.kind].push_back(std::to_string(ref.index));
        continue;
      }
      std::string name = get_token(doc.instances[ref.index].props, "name").value_or(std::string{});
      if (!name.empty() && find_instance(doc, name) == ref.index) ids[ref.kind].push_back(std::move(name));
    }
    return ids;
  }

  cmd::CommandResult hilight_instname(Args args) {
    const bool fast = !args.empty() && args[0] == "-fast";
    if (args.size() != (fast ? 2U : 1U)) return wrong_args("hilight_instname");
    return schematic({"hilight", "instance", args.back()});
  }

  cmd::CommandResult hilight_netname(Args args) {
    if (args.size() != 1) return wrong_args("hilight_netname");
    return schematic({"hilight", "net", args[0]});
  }

  cmd::CommandResult unhilight_all(Args /*args*/) {
    const cmd::CommandResult result = schematic({"hilight", "clear", "all"});
    return result.ok() ? done() : result;
  }

  // ---- connectivity, caches and lists ---------------------------------------
  cmd::CommandResult rebuild_connectivity(Args /*args*/) {
    (void)schematic({"check"});  // its list and its errors are not returned
    return done();
  }

  cmd::CommandResult reset_caches(Args /*args*/) {
    const cmd::CommandResult result = schematic({"reload_symbols"});
    return result.ok() ? done() : result;
  }

  // `{name symbol type}` per instance, in file order.
  cmd::CommandResult instance_list(Args args) {
    if (!args.empty()) return wrong_args("instance_list");
    const Document* doc = document();
    if (doc == nullptr) return no_document();
    std::map<std::string, std::string> types;
    cmd::Value::List list;
    for (const InstanceRecord& instance : doc->instances) {
      auto [it, added] = types.try_emplace(instance.symbol);
      if (added) it->second = symbol_type(instance.symbol);
      list.emplace_back(cmd::Value::List{get_token(instance.props, "name").value_or(std::string{}), instance.symbol,
                                         it->second});
    }
    return done(std::move(list));
  }

  std::string symbol_type(const std::string& reference) {
    const cmd::CommandResult type = schematic({"getprop", "symbol", reference, "type"});
    return type.ok() ? type.value.to_string() : std::string{};
  }

  script::Interpreter& interp_;
  Session& session_;
  XschemState state_;
};

}  // namespace

std::span<const std::string_view> xschem_subcommands() {
  return kSubcommands;
}

namespace {

// The folder `./`, `../` and `.` resolve against: the active document's;
// empty for an unsaved document or none, which resolves no relative
// reference (Q-SCHEM-30, Q-SCHEM-38 (a): never the folder Hefesto was
// started in, as the symbol cache does).
platform::Path reference_folder(Session& session) {
  const OpenDocument* active = active_document(session);
  if (active != nullptr && !active->document.path.empty()) return active->document.path.parent_path();
  return {};
}

// `abs_sym_path <ref>` ("tcleval values", table "Procedures that xschem
// provides"): the file `ref` resolves to by "Symbol references", whether or
// not it exists, with SCHEM-LIB-001 for a reference resolved against the
// schematic folder (Q-SCHEM-30); with no document folder a reference that
// needs one is returned unchanged.
cmd::CommandResult abs_sym_path(Session& session, const cmd::Invocation& inv) {
  if (inv.args.size() != 1) return fail(kUsage, "wrong # args: should be \"abs_sym_path reference\"");
  const ResolvedReference found =
      resolve_reference(inv.args[0], reference_folder(session), session.search_path, session_files(session));
  // An absolute reference is returned as written: the path library's
  // `generic_string` folds `//` on some platforms and not on others.
  const bool as_written = found.via == ResolvedVia::absolute || !found.file.is_absolute();
  cmd::CommandResult result = done(as_written ? inv.args[0] : found.file.generic_string());
  if (found.via == ResolvedVia::relative || found.via == ResolvedVia::document_folder) {
    result.diagnostics.push_back(diag::make("SCHEM-LIB-001", "Relative symbol reference " + inv.args[0] +
                                                                 " resolved against the schematic folder " +
                                                                 found.folder.generic_string() +
                                                                 "; xschem resolves it against its start folder"));
  }
  return result;
}

// `rel_sym_path <file>`: the reference Hefesto writes for `file` (relative
// to the first search-path folder holding it, in its alias form, else the
// bare name in the document folder, else the path itself).
cmd::CommandResult rel_sym_path(Session& session, const cmd::Invocation& inv) {
  if (inv.args.size() != 1) return fail(kUsage, "wrong # args: should be \"rel_sym_path file\"");
  const platform::Path file{inv.args[0]};
  if (!file.is_absolute()) return done(inv.args[0]);
  return done(shortest_reference(file.lexically_normal(), reference_folder(session), session.search_path));
}

}  // namespace

void register_xschem_command(script::Interpreter& interpreter, Session& session) {
  auto xschem = std::make_shared<Xschem>(interpreter, session);
  interpreter.define_command("xschem", [xschem](const cmd::Invocation& inv) { return xschem->run(inv); });
  // M9 R13 (R13-SCHEM-2): the results are unloaded when the session ends,
  // as xschem frees them at exit; a later interpreter replaces this.
  session.at_session_end = [weak = std::weak_ptr<Xschem>{xschem}] {
    if (const auto alive = weak.lock()) alive->end_session();
  };
  Session* s = &session;
  script::Interpreter* interp = &interpreter;
  // "Seen by scripts": a script's XSCHEM_LIBRARY_PATH applies from the next lookup on.
  interpreter.define_command("abs_sym_path", [s, interp](const cmd::Invocation& inv) {
    (void)follow_script_library_path(*interp, *s, session_files(*s));
    return abs_sym_path(*s, inv);
  });
  interpreter.define_command("rel_sym_path", [s, interp](const cmd::Invocation& inv) {
    (void)follow_script_library_path(*interp, *s, session_files(*s));
    return rel_sym_path(*s, inv);
  });
}

}  // namespace hefesto::schem
