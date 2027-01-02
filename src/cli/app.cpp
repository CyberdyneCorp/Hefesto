// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors

#include "app.hpp"

#include <algorithm>
#include <chrono>
#include <ctime>
#include <functional>
#include <filesystem>
#include <iostream>
#include <iterator>
#include <memory>
#include <mutex>
#include <optional>
#include <sstream>
#include <string>
#include <utility>

#include "hefesto/app/startup.hpp"
#include "hefesto/cell/crash.hpp"
#include "hefesto/cmd/all_commands.hpp"
#include "hefesto/cmd/command_log.hpp"
#include "hefesto/cmd/context.hpp"
#include "hefesto/diag/codes.hpp"
#include "hefesto/diag/format.hpp"
#include "hefesto/diag/sink.hpp"
#include "hefesto/digital/block/store/store.hpp"
#include "hefesto/digital/run/cli.hpp"
#include "hefesto/digital/run/session.hpp"
#include "hefesto/digital/export/cli.hpp"
#include "hefesto/digital/results/cli.hpp"
#include "hefesto/editor/editor_state.hpp"
#include "hefesto/gui/tk_model.hpp"
#include "hefesto/gui/wrapper.hpp"
#include "hefesto/lvs/cmd/console.hpp"
#include "hefesto/pdk/manager.hpp"
#include "hefesto/platform/file_system.hpp"
#include "hefesto/platform/services.hpp"
#include "hefesto/platform/session_log.hpp"
#include "hefesto/platform_net/http_fetcher.hpp"
#include "hefesto/platform_posix/executable.hpp"
#include "hefesto/platform_posix/file_host.hpp"
#include "hefesto/platform_posix/flow_process_host.hpp"
#include "hefesto/platform_posix/lock_service.hpp"
#include "hefesto/platform_posix/process_runner.hpp"
#include "hefesto/script/binding/tags.hpp"
#include "hefesto/script/binding/window_commands.hpp"
#include "hefesto/script/interp.hpp"
#include "hefesto/script/pdk/consent.hpp"
#include "hefesto/script/pdk/startup.hpp"
#include "hefesto/script/project.hpp"
#include "hefesto/tools/auxiliary.hpp"
#include "hefesto/ui/bindings.hpp"
#include "hefesto/ui/diag_codes.hpp"
#include "hefesto/version.hpp"
#include "hefesto/view/window.hpp"
#include "worker_host_posix.hpp"
#include "hefesto/view3d/client/face_log.hpp"
#include "interactive.hpp"
#include "collab_diff.hpp"
#include "collab_git_setup.hpp"
#include "collab_merge.hpp"
#include "mcp_command.hpp"
#include "plugin_mode.hpp"
#include "options.hpp"
#include "tcl_lines.hpp"
#include "hefesto/ops/cmd/cli.hpp"
#include "hefesto/ops/cmd/project.hpp"
#include "hefesto/ops/consent/consent.hpp"
#include "hefesto/platform_ops/crash_handler.hpp"

#include <unistd.h>

namespace hefesto::cli {

namespace {

namespace codes = diag::codes;
using platform::Path;

/// The Magic release this Hefesto build is compatible with (app-startup
/// "Tcl launcher options": --version names it).
constexpr std::string_view kMagicCompatVersion = "8.3.694";
/// Its source revision (`--commit` in --magic mode prints it, as Magic does).
constexpr std::string_view kMagicCompatCommit = "fc5daa9e2856b89a0a3056f296ded1fd4474e39e";

/// The installation root: CAD_ROOT when set and non-empty, else the install
/// root holding the running executable (M8-D10, approved 2026-11-23), so the
/// schematic system library is found without CAD_ROOT.
Path install_root(pdk::InstallHost& host) {
  platform::LocalFileSystem fs;
  return app::resolve_install_root(host.environment("CAD_ROOT"),
                                   app::install_root_for_executable(fs, platform_posix::executable_dir()));
}

void print_line(std::FILE* stream, std::string_view text) {
  std::fwrite(text.data(), 1, text.size(), stream);
  std::fputc('\n', stream);
  std::fflush(stream);
}

/// Prints each diagnostic to a stream as text or JSON lines.
class StreamSink final : public diag::DiagnosticSink {
 public:
  StreamSink(std::FILE* stream, diag::Format format) : stream_(stream), format_(format) {}

  void emit(const diag::Diagnostic& diagnostic) override {
    const auto text = diag::render(diagnostic, format_);
    if (!text) {
      return;
    }
    const std::scoped_lock lock{mutex_};
    print_line(stream_, *text);
  }

 private:
  std::FILE* stream_;
  diag::Format format_;
  std::mutex mutex_;
};

/// Reports each diagnostic through the dispatcher (its sinks and logger):
/// the 3D face log's mask generation errors (Q-MISC-89), raised outside a
/// command's own result.
class DispatcherSink final : public diag::DiagnosticSink {
 public:
  explicit DispatcherSink(cmd::Dispatcher& dispatcher) : dispatcher_(dispatcher) {}
  void emit(const diag::Diagnostic& diagnostic) override { dispatcher_.report(diagnostic); }

 private:
  cmd::Dispatcher& dispatcher_;
};

/// Counts the commands that failed and remembers the last error text that
/// was reported, so the CLI can fail the run on a quiet command failure
/// (Magic's convention: the script goes on) and print a Tcl error only when
/// the failing command has not reported it already.
class RunMonitor final : public diag::DiagnosticSink, public cmd::CommandObserver {
 public:
  void emit(const diag::Diagnostic& diagnostic) override {
    if (diagnostic.severity == diag::Severity::error) {
      const std::scoped_lock lock{mutex_};
      last_error_ = diagnostic.text;
    }
  }

  void on_command(const cmd::Invocation& /*invocation*/, const cmd::CommandResult& result) override {
    if (!result.ok()) {
      const std::scoped_lock lock{mutex_};
      ++failures_;
    }
  }

  [[nodiscard]] std::size_t failures() const {
    const std::scoped_lock lock{mutex_};
    return failures_;
  }

  /// True when `text` is the last error a command reported since forget().
  [[nodiscard]] bool reported(const std::string& text) const {
    const std::scoped_lock lock{mutex_};
    return last_error_ && *last_error_ == text;
  }

  void forget() {
    const std::scoped_lock lock{mutex_};
    last_error_.reset();
  }

 private:
  mutable std::mutex mutex_;
  std::size_t failures_ = 0;
  std::optional<std::string> last_error_;
};

/// A failure that is a Tcl error in Magic's interpreter: a raised usage error
/// or a dispatch failure (unknown or ambiguous command name).
bool raises_tcl_error(const cmd::CommandResult& result) {
  return result.raises || std::any_of(result.diagnostics.begin(), result.diagnostics.end(),
                                      [](const diag::Diagnostic& d) {
                                        return d.code == codes::kCmdDispatch || d.code == ui::codes::kAmbiguous;
                                      });
}

/// --diagnostics=magic: the console of `magic -dnull -noconsole` running a
/// golden reference script (tools/golden/README.md). Commands print nothing
/// themselves; the script's `puts` prints their Tcl results. As in Magic's
/// Tcl dispatcher (scripting-api "Command result and error conventions"), a
/// failed command's diagnostics are TxError text on stderr, except when the
/// command set an explicit result (`tech load`), which replaces its last
/// diagnostic, or raised a Tcl error, whose message becomes the result: that
/// diagnostic is then the Tcl result, not console text. Other diagnostics are
/// TxError (stderr) or, for informational ones, TxPrintf (stdout) text.
class MagicConsole final : public diag::DiagnosticSink, public cmd::CommandObserver {
 public:
  MagicConsole(std::FILE* out, std::FILE* err) : out_(out), err_(err) {}
  MagicConsole(const MagicConsole&) = delete;
  MagicConsole& operator=(const MagicConsole&) = delete;
  ~MagicConsole() override { flush(); }

  void emit(const diag::Diagnostic& diagnostic) override {
    if (!diag::shown_in(diagnostic, diag::Format::magic)) {
      return;  // a Hefesto-only diagnostic: Magic prints nothing
    }
    const std::scoped_lock lock{mutex_};
    flush_pending();
    if (diagnostic.severity == diag::Severity::error) {
      pending_ = diagnostic;  // may turn out to be a command's result
      has_pending_ = true;
      return;
    }
    const bool printf_like = diagnostic.severity == diag::Severity::info ||
                             diagnostic.severity == diag::Severity::debug ||
                             (netgen_stdout && netgen_stdout(diagnostic));
    std::FILE* stream = printf_like ? out_ : err_;
    const std::string text = channel(diag::format_magic(diagnostic));
    if (diagnostic.no_newline) {
      std::fwrite(text.data(), 1, text.size(), stream);  // the next output ends the line
      std::fflush(stream);
      return;
    }
    print_line(stream, text);
  }

  /// Set while a Tcl chunk runs: its commands have Tcl results even when
  /// their origin is `cli` (-c text, standard input).
  void set_in_tcl(bool on) noexcept { in_tcl_ = on; }

  /// --netgen (M9 R9): true for a warning the LVS console prints on stdout
  /// (lvs::console_stream); unset elsewhere.
  std::function<bool(const diag::Diagnostic&)> netgen_stdout;

  /// --netgen with netgen-compat ON (R14-LVS-6): the console channels'
  /// encoding (lvs::latin1_channel_text); unset elsewhere.
  std::function<std::string(std::string_view)> channel_encoding;

  /// `text` in the console channels' encoding.
  [[nodiscard]] std::string channel(std::string text) const {
    return channel_encoding ? channel_encoding(text) : text;
  }

  void on_command(const cmd::Invocation& invocation, const cmd::CommandResult& result) override {
    const std::scoped_lock lock{mutex_};
    if (!in_tcl_ && !invocation.source && invocation.origin != cmd::Origin::script) {
      flush_pending();  // commands of the startup sequence itself have no Tcl result
      return;
    }
    const bool is_result = !result.ok() && has_pending_ && !result.diagnostics.empty() &&
                           pending_ == result.diagnostics.back() && (raises_tcl_error(result) || !result.value.is_none());
    if (is_result) {
      has_pending_ = false;  // it is the command's Tcl result (or error), not TxError text
    }
    flush_pending();
  }

  void flush() {
    const std::scoped_lock lock{mutex_};
    flush_pending();
  }

 private:
  void flush_pending() {
    if (has_pending_) {
      const std::string text = channel(diag::format_magic(pending_));
      if (pending_.no_newline) {
        std::fwrite(text.data(), 1, text.size(), err_);  // the next output ends the line
        std::fflush(err_);
      } else {
        print_line(err_, text);
      }
      has_pending_ = false;
    }
  }

  std::FILE* out_;
  std::FILE* err_;
  bool in_tcl_ = false;
  // A plain member plus a flag, not std::optional: GCC 14 reports a bogus
  // -Wmaybe-uninitialized when an optional<Diagnostic> is assigned.
  diag::Diagnostic pending_;
  bool has_pending_ = false;
  std::mutex mutex_;
};

std::optional<std::string> read_stdin() {
  std::string text{std::istreambuf_iterator<char>{std::cin}, std::istreambuf_iterator<char>{}};
  if (std::cin.bad()) {
    return std::nullopt;
  }
  return text;
}

// The session state of one CLI run.
class Session {
 public:
  Session(const Options& options, std::FILE* out, std::FILE* err)
      : options_(options),
        out_(out),
        err_(err),
        services_(platform::PortableOptions{.storage_root = platform::default_storage_dir(), .pdk_roots = {}}),
        sink_(err, options.diagnostics),
        magic_console_(out, err) {
    log_warning_ = open_log();
    services_.set_process_runner(std::make_unique<platform_posix::PosixProcessRunner>());
    services_.set_worker_host(std::make_unique<cli::PosixWorkerHost>());
    // digital-flow-run: the user's LibreLane runs through the POSIX flow host (Q-DIGITAL-23).
    digital::run::flow_runtime().set_host(std::make_shared<platform_posix::PosixFlowProcessHost>());
    install_pdk_store();
    // cell-io-safety: POSIX locks and the crash-backup file host, before any command.
    editor_.locks = platform_posix::make_lock_service();
    editor_.cell_session.host = platform_posix::make_file_host();
    // hefesto-security "Consent before implicit script execution": batch mode
    // runs a PDK's scripts only for --trust-pdk (or a version the store trusts).
    editor_.script.pdk_trust.set_consent_host(&consent_);
    cmd::register_all_commands(
        registry_, pdk::CommandHosts{platform_net::http_fetcher_factory(install_host_->environment("GITHUB_TOKEN")), {}, {}});
    command_log_ = std::make_unique<cmd::CommandLog>(logger_);
    dispatcher_ = std::make_unique<cmd::Dispatcher>(registry_, services_.view(), project_, script_session_);
    dispatcher_->set_editor(&editor_);
    // The raw text channel of the commands (cmd::ScriptSession::write_stdout,
    // write_stderr): e.g. the driver-check report of a failed netlist run.
    script_session_.write_stdout = [this](std::string_view text) { write_raw(out_, text); };
    script_session_.write_stderr = [this](std::string_view text) { write_raw(err_, text); };
    // M9 R13 (SCHEM-SIM-08): the `xschem` command's console lines (xschem-
    // compat ON) also before any `schematic` command has set these.
    editor_.schem.script = &script_session_;
    editor_.schem.compat = &project_.compat;
    dispatcher_->set_typed_abbreviations(false);  // scripts and -c lines: exact Tcl names (Q-UI-41)
    dispatcher_->set_default_point(db::Point{100, 100});  // Magic's txCurrentPoint (Q-UI-43)
    ui::install_defaults(editor_);  // the tools and default key bindings (Magic's startup files)
    dispatcher_->add_observer(*command_log_);
    dispatcher_->add_observer(monitor_);
    if (options.netgen_mode) {
      magic_console_.netgen_stdout = [this](const diag::Diagnostic& d) {
        return lvs::console_stream(d, project_.compat.netgen_compat) == lvs::ConsoleStream::out;
      };
      magic_console_.channel_encoding = [this](std::string_view text) {
        return project_.compat.netgen_compat ? lvs::latin1_channel_text(text) : std::string{text};
      };
    }
    if (options.diagnostics == diag::Format::magic) {
      dispatcher_->add_sink(magic_console_);
      dispatcher_->add_observer(magic_console_);
    } else {
      dispatcher_->add_sink(sink_);
    }
    dispatcher_->add_sink(monitor_);
    // m10 task 12.4: HEFESTO_GL_CAPTURE names the 3D window's face log, as
    // the GL capture shim writes it for Magic (tools/golden/gl_capture/).
    if (const auto path = install_host_->environment("HEFESTO_GL_CAPTURE"); path && !path->empty()) {
      face_log_errors_ = std::make_unique<DispatcherSink>(*dispatcher_);
      face_log_ = std::make_unique<view3d::FaceLogDisplay>(services_.files(), *path, nullptr, face_log_errors_.get());
      editor_.view3d.display = face_log_.get();
    }
    // m13-operations design D2, D6: the crash record's ring of the last
    // diagnostic codes (codes and severities only).
    dispatcher_->add_sink(platform_ops::crash_code_sink());
  }

  Session(const Session&) = delete;
  Session& operator=(const Session&) = delete;
  // The interpreter's commands refer to the dispatcher, which is destroyed
  // before the editor: close the project's interpreter first.
  ~Session() { script::close_project_interpreter(editor_); }

  // M9 R13 (row R13-SCHEM-2): the `xschem` command's end of session (with
  // xschem-compat ON, xschem's exit-time lines for loaded results).
  void end_schematic_session() {
    if (editor_.schem.at_session_end) {
      editor_.schem.at_session_end();
    }
  }

  int run(const app::StartupOptions& startup) {
    log(diag::Severity::info, "session start hefesto-cli " + std::string{version()});
    if (log_warning_) {
      dispatcher_->report(*log_warning_);
    }
    if (startup.display_type) {
      const auto display = app::resolve_display(startup.display_type, false);
      wrapper_display_ = display.ok() && !display.value().headless;
    }
    start_plugins();  // m13-plugins design D4: plugins are initialized before the first document
    run_startup(startup);
    // m13-operations Q-TAPEOUT-126: operations settings outside the user layer are ignored.
    for (const auto& ignored : ops::consent::ignored_layer_values(editor_.settings)) {
      dispatcher_->report(ignored);
    }
    if (options_.netgen_mode) {
      print_netgen_banner();
      start_netgen_session();
    }
    if (options_.netlist) {
      const int netlist_status = run_netlist(*options_.netlist);
      log(diag::Severity::info, "session end exit=" + std::to_string(netlist_status));
      return netlist_status;
    }
    if (options_.shuttle) {
      // tapeout-shuttle-packages "Shuttle export command": 0, 1 or 2.
      DispatcherSink shuttle_sink{*dispatcher_};
      const auto load_cell = [this](std::string_view cell) {
        return dispatcher_->execute(cmd::Invocation{"load", {std::string{cell}}, cmd::Origin::cli, std::nullopt}).ok();
      };
      cmd::CommandContext shuttle_ctx(services_.view(), project_, script_session_, shuttle_sink, registry_, &editor_);
      const int shuttle_status = tapeout::shuttle::run_cli_shuttle(*options_.shuttle, editor_, shuttle_sink, load_cell,
                                                                   gds::command_subtree_loader(shuttle_ctx, editor_),
                                                                   &shuttle_ctx);
      log(diag::Severity::info, "session end exit=" + std::to_string(shuttle_status));
      return shuttle_status;
    }
    if (options_.signoff) {
      // tapeout-signoff-checklist "Sign-off command and headless mode": 0, 1, 2 or 3.
      DispatcherSink signoff_sink{*dispatcher_};
      std::ostringstream signoff_out;
      const int signoff_status = run_signoff_mode(*options_.signoff, services_.view(), project_.compat.magic_compat,
                                                  klayout_settings(options_.settings), signoff_sink, signoff_out, &editor_);
      std::fputs(signoff_out.str().c_str(), out_);
      log(diag::Severity::info, "session end exit=" + std::to_string(signoff_status));
      return signoff_status;
    }
    install_cli_signoff_host(klayout_settings(options_.settings));  // `signoff run` in scripts
    if (options_.density || options_.fill) {
      // tapeout-fill-and-density "Fill and density commands": 0, 10 or 1.
      const int fill_status = run_fill_density();
      log(diag::Severity::info, "session end exit=" + std::to_string(fill_status));
      return fill_status;
    }
    if (options_.block_import) {
      // digital-flow-block-import "Block commands": 0 imported, 1 refused.
      DispatcherSink block_sink{*dispatcher_};
      const int block_status = digital::run_cli_block_import(*options_.block_import, editor_, block_sink);
      log(diag::Severity::info, "session end exit=" + std::to_string(block_status));
      return block_status;
    }
    if (const auto digital_status = run_digital_mode()) {
      log(diag::Severity::info, "session end exit=" + std::to_string(*digital_status));
      return *digital_status;
    }
    const bool ok = script_session_.quit_requested || run_sources();
    end_schematic_session();
    magic_console_.flush();
    cell::end_crash_session(editor_, services_.files());  // normal exit: drop this session's backup and lock
    // `quit N` sets the status (app-startup "quit command and exit
    // status"); a plain `quit` keeps the failure status of earlier commands.
    // A headless `lvs` sets 1 (no match) or 2 (input error) (lvs-command
    // "Headless LVS").
    const auto lvs_status = editor_.lvs.headless_status;
    const int fallback = lvs_status && *lvs_status != 0 ? *lvs_status : (ok ? kExitOk : kExitFailure);
    // An explicit `quit <n>` is used as given, 0 included (Q-SCHEM-71).
    const int status =
        script_session_.exit_status_given || script_session_.exit_status != 0 ? script_session_.exit_status : fallback;
    log(diag::Severity::info, "session end exit=" + std::to_string(status));
    return status;
  }

 private:
  // The headless digital-flow modes; nullopt when none was asked for.
  std::optional<int> run_digital_mode() {
    if (options_.flow_run) {
      // digital-flow-run "Flow commands": 0 succeeded, 10 failed or completed with errors, 1 other errors.
      DispatcherSink flow_sink{*dispatcher_};
      return digital::run::run_cli_flow_run(*options_.flow_run, editor_, services_.files(), services_.clock(),
                                            flow_sink);
    }
    if (options_.flow_results) {
      // digital-flow-results: 0 read, 1 not a readable run directory.
      DispatcherSink results_sink{*dispatcher_};
      std::ostringstream text;
      const int status = digital::run_cli_flow_results(*options_.flow_results, services_.files(), text, results_sink);
      write_raw(out_, text.str());
      return status;
    }
    if (options_.macro_export) {
      // digital-flow-mixed-signal "Export for top-level digital flows": 0 written, 1 refused.
      return digital::run_cli_macro_export(*options_.macro_export, editor_, *dispatcher_);
    }
    return std::nullopt;
  }

  // --netgen (M9 R9): the LVS console's banner (lvs::console_banner) in the
  // session's netgen-compat mode, with the session's start time as the
  // build date netgen prints.
  void print_netgen_banner() {
    const std::time_t now = std::time(nullptr);
    std::tm utc{};
    gmtime_r(&now, &utc);
    char date[64] = {};
    static_cast<void>(std::strftime(date, sizeof date, "%a %b %d %H:%M:%S UTC %Y", &utc));
    for (const auto& line : lvs::console_banner(project_.compat.netgen_compat, date, version())) {
      print_line(out_, line);
    }
  }

  // --netgen (M9 R10): the console keeps netgen's session database
  // (lvs::Session::console). With netgen-compat ON, Magic's `reset` is not
  // a command of netgen's shell (its scripts get `invalid command name
  // "reset"`, NG-HIER-04; proposed row R10-LVS-5).
  void start_netgen_session() {
    editor_.lvs.console = true;
    if (project_.compat.netgen_compat && editor_.script.interp != nullptr &&
        editor_.script.interp->has_command("reset")) {
      static_cast<void>(editor_.script.interp->evaluate("rename reset {}", cmd::Origin::internal));
    }
    import_netgen_commands();
  }

  // --netgen (M9 R11): netgen's commands at the console's top level
  // (lvs-command "netgen command namespace", D-34): each as
  // `::netgen::<name>` and, except `format` and `global` (which Tcl's
  // builtins keep qualified), unqualified in place of Magic's.
  void import_netgen_commands() {
    script::Interpreter* interp = editor_.script.interp.get();
    if (interp == nullptr) {
      return;
    }
    const auto qualified = lvs::qualified_only_commands();
    for (const auto& name : lvs::console_command_names()) {
      auto command = [this, name](const cmd::Invocation& invocation) {
        lvs::ConsoleEnvironment environment{editor_.lvs, services_.files(), project_.compat.netgen_compat,
                                            console_sink()};
        return lvs::run_console_command(environment, name, invocation.args);
      };
      interp->define_command("::netgen::" + name, command);
      if (std::find(qualified.begin(), qualified.end(), name) == qualified.end()) {
        interp->define_command("::" + name, command);
      }
    }
  }

  // hefesto-files-and-pdks: the session's PdkStore resolves through the PDK
  // manager's installs (pinned, enabled, <root>/<name>, PDKPATH) under the root
  // of --pdk-root, PDK_ROOT or ~/.ciel. Before the dispatcher takes its view.
  void install_pdk_store() {
    // hefesto-licensing D-13: in-process HTTPS (URLSession on macOS, libcurl on Linux).
    platform_net::HttpFetcherOptions fetch;
    fetch.github_token = install_host_->environment("GITHUB_TOKEN");
    pdk_fetcher_ = platform_net::make_http_fetcher(std::move(fetch));
    pdk_manager_ = std::make_unique<pdk::PdkManager>(services_.files(), *install_host_, *pdk_fetcher_,
                                                     pdk::Catalog::builtin());
    pdk_manager_->set_root(pdk_manager_->resolve_root(options_.pdk_root));
    services_.set_pdk_store(pdk::make_managed_pdk_store(*pdk_manager_, *install_host_));
  }

  // The sink of this session's diagnostic format.
  diag::DiagnosticSink& console_sink() {
    if (options_.diagnostics == diag::Format::magic) {
      return magic_console_;
    }
    return sink_;
  }

  // Installs the rotating session log; a warning when it cannot be opened.
  std::optional<diag::Diagnostic> open_log() {
    if (options_.no_log) {
      return std::nullopt;
    }
    const Path dir = options_.log_dir.value_or(platform::default_storage_dir() / "logs");
    platform::SessionLog log = platform::install_session_log(services_, dir, "hefesto-cli", codes::kCliLog);
    logger_ = log.logger;
    return log.warning;
  }

  void log(diag::Severity level, const std::string& message) {
    if (logger_ != nullptr) {
      logger_->write(level, message);
    }
  }

  // app-startup: settings layers, startup files, technology, file arguments.
  void run_startup(const app::StartupOptions& startup) {
    if (startup.technology) {
      log(diag::Severity::info, "tech " + *startup.technology);
    }
    // --netgen: netgen's shell prints no Magic startup lines (M9 R9).
    diag::NullSink quiet;
    diag::DiagnosticSink& sink = options_.netgen_mode ? static_cast<diag::DiagnosticSink&>(quiet) : console_sink();
    const auto result = app::run_startup(*dispatcher_, project_, services_.files(), startup, environment(), sink);
    if (!result) {
      dispatcher_->report(result.error());
    } else if (result.value().project) {
      open_blocks(sink);
    }
  }

  // digital-flow-block-import "Block discovery and loading" (Q-DIGITAL-12):
  // the opened project's block manifests are indexed when it opens, so
  // `block` commands and cell lookups use <project>/blocks, not the working
  // directory's.
  // m13-plugins design D4: the plugin runtime runs plugin commands through
  // this session's dispatcher; plugin file writes stay in the project folder.
  void start_plugins() {
    std::error_code ec;
    const std::filesystem::path folder = options_.project ? *options_.project : std::filesystem::current_path(ec);
    plugins_.start(*dispatcher_, folder);
  }

  void open_blocks(diag::DiagnosticSink& sink) {
    std::error_code ec;
    const std::filesystem::path folder = options_.project ? *options_.project : std::filesystem::current_path(ec);
    for (const diag::Diagnostic& d : digital::open_project_blocks(editor_, folder, &services_.files())) {
      sink.emit(d);
    }
  }

  // The CLI's console in the project's interpreter: `puts` to stdout and
  // stderr writes to this session's streams (in order with the diagnostics);
  // other channels go to Tcl's own `puts`, kept as ::hefesto::tcl_puts.
  // The globals the `magic` launcher's Tcl shell starts with (`argv`,
  // `argc`, and `batch_mode` under `-dnull -noconsole`).
  void set_launcher_variables(script::Interpreter& interp) const {
    const tools::LauncherVariables vars = tools::launcher_variables(options_.magic_args);
    cmd::Value::List words(vars.argv.begin(), vars.argv.end());
    static_cast<void>(interp.set_var("::argc", cmd::Value{static_cast<std::int64_t>(words.size())}));
    static_cast<void>(interp.set_var("::argv", cmd::Value{std::move(words)}));
    if (vars.batch_mode) {
      static_cast<void>(interp.set_var("::batch_mode", cmd::Value{"true"}));
    }
  }

  void install_console(script::Interpreter& interp) {
    const auto renamed = interp.evaluate("namespace eval ::hefesto {}; rename ::puts ::hefesto::tcl_puts");
    if (!renamed.ok()) {
      return;  // keep Tcl's own puts
    }
    interp.define_command("::puts", [this, &interp](const cmd::Invocation& inv) { return console_puts(interp, inv); });
  }

  // Raw command text on `stream`, after the running command's messages so
  // far and a pending TxError line, as `puts` writes.
  void write_raw(std::FILE* stream, std::string_view text) {
    dispatcher_->flush_running();
    magic_console_.flush();
    const std::string encoded = magic_console_.channel(std::string{text});
    std::fwrite(encoded.data(), 1, encoded.size(), stream);
    std::fflush(stream);
  }

  // `puts ?-nonewline? ?channelId? string` (Tcl's argument rules).
  cmd::CommandResult console_puts(script::Interpreter& interp, const cmd::Invocation& inv) {
    const auto& a = inv.args;
    const bool nonewline = (a.size() == 2 || a.size() == 3) && a.front() == "-nonewline";
    const std::size_t first = nonewline ? 1 : 0;
    if (a.size() - first == 0 || a.size() - first > 2) {
      return cmd::CommandResult::failure(
          diag::make("SCRIPT-TCL-001", R"(wrong # args: should be "puts ?-nonewline? ?channelId? string")"));
    }
    const std::string channel = a.size() - first == 2 ? a[first] : "stdout";
    if (channel != "stdout" && channel != "stderr") {
      std::string script = "::hefesto::tcl_puts";
      for (const auto& word : a) {
        script += ' ';
        script += script::quote_list_element(word);
      }
      return interp.evaluate(script);
    }
    const std::string text = magic_console_.channel(a.back());
    std::FILE* stream = channel == "stdout" ? out_ : err_;
    dispatcher_->flush_running();  // the running command's messages so far come first
    magic_console_.flush();        // a pending TxError line comes first
    std::fwrite(text.data(), 1, text.size(), stream);
    if (!nonewline) {
      std::fputc('\n', stream);
    }
    std::fflush(stream);
    return cmd::CommandResult::success();
  }

  app::StartupEnvironment environment() {
    app::StartupEnvironment env;
    env.host = install_host_.get();
    env.install_root = install_root(*install_host_);
    env.home = install_host_->home_directory();
    std::error_code ec;
    env.working_directory = std::filesystem::current_path(ec);
    env.grant_working_directory = true;  // a batch run's files live in its working directory (S-11 limits it)
    env.display_available = false;       // NULL graphics unless -d names a display
    env.script_limits.time_limit = std::chrono::seconds{options_.script_time_limit};  // S-14
    env.project_folder = options_.project;  // else app::run_startup opens the working directory's project
    env.pdk_root = options_.pdk_root;
    env.user_preferences = platform::default_storage_dir() / "preferences.json";
    env.recent_projects = platform::default_storage_dir() / "recent-projects.json";
    env.configure_interpreter = [this](script::Interpreter& interp) {
      install_console(interp);
      if (options_.magic_mode) {
        set_launcher_variables(interp);
        // Magic's Tcl build has no readline `history` (CmdHistory needs
        // USE_READLINE): `history` is Tcl's own, as in `magic -dnull`.
        static_cast<void>(interp.evaluate("catch {rename ::magic::history {}}"));
      }
      if (wrapper_display_) {
        install_wrapper(interp);
      }
      if (options_.netgen_mode) {
        // netgen's shell: `exit ?n?` ends the run with status n (`quit n`).
        interp.define_command("::exit", [&interp](const cmd::Invocation& inv) {
          std::string script = "::quit";
          for (const auto& word : inv.args) {
            script += ' ';
            script += script::quote_list_element(word);
          }
          return interp.evaluate(script + " -noprompt");
        });
      }
    };
    env.open_wrapper = [this] { open_wrapper(); };
    return env;
  }

  // Wrapper mode (`--magic -d X11`, m4-scripting design D16: GUI cases replay
  // through hefesto-cli). Before the startup files, as magic.tcl.in sources
  // wrapper.tcl before `magic::startup`: the headless widget model, the
  // wrapper's tags and its commands in the global namespace.
  void install_wrapper(script::Interpreter& interp) {
    cmd::CommandResult ready = gui::install_tk_model(interp);
    if (ready.ok()) {
      interp.define_command("::hefesto::tk::window_command", [this](const cmd::Invocation& inv) {
        return script::register_window_commands(*editor_.script.interp, *dispatcher_, inv.args);
      });
      interp.define_command("::hefesto::tk::params_model", [this](const cmd::Invocation&) {
        const auto& dialog = editor_.script.gencell.dialog;
        return cmd::CommandResult::success(cmd::Value{gui::params_dialog_words(dialog ? &*dialog : nullptr)});
      });
      ready = gui::import_wrapper_commands(interp);
      file_picker_ = std::make_unique<gui::TkFilePicker>(editor_);
      editor_.file_picker = file_picker_.get();
    }
    for (const auto& diagnostic : ready.diagnostics) {
      dispatcher_->report(diagnostic);
    }
  }

  // Then, once the startup window is open, it becomes `.layout1`, as
  // magic.tcl.in runs `magic::openwrapper` with no window open.
  void open_wrapper() {
    script::Interpreter* interp = editor_.script.interp.get();
    if (interp == nullptr || !gui::has_tk_model(*interp)) {
      return;
    }
    // openwrapper's first window (wrapper.tcl:1061-1065): Tk draws the chrome.
    for (const char* chrome : {"windowcaption", "windowscrollbars", "windowborder"}) {
      (void)dispatcher_->execute(cmd::Invocation{chrome, {"off"}, cmd::Origin::cli, std::nullopt});
    }
    // Magic turns the chrome off before openwrapper creates that window, so
    // the startup window (already open here) takes the new defaults: its
    // screen area is the whole frame, 512 x 484 in kNullScreen (Q-MISC-114).
    if (const view::LayoutWindow* first = editor_.windows.current(); first != nullptr && editor_.windows.size() == 1) {
      editor_.windows.apply_chrome(first->id(), editor_.windows.chrome_defaults());
    }
    cmd::CommandContext ctx(services_.view(), project_, script_session_, console_sink(), registry_, &editor_);
    const cmd::CommandResult adopted = gui::adopt_wrapper(ctx, ".layout1");
    for (const auto& diagnostic : adopted.diagnostics) {
      dispatcher_->report(diagnostic);
    }
  }

  // One source of Tcl input and how the CLI runs it.
  struct TclSource {
    std::string name;        // "-c", the file name or "-" (error locations)
    bool echo;               // print each chunk's non-empty result (a console)
    bool keep_going;         // a Tcl error does not stop the source (tclsh's loop)
    bool count_failures;     // a quiet command failure fails the run
    /// `cli` for text the user typed (-c, standard input), `script` for a
    /// script file: a file's engine commands see only the sandbox's granted
    /// roots and never run a process (security findings S-01, S-02).
    cmd::Origin origin = cmd::Origin::script;
  };

  // How each source runs: `-c` text and script files print each command's
  // result and stop at a Tcl error, like `source` (a quiet command failure
  // still fails the run, Hefesto's CLI status convention); in --magic mode
  // standard input is Magic's console without a terminal (tclsh's
  // non-interactive loop: an error prints its message and the next command
  // runs, nothing else is echoed, the status comes from `quit`).
  [[nodiscard]] TclSource tcl_source(const ScriptSource& source) const {
    using Kind = ScriptSource::Kind;
    const cmd::Origin origin = source.kind == Kind::file ? cmd::Origin::script : cmd::Origin::cli;
    if (source.kind == Kind::inline_text) {
      return {"-c", true, false, true, origin};
    }
    if (options_.netgen_mode) {
      return {source.value, false, false, false, origin};  // `netgen -batch source <file>`
    }
    if (options_.magic_mode) {
      return {source.value, false, true, false, origin};
    }
    return {source.value, true, false, true, origin};
  }

  cmd::CommandResult schematic(std::vector<std::string> args) {
    return dispatcher_->execute({"schematic", std::move(args), cmd::Origin::script, std::nullopt});
  }

  // `--netlist` (schematic-command "Headless use"): `schematic pdk`, `open`
  // and `netlist`; 10 when the netlist run fails (SCHEM-CMD-005), 1 for any
  // other error. The commands' diagnostics go to stderr like a script's.
  int run_netlist(const NetlistRequest& request) {
    if (request.pdk && !schematic({"pdk", *request.pdk}).ok()) {
      return kExitFailure;
    }
    if (!schematic({"open", request.schematic}).ok()) {
      return kExitFailure;
    }
    std::vector<std::string> args{"netlist"};
    if (request.output) {
      args.push_back(*request.output);
    }
    if (request.lvs) {
      args.insert(args.end(), {"-lvs", "-lvsignore"});
    }
    const cmd::CommandResult result = schematic(std::move(args));
    if (result.ok()) {
      if (!request.output) {
        std::fputs(result.value.to_string().c_str(), out_);
      }
      return kExitOk;
    }
    const bool netlist_failed = !result.diagnostics.empty() && result.diagnostics.back().code == "SCHEM-CMD-005";
    return netlist_failed ? kExitNetlistFailed : kExitFailure;
  }

  // `--density` and `--fill`: `density check <layout>` or `fillgen run
  // <layout>` (each reads the layout itself); 0, 10 (a rule fails, a window
  // stays below its minimum) or 1 (tapeout::fill::cli_status).
  int run_fill_density() {
    std::vector<std::string> words = options_.density ? tapeout::fill::cli_density_words(*options_.density)
                                                      : tapeout::fill::cli_fill_words(*options_.fill);
    const std::string name = words.front();
    words.erase(words.begin());
    return tapeout::fill::cli_status(dispatcher_->execute({name, std::move(words), cmd::Origin::script, std::nullopt}));
  }

  // Runs every source in order; stops at an aborted script or `quit`.
  // In --magic mode without -c or scripts, commands come from standard input.
  // With --interactive (or --magic on a terminal), the prompt follows.
  bool run_sources() {
    std::vector<ScriptSource> sources = options_.sources;
    const bool interactive = options_.interactive || (options_.magic_mode && sources.empty() && ::isatty(0) == 1);
    if (options_.magic_mode && sources.empty() && !interactive) {
      sources.push_back({ScriptSource::Kind::standard_input, "-"});
    }
    bool ok = true;
    for (const auto& source : sources) {
      const auto run = run_source(source);
      ok = ok && run.ok();
      if (run.aborted || run.quit) {
        return ok;
      }
    }
    if (interactive) {
      ok = run_prompt() && ok;
    }
    return ok;
  }

  // The interactive prompt: each complete command is evaluated as typed at
  // a console (its result printed, an error reported, the next one read).
  // The background checker runs only here, never in batch mode (m3-drc
  // design D8).
  bool run_prompt() {
    const TclSource console{"-", true, true, true};
    const std::size_t failures = monitor_.failures();
    const InteractiveRun run = run_interactive(*dispatcher_, editor_, 0, out_, true, [&](const TclChunk& chunk) {
      SourceRun ignored;
      return evaluate_chunk(*editor_.script.interp, chunk, console, ignored);
    });
    return run.ok && monitor_.failures() == failures;
  }

  // The result of running one source.
  struct SourceRun {
    std::size_t failures = 0;  // Tcl errors, plus quiet command failures where they count
    bool aborted = false;      // stopped by a Tcl error or an unreadable source
    bool quit = false;         // stopped by `quit`

    [[nodiscard]] bool ok() const noexcept { return failures == 0 && !aborted; }
  };

  SourceRun run_source(const ScriptSource& source) {
    const auto text =
        source.kind == ScriptSource::Kind::inline_text ? std::optional<std::string>{source.value} : load_source(source);
    if (!text) {
      return SourceRun{0, true, false};
    }
    return run_tcl(*editor_.script.interp, *text, tcl_source(source));
  }

  // Evaluates `text` one complete command at a time (see TclSource).
  SourceRun run_tcl(script::Interpreter& interp, std::string_view text, const TclSource& source) {
    const std::size_t failures = monitor_.failures();
    SourceRun run;
    ChunkReader reader{interp, text};
    while (!script_session_.quit_requested) {
      const auto chunk = reader.next();
      if (!chunk) {
        break;
      }
      if (!evaluate_chunk(interp, *chunk, source, run) && !source.keep_going) {
        run.aborted = true;
        break;
      }
    }
    if (source.count_failures) {
      run.failures += monitor_.failures() - failures;
    }
    run.quit = script_session_.quit_requested;
    return run;
  }

  // Evaluates one chunk; prints its result or reports its Tcl error. False
  // on a Tcl error (`quit` unwinds the evaluation: not an error).
  bool evaluate_chunk(script::Interpreter& interp, const TclChunk& chunk, const TclSource& source, SourceRun& run) {
    monitor_.forget();
    magic_console_.set_in_tcl(true);
    const auto result = interp.evaluate(chunk.text, source.origin);
    magic_console_.set_in_tcl(false);
    if (script_session_.quit_requested) {
      return true;
    }
    if (result.ok()) {
      print_result(result.value, source.echo);
      return true;
    }
    ++run.failures;
    report_tcl_error(result, located_error(result, source.name, chunk.line));
    return false;
  }

  void print_result(const cmd::Value& value, bool echo) {
    if (!echo || value.is_none()) {
      return;
    }
    const std::string text = value.to_string();
    if (!text.empty()) {
      magic_console_.flush();
      print_line(out_, text);
    }
  }

  // A Tcl error: tclsh prints its message (the Magic console, nothing
  // else); the other formats report it as a located diagnostic unless the
  // failing command reported the same error already, then the sandbox's
  // diagnostics of the evaluation.
  void report_tcl_error(const cmd::CommandResult& result, const diag::Diagnostic& error) {
    if (options_.diagnostics == diag::Format::magic) {
      magic_console_.flush();
      print_line(err_, error.text);
      return;
    }
    if (!monitor_.reported(error.text)) {
      dispatcher_->report(error);
    }
    for (std::size_t i = 1; i < result.diagnostics.size(); ++i) {
      dispatcher_->report(result.diagnostics[i]);
    }
  }

  std::optional<std::string> load_source(const ScriptSource& source) {
    if (source.kind == ScriptSource::Kind::standard_input) {
      auto text = read_stdin();
      if (!text) {
        dispatcher_->report(diag::make(codes::kCliScript, "cannot read script from standard input"));
      }
      return text;
    }
    auto text = services_.files().read(source.value);
    if (!text) {
      dispatcher_->report(diag::make(codes::kCliScript, "cannot read script: " + text.error().text));
      return std::nullopt;
    }
    return std::move(text).value();
  }

  const Options& options_;
  std::FILE* out_;
  std::FILE* err_;
  platform::PortableServices services_;
  platform::Logger* logger_ = nullptr;
  std::optional<diag::Diagnostic> log_warning_;
  settings::ProjectSettings project_;
  cmd::ScriptSession script_session_{project_};
  cmd::CommandRegistry registry_;
  script::BatchConsentHost consent_{options_.trust_pdk};  // the editor's trust store points at it
  editor::EditorState editor_;
  std::unique_ptr<pdk::InstallHost> install_host_ = pdk::make_local_install_host();
  std::unique_ptr<pdk::Fetcher> pdk_fetcher_;
  std::unique_ptr<pdk::PdkManager> pdk_manager_;  // outlives every use of the store (the dispatcher dies first)
  StreamSink sink_;
  std::unique_ptr<cmd::CommandLog> command_log_;
  RunMonitor monitor_;
  MagicConsole magic_console_;
  std::unique_ptr<cmd::Dispatcher> dispatcher_;
  bool wrapper_display_ = false;  // -d names a display other than NULL (wrapper mode)
  std::unique_ptr<platform::FilePicker> file_picker_;  // wrapper mode: Tk's file dialogs
  std::unique_ptr<DispatcherSink> face_log_errors_;    // the face log's builds report through the dispatcher
  std::unique_ptr<view3d::FaceLogDisplay> face_log_;   // HEFESTO_GL_CAPTURE: the 3D window's face log
  // m13-plugins task 6.6: the session's plugin set (after the dispatcher, so
  // plugin commands leave the registry before it is destroyed). Plugin tasks
  // run on the runtime's own pool, not the session's shared one, which LVS
  // and the 3D view use: a plugin may keep 64 tasks running.
  PluginSession plugins_{options_.plugins, services_.files(), registry_, console_sink()};
};

int report_usage_error(const std::string& text, std::FILE* err) {
  print_line(err, diag::format_text(diag::make(codes::kCliUsage, text)));
  print_line(err, "try 'hefesto-cli --help'");
  return kExitUsage;
}

// --help, --version, --diagnostic-codes; nullopt when none was given.
std::optional<int> run_informational(const Options& options, std::FILE* out) {
  if (options.show_help) {
    std::fputs(usage_text().c_str(), out);
    return kExitOk;
  }
  if (options.show_version) {
    print_line(out, "hefesto-cli " + std::string{version()} + " (Magic " + std::string{kMagicCompatVersion} +
                        " compatible)");
    return kExitOk;
  }
  if (options.show_codes) {
    std::fputs(diag::render_code_table_markdown(options.codes_area).c_str(), out);
    return kExitOk;
  }
  return std::nullopt;
}

// --strip-reflibs <dir> (scripting-auxiliary-tools "Reference-library
// stripper"): strips every `.mag` file of the directory, printing Magic's
// error text for each file it cannot rewrite.
int run_strip_reflibs(const Options& options, std::FILE* out, std::FILE* err) {
  platform::LocalFileSystem files;
  const auto problems = tools::strip_reflibs(files, *options.strip_reflibs);
  for (const auto& d : problems) {
    // Magic's script prints its error on stdout (strip_reflibs.tcl:23).
    if (options.diagnostics == diag::Format::magic) {
      print_line(out, diag::format_magic(d));
    } else if (const auto text = diag::render(d, options.diagnostics)) {
      print_line(err, *text);
    }
  }
  return problems.empty() ? kExitOk : kExitFailure;
}

// --magic mode: Magic's command line as its script host classifies it
// (scripting-pdk-integration "Command-line options in the script host";
// magic.tcl.in's argument loop, with Q-SCRIPT-37's spellings): `--version`,
// `--commit` and `--prefix` print and exit 0, `-r`/`-re`/`-recover` (and
// `-rcover`) request recovery, `-now...` is dropped, and the rest goes to
// the engine's option parser in order (an option missing its argument
// passes the empty string, as `lindex` does).
script::ScriptHostCommandLine script_host_line(const Options& options) {
  const auto cad_root = install_root(*pdk::make_local_install_host());
  const script::ScriptHostInfo info{std::string{kMagicCompatVersion}, std::string{kMagicCompatCommit},
                                    cad_root.string()};
  return script::classify_command_line(options.magic_args, info);
}

// The startup options: Magic's command line in --magic mode (`host`, the
// script host's classification), else -T and the layout files. A Magic
// option or display error prints Magic's text and fails with status 1
// (app-startup "Command-line options").
std::optional<app::StartupOptions> startup_options(const Options& options, const script::ScriptHostCommandLine& host,
                                                   std::FILE* err) {
  app::StartupOptions startup;
  if (options.magic_mode) {
    const std::vector<std::string_view> words(host.engine_args.begin(), host.engine_args.end());
    auto parsed = app::parse_startup_options(words);
    auto display = parsed ? app::resolve_display(parsed.value().display_type, false)
                          : diag::Outcome<app::DisplayChoice>{parsed.error()};
    if (!display) {
      print_line(err, display.error().text);
      return std::nullopt;
    }
    startup = std::move(parsed).value();
    startup.recover = startup.recover || host.recover;
  } else {
    startup.technology = options.tech;
    for (const auto& file : options.files) {
      startup.files.push_back(app::classify_file_argument(file));
    }
  }
  startup.session_settings.insert(startup.session_settings.end(), options.settings.begin(), options.settings.end());
  return startup;
}

// The operations flags (m13-operations design D3): each hands its
// arguments to one function in hefesto/ops/cmd/ and exits with its status;
// nullopt when none was given.
std::optional<int> run_ops_flags(const Options& options, std::FILE* out, std::FILE* err) {
  StreamSink sink{err, options.diagnostics};
  const ops::cmd::CliIo io{[out](std::string_view line) { print_line(out, line); }, sink};
  if (options.new_project) {
    return ops::cmd::run_new_project_cli(*options.new_project, io);
  }
  if (options.crash_reports) {
    return ops::cmd::run_crash_reports_cli(*options.crash_reports, io);
  }
  if (options.telemetry) {
    return ops::cmd::run_telemetry_cli(*options.telemetry, io);
  }
  if (options.check_system) {
    return ops::cmd::run_check_system_cli(io);
  }
  if (options.check_updates) {
    return ops::cmd::run_check_updates_cli(*options.check_updates, io);
  }
  return std::nullopt;
}

}  // namespace

int run(std::span<const std::string_view> args, std::FILE* out, std::FILE* err) {
  if (is_mcp_command(args)) {
    return run_mcp(args.subspan(1), err);  // agent-mcp-server hook H3: `hefesto-cli mcp ...`
  }
  if (is_diff_command(args)) {
    return run_diff(args.subspan(1), out, err);  // m10-diff-collab task 4.8: `hefesto-cli diff ...`
  }
  if (is_merge_command(args)) {
    return run_merge(args.subspan(1), out, err);  // m10-diff-collab task 5.6: `hefesto-cli merge ...`
  }
  if (is_git_command(args)) {
    return run_git(args.subspan(1), out, err);  // m10-diff-collab task 5.8: `hefesto-cli git setup`
  }
  if (is_plugin_argv(args)) {
    return run_plugin_argv(args.subspan(1), out, err);  // m13-plugins task 6.7: `hefesto-cli plugin ...`
  }
  const ParsedArgs parsed = parse_args(args);
  if (parsed.error) {
    return report_usage_error(*parsed.error, err);
  }
  if (const auto status = run_informational(parsed.options, out)) {
    return *status;
  }
  if (parsed.options.strip_reflibs) {
    return run_strip_reflibs(parsed.options, out, err);
  }
  if (const auto status = run_ops_flags(parsed.options, out, err)) {
    return *status;
  }
  const script::ScriptHostCommandLine host =
      parsed.options.magic_mode ? script_host_line(parsed.options) : script::ScriptHostCommandLine{};
  if (host.print_and_exit) {
    print_line(out, *host.print_and_exit);
    return kExitOk;
  }
  const auto startup = startup_options(parsed.options, host, err);
  if (!startup) {
    return kExitFailure;
  }
  Session session{parsed.options, out, err};
  return session.run(*startup);
}

}  // namespace hefesto::cli
