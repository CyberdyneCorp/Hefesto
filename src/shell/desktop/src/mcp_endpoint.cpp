// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The MCP endpoint of a desktop session (agent-mcp-server "Desktop
// endpoint", "Desktop approval and activity", "Scratch-session isolation";
// design D7, D12, D14, D15).

#include "hefesto/shell/mcp_endpoint.hpp"

#include <algorithm>
#include <array>
#include <atomic>
#include <ctime>
#include <functional>
#include <future>
#include <map>
#include <mutex>
#include <set>
#include <system_error>
#include <thread>
#include <utility>

#include <unistd.h>

#include <nlohmann/json.hpp>

#include "hefesto/app/settings_layers.hpp"
#include "hefesto/cmd/dispatcher.hpp"
#include "hefesto/diag/codes.hpp"
#include "hefesto/editor/editor_state.hpp"
#include "hefesto/mcp/resources/catalogue.hpp"
#include "hefesto/mcp/rpc/transport.hpp"
#include "hefesto/mcp/safety/audit_log.hpp"
#include "hefesto/mcp/safety/optin.hpp"
#include "hefesto/mcp/safety/provenance.hpp"
#include "hefesto/mcp/scratch/redirecting_file_system.hpp"
#include "hefesto/mcp/scratch/scratch_session.hpp"
#include "hefesto/mcp/server/approver.hpp"
#include "hefesto/mcp/server/call_control.hpp"
#include "hefesto/mcp/server/call_queue.hpp"
#include "hefesto/mcp/tools/builtin.hpp"
#include "hefesto/mcp/tools/registry.hpp"
#include "hefesto/platform_posix/local_socket.hpp"

namespace hefesto::shell {

namespace {

namespace safety = mcp::safety;
namespace posix = platform_posix;
using Path = std::filesystem::path;

// clientInfo.name is read from the first `initialize` line the client sends
// (within this many bytes), for the sheet's list of clients.
constexpr std::size_t kSniffLimit = std::size_t{64} << 10U;

// The transport of one connection: the authenticated socket.
class SocketTransport final : public mcp::rpc::Transport {
 public:
  SocketTransport(posix::LocalConnection& socket, std::function<void(std::string)> on_client)
      : socket_(socket), on_client_(std::move(on_client)) {}

  [[nodiscard]] std::optional<std::string> read_chunk() override {
    std::optional<std::string> chunk = socket_.read_chunk();
    if (chunk && sniffing_) {
      sniff(*chunk);
    }
    return chunk;
  }
  void write_line(std::string_view line) override { static_cast<void>(socket_.write_all(line)); }

 private:
  void sniff(std::string_view chunk) {
    buffer_.append(chunk);
    for (auto newline = buffer_.find('\n'); sniffing_ && newline != std::string::npos;
         newline = buffer_.find('\n')) {
      look_at(buffer_.substr(0, newline));
      buffer_.erase(0, newline + 1);
    }
    if (buffer_.size() > kSniffLimit) {
      sniffing_ = false;
      buffer_.clear();
    }
  }
  void look_at(std::string_view line) {
    const nlohmann::json message = nlohmann::json::parse(line, nullptr, false);
    if (!message.is_object() || message.value("method", "") != "initialize") {
      return;
    }
    sniffing_ = false;
    buffer_.clear();
    const auto params = message.find("params");
    if (params != message.end() && params->is_object() && params->contains("clientInfo") &&
        (*params)["clientInfo"].is_object() && (*params)["clientInfo"].value("name", nlohmann::json{}).is_string()) {
      on_client_((*params)["clientInfo"]["name"].get<std::string>());
    }
  }

  posix::LocalConnection& socket_;
  std::function<void(std::string)> on_client_;
  bool sniffing_ = true;
  std::string buffer_;
};

// The approver of one connection (Q-AGENT-19): no card with "approve
// without asking" or for a tool the user allowed for this connection; a
// closing connection's calls are denied.
class ConnectionApprover final : public mcp::Approver {
 public:
  using Card = std::function<mcp::Decision(const mcp::ApprovalRequest&, std::chrono::seconds)>;

  ConnectionApprover(Card card, bool without_asking) : card_(std::move(card)), without_asking_(without_asking) {}

  [[nodiscard]] mcp::Decision ask(const mcp::ApprovalRequest& request, std::chrono::seconds timeout) override {
    if (without_asking_ || allowed(request.tool)) {
      return mcp::Decision::allow;
    }
    if (closing_.load() || !card_) {
      return mcp::Decision::deny;
    }
    waiting_.store(true);
    const mcp::Decision decision = card_(request, timeout);
    waiting_.store(false);
    return closing_.load() ? mcp::Decision::deny : decision;
  }

  void allow(std::string tool) {
    const std::lock_guard lock{mutex_};
    allowed_.insert(std::move(tool));
  }
  void close() noexcept { closing_.store(true); }
  [[nodiscard]] bool waiting() const noexcept { return waiting_.load(); }

 private:
  [[nodiscard]] bool allowed(const std::string& tool) const {
    const std::lock_guard lock{mutex_};
    return allowed_.contains(tool);
  }

  Card card_;
  bool without_asking_;
  std::atomic<bool> closing_{false};
  std::atomic<bool> waiting_{false};
  mutable std::mutex mutex_;
  std::set<std::string> allowed_;
};

// The audit sink of one connection: each record goes through the window's
// annotate hook (the approval answer, the canvas highlight) first.
class AnnotatingAuditSink final : public mcp::AuditSink {
 public:
  using Annotate = std::function<void(std::uint64_t, mcp::AuditRecord&)>;

  /// `connection` is read at each append (set once the server exists).
  AnnotatingAuditSink(mcp::AuditSink& inner, Annotate annotate, const std::uint64_t& connection)
      : inner_(inner), annotate_(std::move(annotate)), connection_(connection) {}

  [[nodiscard]] diag::Status append(const mcp::AuditRecord& record) override {
    if (!annotate_) {
      return inner_.append(record);
    }
    mcp::AuditRecord annotated = record;
    annotate_(connection_, annotated);
    return inner_.append(annotated);
  }
  [[nodiscard]] bool writable() const override { return inner_.writable(); }

 private:
  mcp::AuditSink& inner_;
  Annotate annotate_;
  const std::uint64_t& connection_;
};

// A relative path means one under the project folder, whatever the desktop
// process's working directory is (hefesto-cli mcp runs in the project folder
// instead), so a scratch connection's relative writes reach the scratch
// redirection below it rather than the working directory.
class ProjectRelativeFileSystem final : public platform::FileSystem {
 public:
  ProjectRelativeFileSystem(platform::FileSystem& base, Path project)
      : base_(base), project_(std::move(project)) {}

  diag::Outcome<std::string> read(const Path& p) override { return base_.read(at(p)); }
  diag::Status write_atomic(const Path& p, std::string_view d) override { return base_.write_atomic(at(p), d); }
  diag::Status append(const Path& p, std::string_view d) override { return base_.append(at(p), d); }
  bool exists(const Path& p) override { return base_.exists(at(p)); }
  diag::Outcome<std::uint64_t> size(const Path& p) override { return base_.size(at(p)); }
  diag::Outcome<std::vector<Path>> list(const Path& p) override { return base_.list(at(p)); }
  diag::Status create_directories(const Path& p) override { return base_.create_directories(at(p)); }
  diag::Status rename(const Path& a, const Path& b) override { return base_.rename(at(a), at(b)); }
  diag::Status remove(const Path& p) override { return base_.remove(at(p)); }
  std::optional<std::filesystem::file_time_type> modified_time(const Path& p) override {
    return base_.modified_time(at(p));
  }

 private:
  [[nodiscard]] Path at(const Path& p) const { return p.is_absolute() || p.empty() ? p : project_ / p; }

  platform::FileSystem& base_;
  Path project_;
};

// "20261205T101530Z-1a2b3c4d": UTC start time and 32 random bits.
std::string new_session_id() {
  const std::time_t now = std::time(nullptr);
  std::tm utc{};
  gmtime_r(&now, &utc);
  std::array<char, 32> stamp{};
  static_cast<void>(std::strftime(stamp.data(), stamp.size(), "%Y%m%dT%H%M%SZ", &utc));
  const auto suffix = posix::random_hex(4);
  return std::string{stamp.data()} + "-" + (suffix.ok() ? suffix.value() : std::string{"00000000"});
}

// The opt-in, grant and confidential state of the project.
struct StartState {
  safety::OptIn optin;
  std::optional<diag::Diagnostic> warning;
  bool confidential = false;
};

StartState start_state(const McpEndpointOptions& options, const Path& project) {
  StartState s;
  auto loaded = safety::load_optin(options.settings, project);
  s.optin = std::move(loaded.optin);
  s.warning = std::move(loaded.warning);
  const auto mark = safety::pdk_confidential_mark(options.settings, options.pdk_names);
  s.confidential = safety::is_confidential(options.settings, mark.marked);
  return s;
}

Path canonical_or_same(const Path& path) {
  std::error_code ec;
  Path canonical = std::filesystem::canonical(path, ec);
  return ec ? path : canonical;
}

// One attached client.
struct Connection {
  std::uint64_t id = 0;
  std::unique_ptr<posix::LocalConnection> socket;
  std::unique_ptr<SocketTransport> transport;
  std::unique_ptr<mcp::scratch::RedirectingFileSystem> scratch_redirect;
  std::unique_ptr<ProjectRelativeFileSystem> scratch_files;  // over scratch_redirect
  std::unique_ptr<mcp::scratch::ScratchSession> scratch;
  std::unique_ptr<mcp::resources::Catalogue> resources;
  std::unique_ptr<ConnectionApprover> approver;
  std::unique_ptr<AnnotatingAuditSink> audit;  // over the endpoint's audit log
  std::unique_ptr<mcp::Server> server;
  std::thread reader;
  std::atomic<bool> done{false};
  mutable std::mutex mutex;  // socket (released by the reader) and client
  std::string client;

  void shutdown_socket() {
    const std::lock_guard lock{mutex};
    if (socket) {
      socket->shutdown();
    }
  }
  [[nodiscard]] std::string client_name() const {
    const std::lock_guard lock{mutex};
    return client;
  }
};

}  // namespace

class McpEndpoint::Impl {
 public:
  explicit Impl(McpSessionPorts ports) : ports_(std::move(ports)) { mcp::tools::register_builtin_tools(registry_); }
  ~Impl() { disable(); }
  Impl(const Impl&) = delete;
  Impl& operator=(const Impl&) = delete;

  diag::Status enable(McpEndpointOptions options);
  void disable();
  bool drain_one();
  [[nodiscard]] std::size_t pending() const;
  [[nodiscard]] McpEndpointState state() const;
  void disconnect(std::uint64_t id);
  void allow_tool(std::uint64_t id, std::string tool);
  [[nodiscard]] std::vector<std::string> scratch_changed(std::uint64_t id) const;
  [[nodiscard]] const editor::EditorState* scratch_state(std::uint64_t id) const;
  diag::Outcome<std::vector<std::string>> apply_scratch(std::uint64_t id, const std::vector<std::string>& cells);
  diag::Status discard_scratch(std::uint64_t id);

  [[nodiscard]] bool enabled() const noexcept { return enabled_.load(); }

 private:
  diag::Status open_audit();
  diag::Status start_listener();
  void on_accept(std::unique_ptr<posix::LocalConnection> socket);
  diag::Status build_scratch(Connection& c);
  diag::Status build_connection(Connection& c);
  [[nodiscard]] ConnectionApprover::Card card_for(const Connection& c) const;
  void close(Connection& c);
  void reap();
  void emit(McpEndpointEvent event) const {
    if (options_.on_event) {
      options_.on_event(event);
    }
  }
  [[nodiscard]] std::shared_ptr<Connection> find(std::uint64_t id) const;
  [[nodiscard]] mcp::SessionHost host_for(Connection& c);
  [[nodiscard]] std::shared_ptr<mcp::CallQueue> queue() const {
    const std::lock_guard lock{queue_mutex_};
    return queue_;
  }
  void set_queue(std::shared_ptr<mcp::CallQueue> queue) {
    const std::lock_guard lock{queue_mutex_};
    queue_ = std::move(queue);
  }
  [[nodiscard]] mcp::Clock& clock() const { return options_.clock != nullptr ? *options_.clock : mcp::steady_clock(); }

  McpSessionPorts ports_;
  McpEndpointOptions options_;
  mcp::tools::Registry registry_;
  StartState start_;
  mcp::tools::Grant grant_;
  std::string session_id_;
  std::string token_;
  Path descriptor_dir_;
  Path descriptor_;
  Path socket_path_;  // the listener's path while enabled (read by state() on any thread)
  platform::LocalFileSystem local_files_;
  std::unique_ptr<safety::AuditLog> audit_;
  mutable std::mutex queue_mutex_;  // queue_ (the command loop may drain while disable() runs)
  std::shared_ptr<mcp::CallQueue> queue_;
  posix::LocalSocketListener listener_;
  std::atomic<bool> enabled_{false};
  std::atomic<std::uint64_t> scratch_serial_{0};
  mutable std::mutex mutex_;  // connections_
  std::map<std::uint64_t, std::shared_ptr<Connection>> connections_;
};

diag::Status McpEndpoint::check_start(const McpEndpointOptions& options) {
  const Path project = canonical_or_same(options.project);
  const StartState s = start_state(options, project);
  return safety::check_start(s.optin, options.settings, s.confidential, project);
}

diag::Status McpEndpoint::Impl::enable(McpEndpointOptions options) {
  disable();
  if (ports_.dispatcher == nullptr || ports_.editor == nullptr) {
    return diag::make(diag::codes::kCmdInternal, "the MCP endpoint needs the session's dispatcher and state");
  }
  options_ = std::move(options);
  options_.project = canonical_or_same(options_.project);
  if (auto allowed = McpEndpoint::check_start(options_); !allowed) {
    return allowed;
  }
  start_ = start_state(options_, options_.project);
  grant_ = safety::compute_grant(start_.optin, options_.settings, std::nullopt);
  session_id_ = new_session_id();
  if (auto audited = open_audit(); !audited) {
    return audited;
  }
  set_queue(std::make_shared<mcp::CallQueue>(mcp::CallQueue::Mode::manual, clock()));
  if (auto listening = start_listener(); !listening) {
    audit_.reset();
    set_queue(nullptr);
    return listening;
  }
  enabled_.store(true);
  return diag::Done{};
}

diag::Status McpEndpoint::Impl::open_audit() {
  safety::AuditOptions audit;
  audit.project = options_.project;
  audit.session_id = session_id_;
  audit.transport = "desktop";
  audit.retention_days = safety::parse_retention_days(
      options_.settings.effective(app::kMcpAuditRetentionDays).value_or(app::EffectiveSetting{}).value);
  if (options_.audit_max_file != 0) {
    audit.limits.max_file = options_.audit_max_file;
  }
  audit.now = options_.audit_now;
  platform::FileSystem& files = options_.audit_files != nullptr ? *options_.audit_files : local_files_;
  auto opened = safety::AuditLog::open(files, std::move(audit));
  if (!opened) {
    return opened.error();
  }
  audit_ = std::move(opened).value();
  return diag::Done{};
}

diag::Status McpEndpoint::Impl::start_listener() {
  auto token = posix::random_hex(32);  // 256 bits (Q-AGENT-9)
  if (!token) {
    return token.error();
  }
  token_ = std::move(token).value();
  descriptor_dir_ = options_.socket_dir.empty() ? posix::default_socket_dir() : options_.socket_dir;
  if (auto safe = posix::prepare_private_dir(descriptor_dir_); !safe) {
    return safe;
  }
  static_cast<void>(posix::remove_stale_descriptors(descriptor_dir_));
  posix::ListenerOptions listen;
  listen.dir = descriptor_dir_;
  listen.token = token_;
  auto started = listener_.start(
      std::move(listen), [this](std::unique_ptr<posix::LocalConnection> socket) { on_accept(std::move(socket)); },
      [this](const diag::Diagnostic& refused) {
        emit(McpEndpointEvent{McpEndpointEvent::Kind::refused, 0, {}, refused, {}});
      });
  if (!started) {
    return started;
  }
  posix::SocketDescriptor d;
  d.pid = ::getpid();
  d.socket = listener_.path().string();
  d.project = options_.project.string();
  d.token = token_;
  if (auto written = posix::write_descriptor(descriptor_dir_, d); !written) {
    listener_.stop();
    return written;
  }
  descriptor_ = posix::descriptor_path(descriptor_dir_, d.pid);
  socket_path_ = listener_.path();
  return diag::Done{};
}

mcp::SessionHost McpEndpoint::Impl::host_for(Connection& c) {
  mcp::SessionHost host;
  host.dispatcher = c.scratch ? &c.scratch->dispatcher() : ports_.dispatcher;
  host.editor = c.scratch ? &c.scratch->editor() : ports_.editor;
  platform::FileSystem* tool_files =
      ports_.tool_files != nullptr ? ports_.tool_files : ports_.dispatcher->script_files();
  host.files = c.scratch_files ? c.scratch_files.get() : tool_files;
  host.approver = c.approver.get();
  host.provenance = safety::agent_provenance_hook();
  host.check_path = ports_.check_path;
  host.file_uri = ports_.file_uri;
  host.clock = options_.clock;
  return host;
}

// With the scratch option: the connection's own session, whose file writes
// go to <project>/.hefesto/mcp/scratch/<session>-<n>/.
diag::Status McpEndpoint::Impl::build_scratch(Connection& c) {
  if (!ports_.services) {
    return diag::make(diag::codes::kCmdInternal, "the scratch option needs the session's host services");
  }
  platform::FileSystem* base = ports_.tool_files != nullptr ? ports_.tool_files : &ports_.services->files;
  c.scratch_redirect = std::make_unique<mcp::scratch::RedirectingFileSystem>(
      *base, options_.project, session_id_ + "-" + std::to_string(scratch_serial_.fetch_add(1) + 1));
  c.scratch_files = std::make_unique<ProjectRelativeFileSystem>(*c.scratch_redirect, options_.project);
  mcp::scratch::ScratchSource source;
  source.user = ports_.editor;
  source.commands = ports_.commands != nullptr ? ports_.commands : &ports_.dispatcher->registry();
  source.services = &*ports_.services;
  source.project = ports_.project;
  source.tool_files = c.scratch_files.get();
  source.prepare = ports_.prepare_scratch;
  auto made = mcp::scratch::ScratchSession::create(std::move(source));
  if (!made) {
    return made.error();
  }
  c.scratch = std::move(made).value();
  return diag::Done{};
}

diag::Status McpEndpoint::Impl::build_connection(Connection& c) {
  if (options_.scratch) {
    if (auto made = build_scratch(c); !made) {
      return made;
    }
  }
  editor::EditorState& editor = c.scratch ? c.scratch->editor() : *ports_.editor;
  c.resources = std::make_unique<mcp::resources::Catalogue>(
      editor, mcp::resources::SessionInfo{options_.project.string(), grant_});
  c.approver = std::make_unique<ConnectionApprover>(card_for(c), start_.optin.approve_without_asking);
  c.audit = std::make_unique<AnnotatingAuditSink>(*audit_, options_.annotate_audit, c.id);
  mcp::ServerConfig config;
  config.grant = grant_;
  config.scratch = options_.scratch;
  config.level = options_.level;
  config.session_id = session_id_;
  config.server_version = options_.server_version;
  if (options_.max_calls_per_window != 0) {
    config.limits.max_calls_per_window = options_.max_calls_per_window;
  }
  c.server = std::make_unique<mcp::Server>(std::move(config), registry_, *c.resources, *queue_, *c.audit);
  c.server->set_host(host_for(c));
  if (start_.warning) {
    c.server->log(*start_.warning);
  }
  c.id = c.server->connection();
  return diag::Done{};
}

// The card a connection's approver asks: the window's connection-aware
// card, else the plain approver; none denies. `c.id` is read at ask time
// (it is set once the connection's server exists, before any call).
ConnectionApprover::Card McpEndpoint::Impl::card_for(const Connection& c) const {
  if (options_.ask) {
    return [ask = options_.ask, &c](const mcp::ApprovalRequest& request, std::chrono::seconds timeout) {
      return ask(c.id, request, timeout);
    };
  }
  if (options_.approver != nullptr) {
    return [approver = options_.approver](const mcp::ApprovalRequest& request, std::chrono::seconds timeout) {
      return approver->ask(request, timeout);
    };
  }
  return {};
}

void McpEndpoint::Impl::on_accept(std::unique_ptr<posix::LocalConnection> socket) {
  reap();
  auto c = std::make_shared<Connection>();
  c->socket = std::move(socket);
  if (auto built = build_connection(*c); !built) {
    emit(McpEndpointEvent{McpEndpointEvent::Kind::refused, 0, {}, built.error(), {}});
    return;
  }
  Connection* raw = c.get();
  c->transport = std::make_unique<SocketTransport>(*c->socket, [this, raw](std::string name) {
    {
      const std::lock_guard lock{raw->mutex};
      raw->client = name;
    }
    emit(McpEndpointEvent{McpEndpointEvent::Kind::client_named, raw->id, std::move(name), std::nullopt, {}});
  });
  // The reader is stored before the connection is published under mutex_,
  // which reap() takes before it reads `reader`; it starts serving once the
  // connection is announced, so `disconnected` never precedes `connected`.
  std::promise<void> announced;
  c->reader = std::thread([this, raw, go = announced.get_future()] {
    go.wait();
    raw->server->run(*raw->transport);
    {
      const std::lock_guard lock{raw->mutex};
      raw->socket.reset();  // frees its place under the connection limit at once
    }
    raw->done.store(true);
    emit(McpEndpointEvent{McpEndpointEvent::Kind::disconnected, raw->id, raw->client_name(), std::nullopt, {}});
  });
  {
    const std::lock_guard lock{mutex_};
    connections_[c->id] = c;
  }
  emit(McpEndpointEvent{McpEndpointEvent::Kind::connected, c->id, {}, std::nullopt, {}});
  announced.set_value();
}

// Stops one connection: its card is withdrawn, its queued calls dropped,
// its running call stopped, and its reader joined.
void McpEndpoint::Impl::close(Connection& c) {
  c.approver->close();
  if (options_.withdraw_approvals) {
    options_.withdraw_approvals(c.id);
  }
  c.server->stop();
  c.shutdown_socket();
  if (c.reader.joinable()) {
    c.reader.join();
  }
  // In manual mode the queue does not wait for the running call it stopped
  // (it runs on the command thread); it ends at its next cancel check.
  if (const auto q = queue()) {
    while (q->pending(c.id) > 0) {
      std::this_thread::sleep_for(std::chrono::milliseconds{1});
    }
  }
}

void McpEndpoint::Impl::reap() {
  std::vector<std::shared_ptr<Connection>> finished;
  const auto q = queue();
  {
    const std::lock_guard lock{mutex_};
    for (auto it = connections_.begin(); it != connections_.end();) {
      // A finished reader may leave its last call running on the command
      // thread; the connection goes once that call returned.
      if (it->second->done.load() && (!q || q->pending(it->first) == 0)) {
        finished.push_back(std::move(it->second));
        it = connections_.erase(it);
      } else {
        ++it;
      }
    }
  }
  for (const auto& c : finished) {
    if (c->reader.joinable()) {
      c->reader.join();
    }
  }
}

void McpEndpoint::Impl::disable() {
  if (!enabled_.exchange(false)) {
    return;
  }
  listener_.stop();
  std::map<std::uint64_t, std::shared_ptr<Connection>> all;
  {
    const std::lock_guard lock{mutex_};
    all.swap(connections_);
  }
  for (auto& [id, c] : all) {
    close(*c);
  }
  all.clear();
  std::error_code ec;
  std::filesystem::remove(descriptor_, ec);
  if (audit_) {
    mcp::AuditRecord record;
    record.kind = "exit";
    record.session_id = session_id_;
    record.outcome = "ok";
    record.extra = mcp::Json::object();
    record.extra["reason"] = "endpoint disabled";
    static_cast<void>(audit_->append(record));
  }
  set_queue(nullptr);
  audit_.reset();
}

bool McpEndpoint::Impl::drain_one() {
  reap();
  const auto q = queue();
  return enabled_.load() && q && q->run_next();
}

std::size_t McpEndpoint::Impl::pending() const {
  const auto q = queue();
  const std::lock_guard lock{mutex_};
  std::size_t total = 0;
  for (const auto& [id, c] : connections_) {
    total += q ? q->pending(id) : 0;
  }
  return total;
}

McpEndpointState McpEndpoint::Impl::state() const {
  McpEndpointState s;
  s.enabled = enabled_.load();
  if (!s.enabled) {
    return s;
  }
  s.socket = socket_path_;
  s.descriptor = descriptor_;
  s.session_id = session_id_;
  const auto q = queue();
  const std::lock_guard lock{mutex_};
  for (const auto& [id, c] : connections_) {
    if (c->done.load()) {
      continue;
    }
    McpClientState client;
    client.connection = id;
    client.client = c->client_name();
    client.pending = q ? q->pending(id) : 0;
    client.waiting_for_approval = c->approver->waiting();
    s.waiting_for_approval += client.waiting_for_approval ? 1 : 0;
    s.clients.push_back(std::move(client));
  }
  return s;
}

std::shared_ptr<Connection> McpEndpoint::Impl::find(std::uint64_t id) const {
  const std::lock_guard lock{mutex_};
  const auto it = connections_.find(id);
  return it == connections_.end() ? nullptr : it->second;
}

void McpEndpoint::Impl::disconnect(std::uint64_t id) {
  std::shared_ptr<Connection> c;
  {
    const std::lock_guard lock{mutex_};
    const auto it = connections_.find(id);
    if (it == connections_.end()) {
      return;
    }
    c = std::move(it->second);
    connections_.erase(it);
  }
  close(*c);
}

void McpEndpoint::Impl::allow_tool(std::uint64_t id, std::string tool) {
  if (auto c = find(id)) {
    c->approver->allow(std::move(tool));
  }
}

std::vector<std::string> McpEndpoint::Impl::scratch_changed(std::uint64_t id) const {
  const auto c = find(id);
  return c && c->scratch ? c->scratch->changed_cells() : std::vector<std::string>{};
}

const editor::EditorState* McpEndpoint::Impl::scratch_state(std::uint64_t id) const {
  const auto c = find(id);
  return c && c->scratch && !c->scratch->discarded() ? &c->scratch->editor() : nullptr;
}

diag::Outcome<std::vector<std::string>> McpEndpoint::Impl::apply_scratch(std::uint64_t id,
                                                                         const std::vector<std::string>& cells) {
  const auto c = find(id);
  if (!c || !c->scratch) {
    return diag::make(diag::codes::kCmdInternal, "connection " + std::to_string(id) + " has no scratch session");
  }
  mcp::scratch::ApplyOptions apply;
  apply.client = c->client_name();
  apply.session_id = session_id_;
  apply.cells = cells;
  apply.label = "Apply agent changes (" + (apply.client.empty() ? std::string{"MCP client"} : apply.client) + ")";
  auto applied = c->scratch->apply(apply);
  if (applied && !applied.value().empty()) {
    emit(McpEndpointEvent{McpEndpointEvent::Kind::scratch_applied, id, apply.client, std::nullopt, applied.value()});
  }
  return applied;
}

diag::Status McpEndpoint::Impl::discard_scratch(std::uint64_t id) {
  const auto c = find(id);
  if (!c || !c->scratch) {
    return diag::make(diag::codes::kCmdInternal, "connection " + std::to_string(id) + " has no scratch session");
  }
  c->scratch->revert();
  return diag::Done{};
}

// ---- McpEndpoint -------------------------------------------------------------

McpEndpoint::McpEndpoint(McpSessionPorts session) : impl_(std::make_unique<Impl>(std::move(session))) {}
McpEndpoint::~McpEndpoint() = default;

diag::Status McpEndpoint::enable(McpEndpointOptions options) {
  return impl_->enable(std::move(options));
}
void McpEndpoint::disable() {
  impl_->disable();
}
bool McpEndpoint::enabled() const noexcept {
  return impl_->enabled();
}
bool McpEndpoint::drain_one() {
  return impl_->drain_one();
}
std::size_t McpEndpoint::pending() const {
  return impl_->pending();
}
McpEndpointState McpEndpoint::state() const {
  return impl_->state();
}
void McpEndpoint::disconnect(std::uint64_t connection) {
  impl_->disconnect(connection);
}
void McpEndpoint::allow_tool(std::uint64_t connection, std::string tool) {
  impl_->allow_tool(connection, std::move(tool));
}
std::vector<std::string> McpEndpoint::scratch_changed(std::uint64_t connection) const {
  return impl_->scratch_changed(connection);
}
const editor::EditorState* McpEndpoint::scratch_state(std::uint64_t connection) const {
  return impl_->scratch_state(connection);
}
diag::Outcome<std::vector<std::string>> McpEndpoint::apply_scratch(std::uint64_t connection,
                                                                   const std::vector<std::string>& cells) {
  return impl_->apply_scratch(connection, cells);
}
diag::Status McpEndpoint::discard_scratch(std::uint64_t connection) {
  return impl_->discard_scratch(connection);
}

}  // namespace hefesto::shell
