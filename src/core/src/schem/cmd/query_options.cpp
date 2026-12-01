// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The read-only and netlisting options of `schematic` that CMD implements:
// getprop, instances, netlist and check (capability schematic-command
// "Subcommand table", "Return values and errors in scripts"). Netlisting
// runs in the session's environment: its symbol cache and search path, the
// platform file system, the active PDK root, and a Tcl bridge over a
// sandboxed interpreter holding the xschem procedures and the session's
// `xschemrc` files, so `tcleval(...)` values are evaluated (capability
// schematic-symbols-and-libraries "tcleval values"). The front end's
// Interrupt cancels a run (SCHEM-CMD-011).
//
// Owner: CMD.

#include <array>
#include <charconv>
#include <deque>
#include <optional>
#include <string>
#include <type_traits>
#include <utility>

#include "hefesto/editor/editor_state.hpp"
#include "hefesto/schem/cmd/session_environment.hpp"
#include "hefesto/schem/edit/operations.hpp"
#include "hefesto/schem/file/properties.hpp"
#include "hefesto/schem/lib/reference.hpp"
#include "hefesto/schem/lib/symbol_cache.hpp"
#include "hefesto/schem/net/netlist.hpp"
#include "hefesto/schem/sim/deck.hpp"
#include "hefesto/schem/tcl/tcl_environment.hpp"
#include "hefesto/script/progress.hpp"
#include "hefesto/ui/state.hpp"
#include "internal.hpp"

namespace hefesto::schem::cmdimpl {

namespace {

constexpr std::array<std::string_view, 4> kGetpropKinds{"instance", "symbol", "wire", "schematic"};
constexpr std::array<std::string_view, 6> kGlobalTags{"K", "G", "V", "S", "F", "E"};

std::optional<std::string> key_at(std::span<const std::string> args, std::size_t index) {
  return index < args.size() ? std::optional<std::string>{args[index]} : std::nullopt;
}

std::optional<std::size_t> parse_index(std::string_view text) {
  std::size_t value = 0;
  const auto [end, ec] = std::from_chars(text.data(), text.data() + text.size(), value);
  if (ec != std::errc{} || end != text.data() + text.size()) return std::nullopt;
  return value;
}

cmd::CommandResult getprop_instance(const Document& document, std::span<const std::string> args) {
  const auto index = find_instance(document, args[0]);
  if (!index) return fail(kNoObject, "schematic: no instance \"" + args[0] + "\"");
  return cmd::CommandResult::success(property_value(document.instances[*index].props, key_at(args, 1)));
}

cmd::CommandResult getprop_symbol(cmd::CommandContext& ctx, Session& session, const Document& document,
                                  std::span<const std::string> args) {
  const ResolveContext context{session.search_path, ctx.services().files, &ctx.sink(),
                               ctx.project().compat.xschem_compat};
  const Symbol& symbol = session.symbols.resolve(Reference{args[0]}, document, context);
  if (symbol.placeholder) return fail(kNoObject, "schematic: no symbol \"" + args[0] + "\"");
  return cmd::CommandResult::success(property_value(symbol.property(), key_at(args, 1)));
}

cmd::CommandResult getprop_wire(const Document& document, std::span<const std::string> args) {
  const auto index = parse_index(args[0]);
  if (!index || *index >= document.wires.size()) return fail(kNoObject, "schematic: no wire \"" + args[0] + "\"");
  return cmd::CommandResult::success(property_value(document.wires[*index].props, key_at(args, 1)));
}

cmd::CommandResult getprop_schematic(const Document& document, std::span<const std::string> args) {
  if (args.empty()) return cmd::CommandResult::success(document.header_text);
  const auto tag = match_keyword(args[0], kGlobalTags);
  if (!tag) return fail(tag.error());
  const GlobalProperties& g = document.globals;
  const std::array<const std::string*, 6> texts{&g.k, &g.g, &g.v, &g.s, &g.f, &g.e};
  return cmd::CommandResult::success(*texts.at(tag.value()));
}

// `-hier`, `-top`, `-flat` and the other flags of `netlist`, in this order.
constexpr std::array kNetlistFlags{FlagSpec{"-hier"},     FlagSpec{"-top"},      FlagSpec{"-flat"},
                                   FlagSpec{"-lvs"},      FlagSpec{"-topsubckt"}, FlagSpec{"-lvsignore"},
                                   FlagSpec{"-noprefix"}, FlagSpec{"-buschar", true}, FlagSpec{"-uppercase"},
                                   FlagSpec{"-force"}};
enum NetlistFlag : std::size_t { kHier, kTop, kFlat, kLvs, kTopSubckt, kLvsIgnore, kNoPrefix, kBusChar, kUpper, kForce };

std::optional<NetlistOptions> netlist_options(cmd::CommandContext& ctx, const ParsedArgs& parsed) {
  const int modes = int{parsed.has(kHier)} + int{parsed.has(kTop)} + int{parsed.has(kFlat)};
  if (modes > 1 || (parsed.has(kBusChar) && parsed.flags[kBusChar]->size() != 2)) return std::nullopt;
  NetlistOptions options;
  if (parsed.has(kTop)) options.hierarchy = Hierarchy::top;
  if (parsed.has(kFlat)) options.hierarchy = Hierarchy::flat;
  options.lvs_netlist = parsed.has(kLvs);
  options.top_is_subckt = parsed.has(kTopSubckt);
  options.lvs_ignore = parsed.has(kLvsIgnore);
  options.spiceprefix = !parsed.has(kNoPrefix);
  options.bus_replacement_char = parsed.flags[kBusChar].value_or(std::string{});
  options.uppercase_subckt = parsed.has(kUpper);
  options.portable_paths = ctx.project().portable_netlist_paths;
  return options;
}

// Stores the computed `lab` values (Q-SCHEM-29) in the open documents they
// belong to, without marking them modified ("Document and session state").
// A label targets a wire or an instance (ComputedLabel::target).
std::string* label_props(Document& document, const ComputedLabel& label) {
  if (label.target == LabelTarget::wire) {
    return label.instance < document.wires.size() ? &document.wires[label.instance].props : nullptr;
  }
  return label.instance < document.instances.size() ? &document.instances[label.instance].props : nullptr;
}

void apply_labels(Session& session, const std::vector<ComputedLabel>& labels) {
  for (const ComputedLabel& label : labels) {
    for (OpenDocument& open : session.documents) {
      std::string* props = open.document.path == label.schematic ? label_props(open.document, label) : nullptr;
      if (props != nullptr) *props = set_token(*props, "lab", encoded_value(label.lab));
    }
  }
}

std::string error_list(const std::vector<diag::Diagnostic>& diagnostics) {
  std::string text;
  for (const diag::Diagnostic& d : diagnostics) {
    if (d.severity != diag::Severity::error) continue;
    if (!text.empty()) text += '\n';
    text += d.text;
  }
  return text.empty() ? std::string{"schematic: the netlist run failed"} : text;
}

// The policy of a run's `tcleval` interpreter: the project interpreter's,
// plus what the `xschemrc` files are evaluated under when the document is
// opened (xschemrc_policy: their folders readable, and the synthetic
// `env(HOME)` and `env(PWD)`, the document's folder, of Q-SCHEM-38 (a)), so
// an rc file runs the same way in both places.
script::SandboxPolicy tcleval_policy(const script::SandboxPolicy& project, const std::optional<XschemrcInput>& files) {
  script::SandboxPolicy policy = project;
  if (!files) return policy;
  script::SandboxPolicy rc = xschemrc_policy(*files);
  policy.read_only_roots.insert(policy.read_only_roots.end(), rc.read_only_roots.begin(), rc.read_only_roots.end());
  for (auto& [name, value] : rc.environment) policy.environment.insert_or_assign(name, std::move(value));
  return policy;
}

// The sandboxed interpreter `tcleval` values of one run are evaluated in
// (SYMLIB's TclEnvironment, under tcleval_policy()): the xschem procedures,
// with `abs_sym_path` resolving against `folder`, and the session's
// `xschemrc` files evaluated into it (their diagnostics were reported when
// the document was opened). nullptr without an editor.
std::unique_ptr<TclEnvironment> tcl_environment(cmd::CommandContext& ctx, const Session& session,
                                                const platform::Path& folder) {
  editor::EditorState* editor = ctx.editor();
  if (editor == nullptr) return nullptr;
  platform::FileSystem& fs = ctx.services().files;
  ProcedureHooks hooks;
  hooks.abs_sym_path = [&session, &fs, folder](std::string_view reference) {
    const ResolvedReference found = resolve_reference(reference, folder, session.search_path, fs);
    return found.file.is_absolute() ? found.file.generic_string() : std::string{reference};
  };
  const std::optional<XschemrcInput> files =
      session.xschemrc ? xschemrc_files(ctx, session, folder) : std::optional<XschemrcInput>{};
  auto tcl = std::make_unique<TclEnvironment>(*editor, tcleval_policy(editor->script.sandbox, files), fs,
                                              std::move(hooks));
  if (files) (void)tcl->load_xschemrc(*files);
  // From here on, the sandbox denials and stops of the run's tcleval values
  // reach the command's result (security review 12.1, S8-05); the xschemrc
  // diagnostics above were reported when the document was opened.
  tcl->set_diagnostics(&ctx.sink());
  return tcl;
}

// The front end's Interrupt (Ctrl-C or the Interrupt card,
// ui::request_interrupt): the flag the dispatcher reports `[Interrupted]`
// for after the command and then clears.
bool interrupt_pending(const editor::EditorState* editor) {
  return editor != nullptr && ui::state(*editor).interrupt_pending.load();
}

// While a netlist run lasts, a pending Interrupt stops the `tcleval` value
// being evaluated (through the progress hook every evaluation of the run's
// interpreter reports to, as the time limits of TclBridge do), so a value
// that loops does not hold the run until its time limit.
class InterruptHook {
 public:
  InterruptHook(editor::EditorState* editor, TclEnvironment* tcl) {
    if (editor == nullptr || tcl == nullptr) return;
    progress_ = &editor->script.progress;
    saved_ = progress_->handler;
    progress_->handler = [this, editor, tcl](const script::ScriptProgress& report) {
      if (saved_) saved_(report);
      if (!report.done && interrupt_pending(editor)) tcl->interpreter().request_interrupt();
    };
  }
  ~InterruptHook() {
    if (progress_ != nullptr) progress_->handler = std::move(saved_);
  }
  InterruptHook(const InterruptHook&) = delete;
  InterruptHook& operator=(const InterruptHook&) = delete;

 private:
  script::ProgressReporting* progress_ = nullptr;
  script::ProgressHandler saved_;
};

struct NetlistRun {
  NetlistResult result;
  bool interrupted = false;  // nothing is published, no file written
};

// Calls `body(environment)` with the session's netlist environment for a
// top document in `folder`: the symbol cache `symbols`, the session's search
// path, the platform files, the active PDK root and the Tcl bridge, with the
// front end's Interrupt watched while it runs. Shared by `netlist`, `check`,
// `deck` and, through session_environment(), the LVS `.sch` side and the
// `sim` schematic source (M9 R5 fix pass).
void with_environment(cmd::CommandContext& ctx, Session& session, SymbolCache& symbols, const platform::Path& folder,
                      const EnvironmentBody& body) {
  editor::EditorState* editor = ctx.editor();
  const std::unique_ptr<TclEnvironment> tcl = tcl_environment(ctx, session, folder);
  const TclBridge bridge = tcl != nullptr ? tcl->bridge() : TclBridge{};
  NetlistEnvironment environment{symbols, session.search_path, ctx.services().files,
                                 &bridge, sandbox_env(ctx, "PDK_ROOT"), 4};
  environment.interrupted = [editor] { return interrupt_pending(editor); };
  const InterruptHook hook(editor, tcl.get());
  body(environment);
}

// Calls `body(environment, top)` in with_environment() for the active
// document `top`, with the session's symbol cache.
template <typename Body>
auto in_session_environment(cmd::CommandContext& ctx, Session& session, Body&& body) {
  const Document& top = active_document(session)->document;
  std::optional<std::invoke_result_t<Body, const NetlistEnvironment&, const Document&>> out;
  with_environment(ctx, session, session.symbols, top.path.parent_path(),
                   [&](const NetlistEnvironment& environment) { out.emplace(body(environment, top)); });
  return std::move(*out);
}

// Runs the netlister on the active document in the session's environment
// and publishes its diagnostics and computed labels. An Interrupt pending
// before the run, or made during it, ends it without publishing anything.
NetlistRun run_netlist(cmd::CommandContext& ctx, Session& session, const NetlistOptions& options) {
  editor::EditorState* editor = ctx.editor();
  if (interrupt_pending(editor)) return {{}, true};
  NetlistRun run;
  run.result = in_session_environment(ctx, session, [&](const NetlistEnvironment& environment, const Document& top) {
    return netlist(environment, top, options, ctx.project().compat);
  });
  run.interrupted = interrupt_pending(editor);
  if (run.interrupted) return run;
  for (const diag::Diagnostic& d : run.result.diagnostics) ctx.emit(d);
  apply_labels(session, run.result.labels);
  return run;
}

cmd::CommandResult interrupted() {
  return fail(kNetlistInterrupted, "schematic: the netlist run was interrupted; no file is written");
}

// After a failed run with xschem-compat ON and no editor, the driver-check
// report goes to the process's stderr as xschem prints it (schematic-netlisting
// "Errors and warnings", paragraph "Report text on stderr"), through the raw
// channel of the front end (hefesto-cli); the coded diagnostics stay as they are.
void print_driver_report(cmd::CommandContext& ctx, const NetlistResult& result) {
  const cmd::ScriptSession& script = ctx.session();
  if (!result.failed || !ctx.project().compat.xschem_compat || ctx.editor_attached() || !script.write_stderr) return;
  const std::string report = driver_report_text(result);
  if (!report.empty()) script.write_stderr(report);
}

// The lines xschem prints on stdout during a netlist run (with xschem-compat
// ON, the `has_included_subcircuit: ...` line of schematic-netlisting
// "Included subcircuit pin order") go to the process's stdout when no editor
// is attached, through the raw channel of the front end.
void print_netlister_stdout(cmd::CommandContext& ctx, const NetlistResult& result) {
  const cmd::ScriptSession& script = ctx.session();
  if (result.stdout_text.empty() || ctx.editor_attached() || !script.write_stdout) return;
  script.write_stdout(result.stdout_text);
}

}  // namespace

std::string evaluated_schematic_value(cmd::CommandContext& ctx, const Session& session, const platform::Path& folder,
                                      std::string value, const std::string& reference) {
  if (!value.starts_with("tcleval(")) return value;
  const std::unique_ptr<TclEnvironment> tcl = tcl_environment(ctx, session, folder);
  const TclBridge bridge = tcl != nullptr ? tcl->bridge() : TclBridge{};
  TclContext context;
  context.owner = "symbol " + reference;
  value = bridge.evaluate(value, context);
  while (!value.empty() && value.back() == '\n') value.pop_back();
  return value;
}

cmd::CommandResult option_getprop(cmd::CommandContext& ctx, Session& session, std::span<const std::string> args) {
  if (args.empty()) return usage("getprop");
  const auto kind = match_keyword(args[0], kGetpropKinds);
  if (!kind) return fail(kind.error());
  const std::span<const std::string> rest = args.subspan(1);
  const Document& document = active_document(session)->document;
  if (kind.value() == 3) return rest.size() > 1 ? usage("getprop") : getprop_schematic(document, rest);
  if (rest.empty() || rest.size() > 2) return usage("getprop");
  if (kind.value() == 0) return getprop_instance(document, rest);
  if (kind.value() == 1) return getprop_symbol(ctx, session, document, rest);
  return getprop_wire(document, rest);
}

cmd::CommandResult option_instances(cmd::CommandContext& /*ctx*/, Session& session,
                                    std::span<const std::string> args) {
  static constexpr std::array kFlags{FlagSpec{"-pattern", true}};
  const auto parsed = parse_args(args, kFlags, "instances");
  if (!parsed || !parsed.value().positional.empty()) return parsed ? usage("instances") : fail(parsed.error());
  const std::string pattern = parsed.value().flags[0].value_or("*");
  cmd::Value::List list;
  for (const InstanceRecord& instance : active_document(session)->document.instances) {
    const std::string name = get_token(instance.props, "name").value_or(std::string{});
    if (!glob_match(pattern, name)) continue;
    list.emplace_back(cmd::Value::List{name, instance.symbol, instance.origin.x, instance.origin.y,
                                       instance.rotation, instance.flip});
  }
  return cmd::CommandResult::success(std::move(list));
}

cmd::CommandResult option_netlist(cmd::CommandContext& ctx, Session& session, std::span<const std::string> args) {
  const auto parsed = parse_args(args, kNetlistFlags, "netlist");
  if (!parsed) return fail(parsed.error());
  const auto options = netlist_options(ctx, parsed.value());
  if (!options || parsed.value().positional.size() > 1) return usage("netlist");
  const NetlistRun run = run_netlist(ctx, session, *options);
  using Outcome = Session::NetlistOutcome;
  session.last_netlist = run.interrupted ? Outcome::interrupted : run.result.failed ? Outcome::failed : Outcome::clean;
  if (run.interrupted) return interrupted();
  const NetlistResult& result = run.result;
  const bool to_file = !parsed.value().positional.empty();
  // A run that fails only on the net driver check still writes its file, as
  // xschem does (schematic-netlisting "Net driver check", Q-SCHEM-53).
  const bool write = !result.failed || result.driver_check_only || parsed.value().has(kForce);
  if (to_file && write) {
    const auto written = ctx.services().files.write_atomic(absolute_path(parsed.value().positional.front()), result.text);
    if (!written) return fail(written.error());
  }
  print_driver_report(ctx, result);
  print_netlister_stdout(ctx, result);
  if (result.failed) return fail(kNetlistFailed, error_list(result.diagnostics));
  return cmd::CommandResult::success(to_file ? std::string{} : result.text);
}

cmd::CommandResult option_check(cmd::CommandContext& ctx, Session& session, std::span<const std::string> args) {
  if (!args.empty()) return usage("check");
  const NetlistRun run = run_netlist(ctx, session, NetlistOptions{});
  if (run.interrupted) return interrupted();
  const NetlistResult& result = run.result;
  if (result.failed) return fail(kNetlistFailed, error_list(result.diagnostics));
  cmd::Value::List list;
  for (const diag::Diagnostic& d : result.diagnostics) list.emplace_back(d.text);
  return cmd::CommandResult::success(std::move(list));
}

// `deck [<file>]` (Subcommand table row `deck`; scenario "Deck of the
// active testbench"): SIMINT's build_deck() of the active document in the
// session's netlist environment, so `tcleval` values and the PDK root are
// those of `schematic netlist`. Without `<file>` the deck text; with it the
// file is written and its absolute path returned (relative `.include` paths
// are then tried in its folder first). A testbench that does not netlist
// fails with SCHEM-SIM-004 and writes nothing. No simulator is needed (M8).
cmd::CommandResult option_deck(cmd::CommandContext& ctx, Session& session, std::span<const std::string> args) {
  const auto parsed = parse_args(args, std::span<const FlagSpec>{}, "deck");
  if (!parsed) return fail(parsed.error());
  if (parsed.value().positional.size() > 1) return usage("deck");
  if (interrupt_pending(ctx.editor())) return interrupted();
  DeckOptions options;
  std::optional<platform::Path> file;
  if (!parsed.value().positional.empty()) {
    file = absolute_path(parsed.value().positional.front());
    options.netlist_folder = file->parent_path();
  }
  diag::Outcome<Deck> deck =
      in_session_environment(ctx, session, [&](const NetlistEnvironment& environment, const Document& top) {
        return build_deck(environment, top, options, ctx.project().compat);
      });
  if (interrupt_pending(ctx.editor())) return interrupted();
  if (!deck.ok()) return fail(deck.error());
  for (const diag::Diagnostic& d : deck.value().diagnostics) ctx.emit(d);
  if (!file) return cmd::CommandResult::success(std::move(deck.value().text));
  if (const auto written = ctx.services().files.write_atomic(*file, deck.value().text); !written) {
    return fail(written.error());
  }
  return cmd::CommandResult::success(file->generic_string());
}

namespace {

// A hierarchy path as `schematic hierarchy path` prints it: `.` at the top,
// otherwise `.` then each element followed by `.` (`.x1.xinv[2].`); nullopt
// for any other text.
std::optional<HierPath> parse_hier_path(std::string_view text) {
  if (text.empty() || text.front() != '.' || text.back() != '.') return std::nullopt;
  HierPath path;
  text.remove_prefix(1);
  while (!text.empty()) {
    const std::size_t dot = text.find('.');
    if (dot == 0) return std::nullopt;  // an empty element
    path.elements.emplace_back(text.substr(0, dot));
    text.remove_prefix(dot + 1);
  }
  return path;
}

}  // namespace

// `vector <net> [-path <hierarchy path>]` (Subcommand table row `vector`;
// scenario "Vector name of a net below the top"): SIMINT's vector_name() of
// `<net>` seen from the path, by default the current hierarchy path of the
// active document. A `-path` is walked through the instances whether or not
// the session has descended along it (review of PR #150: at the top,
// `vector A -path .x1.` gave `x1.a`, not the port's parent net). Read-only:
// a child schematic that is not open is read, not opened; no simulator is
// needed (M8).
cmd::CommandResult option_vector(cmd::CommandContext& ctx, Session& session, std::span<const std::string> args) {
  static constexpr std::array kFlags{FlagSpec{"-path", true}};
  const auto parsed = parse_args(args, kFlags, "vector");
  if (!parsed) return fail(parsed.error());
  if (parsed.value().positional.size() != 1) return usage("vector");
  const std::string& net = parsed.value().positional.front();
  const auto& text = parsed.value().flags[0];
  if (!text) {
    HierPath path;
    for (const HierFrame& frame : session.edit.hierarchy) path.elements.push_back(frame.element);
    return cmd::CommandResult::success(vector_name(session, path, net));
  }
  const auto path = parse_hier_path(*text);
  if (!path) return usage("vector");
  std::deque<OpenDocument> loaded;  // child schematics read for the walk
  const std::vector<PathLevel> levels = walk_hierarchy_path(ctx, *path, loaded);
  return cmd::CommandResult::success(vector_name(session, *path, net, levels));
}

}  // namespace hefesto::schem::cmdimpl

namespace hefesto::schem {

EnvironmentScope session_environment(cmd::CommandContext& ctx, Session& session) {
  return [&ctx, &session](SymbolCache& symbols, const platform::Path& folder, const EnvironmentBody& body) {
    cmdimpl::with_environment(ctx, session, symbols, folder, body);
  };
}

}  // namespace hefesto::schem
