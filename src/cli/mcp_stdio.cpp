// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The headless MCP server of `hefesto-cli mcp` (agent-mcp-server "Headless
// stdio server"; design D13).

#include "mcp_stdio.hpp"

#include <atomic>
#include <cerrno>
#include <chrono>
#include <csignal>
#include <cstdio>
#include <memory>
#include <mutex>
#include <random>
#include <system_error>
#include <thread>
#include <utility>
#include <vector>

#include <fcntl.h>
#include <poll.h>
#include <unistd.h>

#include "app.hpp"
#include "hefesto/app/project_file.hpp"
#include "hefesto/app/settings_layers.hpp"
#include "hefesto/app/startup.hpp"
#include "hefesto/cell/crash.hpp"
#include "hefesto/cmd/all_commands.hpp"
#include "hefesto/cmd/dispatcher.hpp"
#include "hefesto/diag/codes.hpp"
#include "hefesto/diag/format.hpp"
#include "hefesto/diag/sink.hpp"
#include "hefesto/editor/editor_state.hpp"
#include "hefesto/mcp/codes.hpp"
#include "hefesto/mcp/resources/catalogue.hpp"
#include "hefesto/mcp/safety/audit_log.hpp"
#include "hefesto/mcp/safety/paths.hpp"
#include "hefesto/mcp/safety/provenance.hpp"
#include "hefesto/mcp/scratch/redirecting_file_system.hpp"
#include "hefesto/mcp/server/call_queue.hpp"
#include "hefesto/mcp/server/server.hpp"
#include "hefesto/mcp/tools/builtin.hpp"
#include "hefesto/mcp/tools/registry.hpp"
#include "hefesto/pdk/commands.hpp"
#include "hefesto/pdk/manager.hpp"
#include "hefesto/platform/file_system.hpp"
#include "hefesto/platform/services.hpp"
#include "hefesto/platform/session_log.hpp"
#include "hefesto/platform_posix/executable.hpp"
#include "hefesto/platform_posix/file_host.hpp"
#include "hefesto/platform_posix/lock_service.hpp"
#include "hefesto/platform_posix/process_runner.hpp"
#include "hefesto/script/interp.hpp"
#include "hefesto/script/pdk/consent.hpp"
#include "hefesto/script/project.hpp"
#include "hefesto/ui/bindings.hpp"
#include "worker_host_posix.hpp"

namespace hefesto::cli {

namespace {

namespace safety = mcp::safety;
using platform::Path;

// ---- the stdio transport -------------------------------------------------

// The transport a SIGTERM/SIGINT closes (one server per process), and the
// number of stop handlers running: ~SignalScope waits for it to drop to zero,
// so a handler that started before the scope ended has finished writing to
// the transport's wake pipe before the transport is destroyed (thread
// sanitizer: the handler may run on another thread than the server's).
std::atomic<StdioTransport*> g_signal_transport{nullptr};
std::atomic<int> g_handlers_running{0};
static_assert(std::atomic<int>::is_always_lock_free, "used from a signal handler");

extern "C" void on_stop_signal(int /*signal*/) {
  g_handlers_running.fetch_add(1);
  if (StdioTransport* transport = g_signal_transport.load()) {
    transport->close_input();
  }
  g_handlers_running.fetch_sub(1);
}

// Installs the stop handlers for the scope of one server run.
class SignalScope {
 public:
  SignalScope(StdioTransport& transport, bool install) : install_(install) {
    if (!install_) {
      return;
    }
    g_signal_transport.store(&transport);
    struct sigaction action {};
    action.sa_handler = on_stop_signal;
    sigemptyset(&action.sa_mask);
    sigaction(SIGTERM, &action, &old_term_);
    sigaction(SIGINT, &action, &old_int_);
    // A client that goes away must not kill the server mid-write.
    struct sigaction ignore {};
    ignore.sa_handler = SIG_IGN;
    sigemptyset(&ignore.sa_mask);
    sigaction(SIGPIPE, &ignore, &old_pipe_);
  }
  ~SignalScope() {
    if (install_) {
      sigaction(SIGTERM, &old_term_, nullptr);
      sigaction(SIGINT, &old_int_, nullptr);
      sigaction(SIGPIPE, &old_pipe_, nullptr);
      g_signal_transport.store(nullptr);
      while (g_handlers_running.load() != 0) {
        std::this_thread::yield();
      }
    }
  }
  SignalScope(const SignalScope&) = delete;
  SignalScope& operator=(const SignalScope&) = delete;

 private:
  bool install_;
  struct sigaction old_term_ {};
  struct sigaction old_int_ {};
  struct sigaction old_pipe_ {};
};

}  // namespace

StdioTransport::StdioTransport(int in_fd, int out_fd) : in_fd_(in_fd), out_fd_(out_fd) {
  if (::pipe(wake_.data()) == 0) {
    for (const int fd : wake_) {
      ::fcntl(fd, F_SETFD, FD_CLOEXEC);
      ::fcntl(fd, F_SETFL, O_NONBLOCK);
    }
  } else {
    wake_ = {-1, -1};
  }
}

StdioTransport::~StdioTransport() {
  for (const int fd : wake_) {
    if (fd >= 0) {
      ::close(fd);
    }
  }
}

void StdioTransport::close_input() noexcept {
  closed_.store(true);
  if (wake_[1] >= 0) {
    const char byte = 1;
    [[maybe_unused]] const ssize_t n = ::write(wake_[1], &byte, 1);
  }
}

StdioTransport::Wait StdioTransport::wait_for_input() const {
  std::array<pollfd, 2> fds{pollfd{in_fd_, POLLIN, 0}, pollfd{wake_[0], POLLIN, 0}};
  const int ready = ::poll(fds.data(), wake_[0] >= 0 ? 2 : 1, -1);
  if (ready < 0) {
    return errno == EINTR ? Wait::again : Wait::closed;
  }
  const bool woken = (fds[1].revents & POLLIN) != 0;
  return closed_.load() || woken ? Wait::closed : Wait::readable;
}

std::optional<std::string> StdioTransport::read_chunk() {
  std::string buffer(kReadBuffer, '\0');
  while (!closed_.load()) {
    const Wait wait = wait_for_input();
    if (wait == Wait::again) {
      continue;
    }
    if (wait == Wait::closed) {
      return std::nullopt;
    }
    const ssize_t n = ::read(in_fd_, buffer.data(), buffer.size());
    if (n < 0 && (errno == EINTR || errno == EAGAIN)) {
      continue;
    }
    if (n <= 0) {
      return std::nullopt;  // end of input or a read error
    }
    buffer.resize(static_cast<std::size_t>(n));
    return buffer;
  }
  return std::nullopt;
}

void StdioTransport::write_line(std::string_view line) {
  while (!line.empty()) {
    const ssize_t n = ::write(out_fd_, line.data(), line.size());
    if (n < 0 && errno == EINTR) {
      continue;
    }
    if (n <= 0) {
      return;  // the client is gone; the end of input follows
    }
    line.remove_prefix(static_cast<std::size_t>(n));
  }
}

// ---- the project before the session ---------------------------------------

diag::Outcome<McpProject> load_mcp_project(const Path& folder, const Path& preferences) {
  std::error_code ec;
  if (!std::filesystem::is_directory(folder, ec)) {
    return diag::make(diag::codes::kCliUsage, "no project folder " + folder.string());
  }
  McpProject project;
  project.folder = std::filesystem::canonical(folder, ec);
  if (ec) {
    return diag::make(diag::codes::kCliUsage, "cannot resolve the project folder " + folder.string());
  }
  project.preferences = preferences;
  platform::LocalFileSystem fs;
  app::install_builtin_defaults(project.settings);
  if (auto loaded = app::load_preferences(fs, preferences, project.settings); !loaded) {
    return loaded.error();
  }
  if (fs.exists(project.folder / std::string{app::kProjectFileName})) {
    auto file = app::load_project(fs, project.folder);
    if (!file) {
      return file.error();
    }
    app::apply_project(project.settings, file.value());
    if (const auto& pin = file.value().pdk) {
      project.pdk_names = {pin->variant, pin->family};
    }
  }
  auto loaded = safety::load_optin(project.settings, project.folder);
  project.optin = std::move(loaded.optin);
  project.optin_warning = std::move(loaded.warning);
  auto mark = safety::pdk_confidential_mark(project.settings, project.pdk_names);
  project.pdk_mark_warning = std::move(mark.warning);
  project.confidential = safety::is_confidential(project.settings, mark.marked);
  return project;
}

diag::Status require_tool_sandbox(const platform::FileSystem* script_files) {
  if (script_files != nullptr) {
    return diag::Done{};
  }
  // Without it agent commands would use the plain file system (the
  // dispatcher swaps in the sandbox only when one is installed).
  return diag::make(diag::codes::kCmdInternal,
                    "the project's sandboxed file system is not installed (the script prelude failed); the MCP "
                    "server does not start");
}

namespace {

void error_line(std::FILE* err, const diag::Diagnostic& d) {
  const std::string text = diag::format_text(d);
  std::fwrite(text.data(), 1, text.size(), err);
  std::fputc('\n', err);
  std::fflush(err);
}

// "20261204T101530Z-1a2b3c4d": UTC start time and 32 random bits.
std::string new_session_id() {
  const std::time_t now = std::time(nullptr);
  std::tm utc{};
  gmtime_r(&now, &utc);
  char stamp[32] = {};
  static_cast<void>(std::strftime(stamp, sizeof stamp, "%Y%m%dT%H%M%SZ", &utc));
  std::random_device rd;
  char suffix[16] = {};
  static_cast<void>(std::snprintf(suffix, sizeof suffix, "-%08x", rd()));
  return std::string{stamp} + suffix;
}

// Collects the diagnostics of the session's startup (technology load, PDK
// scripts), sent to the client as notifications/message after initialize.
class StartupDiagnostics final : public diag::DiagnosticSink {
 public:
  void emit(const diag::Diagnostic& diagnostic) override {
    const std::scoped_lock lock{mutex_};
    if (diagnostics_.size() < kMax) {
      diagnostics_.push_back(diagnostic);
    }
  }
  [[nodiscard]] std::vector<diag::Diagnostic> take() {
    const std::scoped_lock lock{mutex_};
    return std::move(diagnostics_);
  }

 private:
  static constexpr std::size_t kMax = 1'000;
  std::mutex mutex_;
  std::vector<diag::Diagnostic> diagnostics_;
};

// Standard output while the server runs: fd 1 goes to standard error with
// --log-level debug, else to /dev/null, so nothing a command or a startup
// script prints can reach the MCP stream (Q-AGENT-29). The transport writes
// to a duplicate of the original standard output.
class StdoutGuard {
 public:
  StdoutGuard(const McpIo& io, bool debug) {
    if (io.out_fd != STDOUT_FILENO) {
      mcp_fd_ = io.out_fd;
      return;
    }
    std::fflush(stdout);
    saved_ = ::dup(STDOUT_FILENO);
    mcp_fd_ = saved_;
    const int target = debug ? ::dup(STDERR_FILENO) : ::open("/dev/null", O_WRONLY | O_CLOEXEC);
    if (target >= 0) {
      ::dup2(target, STDOUT_FILENO);
      ::close(target);
    }
  }
  ~StdoutGuard() {
    if (saved_ >= 0) {
      std::fflush(stdout);
      ::dup2(saved_, STDOUT_FILENO);
      ::close(saved_);
    }
  }
  StdoutGuard(const StdoutGuard&) = delete;
  StdoutGuard& operator=(const StdoutGuard&) = delete;

  [[nodiscard]] int mcp_fd() const noexcept { return mcp_fd_; }

 private:
  int saved_ = -1;
  int mcp_fd_ = STDOUT_FILENO;
};

// The working directory is the project folder while the server runs, so a
// relative path a command sees resolves under it.
class WorkingDirectory {
 public:
  explicit WorkingDirectory(const Path& folder) {
    std::error_code ec;
    saved_ = std::filesystem::current_path(ec);
    std::filesystem::current_path(folder, ec);
  }
  ~WorkingDirectory() {
    std::error_code ec;
    std::filesystem::current_path(saved_, ec);
  }
  WorkingDirectory(const WorkingDirectory&) = delete;
  WorkingDirectory& operator=(const WorkingDirectory&) = delete;

 private:
  Path saved_;
};

// One headless editor session of the project, as hefesto-cli's own session
// builds it, without network access (the PDK commands get no fetcher).
class McpSession {
 public:
  McpSession(const McpOptions& options, const McpProject& project, std::FILE* err)
      : options_(options),
        project_(project),
        err_(err),
        services_(platform::PortableOptions{.storage_root = platform::default_storage_dir(), .pdk_roots = {}}),
        consent_(options.trust_pdk) {
    services_.set_process_runner(std::make_unique<platform_posix::PosixProcessRunner>());
    services_.set_worker_host(std::make_unique<PosixWorkerHost>());
    pdk_fetcher_ = pdk::make_unsupported_fetcher();
    pdk_manager_ = std::make_unique<pdk::PdkManager>(services_.files(), *install_host_, *pdk_fetcher_,
                                                     pdk::Catalog::builtin());
    pdk_manager_->set_root(pdk_manager_->resolve_root(options.pdk_root));
    services_.set_pdk_store(pdk::make_managed_pdk_store(*pdk_manager_, *install_host_));
    editor_.locks = platform_posix::make_lock_service();
    editor_.cell_session.host = platform_posix::make_file_host();
    editor_.script.pdk_trust.set_consent_host(&consent_);
    pdk::CommandHosts hosts;
    hosts.fetcher = [](platform::PlatformServices&) { return pdk::make_unsupported_fetcher(); };
    cmd::register_all_commands(registry_, std::move(hosts));
    dispatcher_ = std::make_unique<cmd::Dispatcher>(registry_, services_.view(), settings_, script_session_);
    dispatcher_->set_editor(&editor_);
    script_session_.write_stdout = [this](std::string_view text) { debug_text(text); };
    script_session_.write_stderr = [this](std::string_view text) { debug_text(text); };
    dispatcher_->set_typed_abbreviations(false);
    dispatcher_->set_default_point(db::Point{100, 100});
    ui::install_defaults(editor_);
  }
  ~McpSession() { script::close_project_interpreter(editor_); }
  McpSession(const McpSession&) = delete;
  McpSession& operator=(const McpSession&) = delete;

  /// app-startup with the project folder; false when the session has no
  /// editor (the only startup failure run_startup reports).
  [[nodiscard]] diag::Status start() {
    dispatcher_->add_sink(startup_);
    const auto result =
        app::run_startup(*dispatcher_, settings_, services_.files(), app::StartupOptions{}, environment(), startup_);
    dispatcher_->remove_sink(startup_);
    if (!result) {
      return result.error();
    }
    return diag::Done{};
  }

  [[nodiscard]] std::vector<diag::Diagnostic> startup_diagnostics() { return startup_.take(); }
  [[nodiscard]] cmd::Dispatcher& dispatcher() { return *dispatcher_; }
  [[nodiscard]] editor::EditorState& editor() { return editor_; }
  [[nodiscard]] platform::FileSystem& plain_files() { return services_.files(); }

  /// The file system of agent commands (the sandboxed script one), wrapped
  /// by the scratch redirection with --scratch (design D15).
  platform::FileSystem* tool_files(const std::string& session_id) {
    platform::FileSystem* sandboxed = editor_.script.script_files.get();
    if (sandboxed == nullptr || !options_.scratch) {
      return sandboxed;
    }
    scratch_ = std::make_unique<mcp::scratch::RedirectingFileSystem>(*sandboxed, project_.folder, session_id);
    dispatcher_->set_script_files(scratch_.get());
    return scratch_.get();
  }

  /// Where the absolute project path `path` is on disk: its scratch copy
  /// with --scratch when that exists.
  [[nodiscard]] Path real_path(const Path& path) const {
    if (scratch_ != nullptr) {
      if (auto copy = scratch_->redirect(path); copy && std::filesystem::exists(*copy)) {
        return *copy;
      }
    }
    return path;
  }

  /// The names of the cells with unsaved changes (discarded at exit).
  [[nodiscard]] std::vector<std::string> unsaved_cells() const {
    std::vector<std::string> names;
    editor_.cells.for_each([&](db::CellDef& def) {
      if (def.flags().modified && !def.flags().internal) {
        names.push_back(def.name());
      }
    });
    return names;
  }

  void end() { cell::end_crash_session(editor_, services_.files()); }

 private:
  void debug_text(std::string_view text) {
    if (options_.log_level && *options_.log_level == "debug") {
      std::fwrite(text.data(), 1, text.size(), err_);
      std::fflush(err_);
    }
  }

  app::StartupEnvironment environment() {
    app::StartupEnvironment env;
    env.host = install_host_.get();
    env.install_root = app::resolve_install_root(
        install_host_->environment("CAD_ROOT"),
        app::install_root_for_executable(local_, platform_posix::executable_dir()));
    env.home = install_host_->home_directory();
    env.working_directory = project_.folder;
    env.display_available = false;
    // The folder is the sandbox's granted root either way: as the project's
    // folder when it has a hefesto.project, else as the working directory
    // (a plain folder of cells, as Magic users keep them).
    if (local_.exists(project_.folder / std::string{app::kProjectFileName})) {
      env.project_folder = project_.folder;
    } else {
      env.grant_working_directory = true;
    }
    env.pdk_root = options_.pdk_root;
    env.user_preferences = project_.preferences;
    env.configure_interpreter = [this](script::Interpreter& interp) { route_puts(interp); };
    return env;
  }

  // Tcl's `puts` to stdout or stderr from a startup script goes to the debug
  // stream, never to the MCP output.
  void route_puts(script::Interpreter& interp) {
    if (!interp.evaluate("namespace eval ::hefesto {}; rename ::puts ::hefesto::tcl_puts").ok()) {
      return;
    }
    interp.define_command("::puts", [this](const cmd::Invocation& inv) {
      if (!inv.args.empty()) {
        debug_text(inv.args.back() + "\n");
      }
      return cmd::CommandResult::success();
    });
  }

  const McpOptions& options_;
  const McpProject& project_;
  std::FILE* err_;
  platform::LocalFileSystem local_;
  platform::PortableServices services_;
  settings::ProjectSettings settings_;
  cmd::ScriptSession script_session_{settings_};
  cmd::CommandRegistry registry_;
  script::BatchConsentHost consent_;
  editor::EditorState editor_;
  std::unique_ptr<pdk::InstallHost> install_host_ = pdk::make_local_install_host();
  std::unique_ptr<pdk::Fetcher> pdk_fetcher_;
  std::unique_ptr<pdk::PdkManager> pdk_manager_;
  std::unique_ptr<cmd::Dispatcher> dispatcher_;
  StartupDiagnostics startup_;
  std::unique_ptr<mcp::scratch::RedirectingFileSystem> scratch_;
};

// Refuses to start: one line on standard error, status 2 (Q-AGENT-7).
int refuse(std::FILE* err, diag::Diagnostic d, const std::optional<diag::Diagnostic>& note) {
  if (note) {
    d.text += " (" + note->text + ")";
  }
  error_line(err, d);
  return kExitUsage;
}

// The acknowledgment of a project that is no longer confidential is stale:
// it is cleared so that it must be given again (Q-AGENT-28).
void clear_stale_ack(McpProject& project) {
  if (project.confidential || !project.optin.confidential_ack) {
    return;
  }
  project.optin.confidential_ack = false;
  platform::LocalFileSystem fs;
  static_cast<void>(safety::save_optin(fs, project.preferences, project.folder, project.optin));
}

mcp::ServerConfig server_config(const McpOptions& options, const McpProject& project, std::string session_id) {
  mcp::ServerConfig config;
  config.grant = safety::compute_grant(project.optin, project.settings,
                                       options.allow ? std::optional{to_classes(*options.allow)} : std::nullopt);
  config.scratch = options.scratch;
  config.level = options.log_level ? mcp::parse_log_level(*options.log_level).value_or(mcp::LogLevel::warning)
                                   : mcp::LogLevel::warning;
  config.session_id = std::move(session_id);
  return config;
}

// The `exit` audit record: the cells whose unsaved changes are discarded
// (Q-AGENT-18).
void record_exit(safety::AuditLog& audit, const std::string& session_id, std::vector<std::string> discarded,
                 bool signalled) {
  mcp::AuditRecord record;
  record.kind = "exit";
  record.session_id = session_id;
  record.outcome = "ok";
  record.extra = mcp::Json::object();
  record.extra["reason"] = signalled ? "signal" : "end of input";
  record.extra["cells_discarded"] = std::move(discarded);
  static_cast<void>(audit.append(record));
}

struct Served {
  bool signalled = false;
};

// Builds the server over a started session and runs it on `transport`.
Served serve(const McpOptions& options, const McpIo& io, const McpProject& project, McpSession& session,
             safety::AuditLog& audit, const std::string& session_id, StdioTransport& transport) {
  mcp::tools::Registry registry;
  mcp::tools::register_builtin_tools(registry);
  mcp::ServerConfig config = server_config(options, project, session_id);
  mcp::resources::Catalogue resources{session.editor(), {project.folder.string(), config.grant}};
  mcp::CallQueue queue{mcp::CallQueue::Mode::worker};
  mcp::Server server{std::move(config), registry, resources, queue, audit};
  mcp::SessionHost host;
  host.dispatcher = &session.dispatcher();
  host.editor = &session.editor();
  host.files = session.tool_files(session_id);
  host.provenance = safety::agent_provenance_hook();
  host.check_path = [&session, folder = project.folder](std::string_view path, bool write) -> diag::Status {
    auto resolved = safety::resolve_tool_path(path, folder, session.editor().script.sandbox,
                                              write ? safety::PathAccess::write : safety::PathAccess::read);
    return resolved ? diag::Status{diag::Done{}} : diag::Status{resolved.error()};
  };
  host.file_uri = [&session, folder = project.folder](std::string_view path) {
    return safety::file_uri(session.real_path(folder / std::string{path}));
  };
  server.set_host(std::move(host));
  for (const auto* warning : {&project.optin_warning, &project.pdk_mark_warning}) {
    if (*warning) {
      server.log(**warning);
    }
  }
  for (const auto& note : session.startup_diagnostics()) {
    server.log(note);
  }
  const SignalScope signals{transport, io.handle_signals};
  server.run(transport);
  queue.shutdown();
  return Served{transport.input_closed()};
}

}  // namespace

int run_mcp_server(const McpOptions& options, const McpIo& io, McpProject& project) {
  if (auto allowed = safety::check_start(project.optin, project.settings, project.confidential, project.folder);
      !allowed) {
    return refuse(io.err, allowed.error(), project.optin_warning);
  }
  clear_stale_ack(project);
  const std::string session_id = new_session_id();
  platform::LocalFileSystem audit_files;
  safety::AuditOptions audit_options;
  audit_options.project = project.folder;
  audit_options.session_id = session_id;
  audit_options.retention_days = safety::parse_retention_days(
      project.settings.effective(app::kMcpAuditRetentionDays).value_or(app::EffectiveSetting{}).value);
  auto audit = safety::AuditLog::open(audit_files, std::move(audit_options));
  if (!audit) {
    return refuse(io.err, audit.error(), std::nullopt);
  }
  const bool debug = options.log_level && *options.log_level == "debug";
  const StdoutGuard guard{io, debug};
  const WorkingDirectory cwd{project.folder};
  McpSession session{options, project, io.err};
  if (auto started = session.start(); !started) {
    error_line(io.err, started.error());
    return kExitFailure;
  }
  if (auto sandboxed = require_tool_sandbox(session.editor().script.script_files.get()); !sandboxed) {
    error_line(io.err, sandboxed.error());
    return kExitFailure;
  }
  StdioTransport transport{io.in_fd, guard.mcp_fd()};
  const Served served = serve(options, io, project, session, *audit.value(), session_id, transport);
  record_exit(*audit.value(), session_id, session.unsaved_cells(), served.signalled);
  session.end();
  return kExitOk;
}

}  // namespace hefesto::cli
