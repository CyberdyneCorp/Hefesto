// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// hefesto-bench-mcp-desktop: the two desktop rows of openspec/changes/
// m11-agent-mcp-server design D20 (task 17.3, round 3):
//
//   desktop-frame-time        p99 frame time while one MCP client sends 100
//                             read calls per second (query_region and
//                             cell_info) for --seconds (default 10 s);
//                             target <= 16.7 ms (hefesto-performance
//                             "Interactive frame rate");
//   desktop-approval-latency  60 Hz frame periods between an edit call's
//                             arrival at the endpoint and the first frame
//                             that shows its approval card (the time,
//                             rounded up, at least 1); target <= 1 frame.
//
// A desktop session as the main window builds it (McpWindowWiring over the
// real McpEndpoint: the user's opt-in saved through the MCP Server sheet's
// model, the per-user Unix socket, the token line), one client over that
// socket, and the window's frame loop on this thread: each frame drains the
// agent calls between user commands (design D7) for at most the drain
// slice, reads the approval card's and the highlight's view models and
// renders the layout offscreen through Hefesto's Vulkan renderer (as
// bench/canvas: a synthetic layout, culled by the CanvasIndex), paced to
// 60 frames per second. The frame time is the frame's work (drain, models,
// render and GPU wait), the first 0.5 s excluded. Raven's own drawing is not
// in the frame (the desktop shell's --bench mode measures that). While the
// card waits, the approver pumps frames as the window does; the probe
// answers Deny in the frame that shows the card.
//
// The approval-latency loop draws as the window does (mcp_window.cpp): a
// frame only when the wiring wakes the UI thread (McpWiringHost::wake, the
// window's posted redraw) or on a 1 s idle tick, never on a fixed beat. So
// the row measures the whole path the window takes (the waker sees the
// queued call, wakes the loop, the frame drains it, the card is drawn): a
// waker that does not wake shows as a latency of about the idle tick, and
// the probe reports an error when the call was drained by an idle tick.
//
// Prints exactly (stdout, and --output FILE):
//   {"workloads": {"desktop-frame-time": {"status": "ok", "p99_s": ..., "median_s": ...,
//    "frames": ..., "reads_per_s": ..., "renderer": "..."},
//    "desktop-approval-latency": {"status": "ok", "frames": ..., "latency_s": ...}}}
// A workload that could not be measured has {"status": "error", "reason": "..."}.
//
// Desktop builds only (HEFESTO_BUILD_BENCH and HEFESTO_BUILD_DESKTOP);
// headless: no window and no display. Owner: SHELL (m11 round 3); wired
// into perf.yml and bench/mcp/gates.json by PERF.

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <deque>
#include <exception>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <memory>
#include <mutex>
#include <optional>
#include <random>
#include <stdexcept>
#include <string>
#include <string_view>
#include <thread>
#include <utility>
#include <vector>

#include <nlohmann/json.hpp>

#include <poll.h>
#include <sys/socket.h>
#include <unistd.h>

#include "hefesto/app/settings_layers.hpp"
#include "hefesto/cell/host.hpp"
#include "hefesto/cmd/all_commands.hpp"
#include "hefesto/cmd/dispatcher.hpp"
#include "hefesto/editor/editor_state.hpp"
#include "hefesto/mcp/limits.hpp"
#include "hefesto/mcp/server/call_control.hpp"
#include "hefesto/platform/services.hpp"
#include "hefesto/platform_posix/local_socket.hpp"
#include "hefesto/render/canvas_index.hpp"
#include "hefesto/render/headless.hpp"
#include "hefesto/render/synthetic_layout.hpp"
#include "hefesto/script/project.hpp"
#include "hefesto/script/tcl/tcl_interpreter.hpp"
#include "hefesto/settings/project_settings.hpp"
#include "hefesto/shell/mcp_sheet_model.hpp"
#include "hefesto/shell/mcp_window_wiring.hpp"
#include "hefesto/ui/line.hpp"

namespace {

namespace shell = hefesto::shell;
namespace mcp = hefesto::shell::mcp;
using json = nlohmann::json;
using Clock = std::chrono::steady_clock;

constexpr std::chrono::microseconds kFramePeriod{16'667};  // 60 frames per second
constexpr std::chrono::milliseconds kWarmup{500};
constexpr std::chrono::seconds kIdleTick{1};  // the approval loop's frame when nothing wakes it
/// The call-rate limit of the probe's endpoint (Q-AGENT-78): above the 100
/// read calls per second the workload sends, so a call delayed between the
/// send and the server's read is not refused; users keep the default 100.
constexpr std::size_t kBenchCallsPerWindow = 120;
constexpr std::string_view kProject = "/work";
constexpr std::string_view kPreferences = "/prefs/preferences.json";

// The technology of the MCP unit tests (tests/unit/mcp/parity/mcp_fixture.hpp).
constexpr std::string_view kTechText = R"tech(tech
    format 35
    mcpdesk
end

planes
    active,a
    metal1,m1
    metal2,m2
end

types
    active  polysilicon,poly
    metal1  metal1,m1
    metal2  metal2,m2
end

contact
end

styles
    styletype mos
    poly 1
end

compose
end

connect
    metal1 metal1
end

cifoutput
style test
    scalefactor 1
    layer M1 metal1
    layer M2 metal2
end

cifinput
end

drc
    width m1 14 "Metal1 width < 0.14um (m1.1)"
    spacing m1 m1 14 touching_ok "Metal1 spacing < 0.14um (m1.2)"
    width m2 20 "Metal2 width < 0.2um (m2.1)"
end

extract
end
)tech";

struct Options {
  double seconds = 10.0;
  double rate = 100.0;  // read calls per second
  int width = 1280;
  int height = 800;
  std::uint64_t rects = 200'000;
  std::string output;
};

bool apply_option(Options& o, std::string_view name, const std::string& value) {
  char* end = nullptr;
  const double v = std::strtod(value.c_str(), &end);
  const bool number = end != value.c_str() && *end == '\0' && std::isfinite(v) && v > 0.0;
  if (name == "--output") {
    o.output = value;
    return true;
  }
  if (!number) return false;
  if (name == "--seconds") o.seconds = v;
  else if (name == "--rate") o.rate = v;
  else if (name == "--width") o.width = static_cast<int>(v);
  else if (name == "--height") o.height = static_cast<int>(v);
  else if (name == "--rects") o.rects = static_cast<std::uint64_t>(v);
  else return false;
  return true;
}

std::optional<Options> parse_args(int argc, char** argv) {
  Options o;
  for (int i = 1; i + 1 < argc; i += 2) {
    if (!apply_option(o, argv[i], argv[i + 1])) return std::nullopt;
  }
  if (argc % 2 == 0) return std::nullopt;  // a name without a value
  return o;
}

double percentile(std::vector<double> values, double p) {
  if (values.empty()) return 0.0;
  std::sort(values.begin(), values.end());
  const double rank = std::ceil(p / 100.0 * static_cast<double>(values.size()));
  const auto index = static_cast<std::size_t>(std::clamp(rank, 1.0, static_cast<double>(values.size()))) - 1;
  return values[index];
}

double seconds(Clock::duration d) {
  return std::chrono::duration<double>(d).count();
}

json error(std::string reason) {
  return json{{"status", "error"}, {"reason", std::move(reason)}};
}

// --- the desktop session -------------------------------------------------------------------

/// The user's session (as the desktop's): the commands, the dispatcher, a
/// technology and a cell `grid` of 900 metal1 rectangles, in a memory file
/// system holding the project folder and the user's preferences.
class Session {
 public:
  Session() {
    require(hefesto::cmd::register_all_commands(registry_), "commands");
    dispatcher_ = std::make_unique<hefesto::cmd::Dispatcher>(registry_, services_.view(), project_, script_);
    dispatcher_->set_editor(&editor_);
    require(files().create_directories(std::string{kProject}).ok(), "project folder");
    require(files().create_directories("/prefs").ok(), "preferences folder");
    prepare(editor_);
    // Tcl's process-wide start-up, on this thread (the agent calls run here).
    static_cast<void>(hefesto::script::create_project_interpreter(editor_, {}));
    require(files().create_directories("/t").ok() && files().write_atomic("/t/bench.tech", kTechText).ok(),
            "technology file");
    run("tech load /t/bench.tech -noprompt");
    require(editor_.windows.open_frame(nullptr).ok(), "layout window");
    run("cellname create grid");
    run("load grid");
    for (int i = 0; i < 30; ++i) {
      for (int j = 0; j < 30; ++j) {
        run("box " + std::to_string(i * 10) + " " + std::to_string(j * 10) + " " + std::to_string(i * 10 + 6) + " " +
            std::to_string(j * 10 + 6) + "; paint metal1");
      }
    }
  }
  ~Session() { hefesto::script::close_project_interpreter(editor_); }
  Session(const Session&) = delete;
  Session& operator=(const Session&) = delete;

  void prepare(hefesto::editor::EditorState& editor) {
    editor.cell_session.host = hefesto::cell::make_memory_file_host(services_.files(), std::string{kProject});
  }
  void run(const std::string& line) {
    for (const auto& r : hefesto::ui::run_command_line(*dispatcher_, line, hefesto::cmd::Origin::cli)) {
      if (!r.ok()) throw std::runtime_error("session command failed: " + line);
    }
  }
  void fill_ports(shell::McpSessionPorts& p) {
    p.dispatcher = dispatcher_.get();
    p.editor = &editor_;
    p.commands = &registry_;
    p.services.emplace(services_.view());
    p.project = project_;
    p.tool_files = &services_.files();
    p.prepare_scratch = [this](hefesto::editor::EditorState& e) { prepare(e); };
  }
  hefesto::platform::FileSystem& files() { return services_.files(); }

 private:
  static void require(bool ok, const char* what) {
    if (!ok) throw std::runtime_error(std::string{"session set-up: "} + what);
  }

  hefesto::platform::PortableServices services_{hefesto::platform::PortableOptions{{}, {}, true, true}};
  hefesto::settings::ProjectSettings project_;
  hefesto::cmd::ScriptSession script_{project_};
  hefesto::cmd::CommandRegistry registry_;
  hefesto::editor::EditorState editor_;
  std::unique_ptr<hefesto::cmd::Dispatcher> dispatcher_;
};

// --- the MCP client --------------------------------------------------------------------------

/// "id N (tool): text" for an error response; the ReadSender's ids are 1000 + i,
/// query_region for even i and cell_info for odd i.
std::string describe_error(int id, const std::string& text) {
  std::string tool = "other";
  if (id >= 1000) tool = (id - 1000) % 2 == 0 ? "query_region" : "cell_info";
  return "id " + std::to_string(id) + " (" + tool + "): " + text;
}

/// One MCP client on the endpoint's socket: writes from the caller's thread,
/// a reader thread counts the responses and notes when an id is answered.
class Client {
 public:
  Client(const std::filesystem::path& socket, const std::string& token) {
    auto fd = hefesto::platform_posix::connect_local(socket);
    if (!fd.ok()) throw std::runtime_error("connect: " + fd.error().text);
    fd_ = fd.value();
    send_raw(hefesto::platform_posix::token_line(token));
    reader_ = std::thread([this] { read_loop(); });
  }
  ~Client() {
    ::shutdown(fd_, SHUT_RDWR);
    if (reader_.joinable()) reader_.join();
    ::close(fd_);
  }
  Client(const Client&) = delete;
  Client& operator=(const Client&) = delete;

  void send(const json& message) { send_raw(message.dump() + "\n"); }
  void call(int id, std::string_view tool, json arguments) {
    send({{"jsonrpc", "2.0"}, {"id", id}, {"method", "tools/call"}, {"params", {{"name", tool}, {"arguments", std::move(arguments)}}}});
  }
  [[nodiscard]] bool answered(int id) const {
    const std::lock_guard lock{mutex_};
    return std::find(answered_.begin(), answered_.end(), id) != answered_.end();
  }
  [[nodiscard]] int responses() const { return responses_.load(); }
  [[nodiscard]] int errors() const { return errors_.load(); }
  /// The first error response, "id N (tool): text" (empty without one).
  [[nodiscard]] std::string first_error() const {
    const std::lock_guard lock{mutex_};
    return first_error_;
  }

 private:
  void send_raw(std::string_view bytes) const {
    while (!bytes.empty()) {
#if defined(MSG_NOSIGNAL)
      const ssize_t n = ::send(fd_, bytes.data(), bytes.size(), MSG_NOSIGNAL);
#else
      const ssize_t n = ::send(fd_, bytes.data(), bytes.size(), 0);
#endif
      if (n <= 0) return;
      bytes.remove_prefix(static_cast<std::size_t>(n));
    }
  }
  void read_loop() {
    std::string buffer;
    char chunk[8192];
    for (ssize_t n = 0; (n = ::read(fd_, chunk, sizeof chunk)) > 0;) {
      buffer.append(chunk, static_cast<std::size_t>(n));
      for (auto nl = buffer.find('\n'); nl != std::string::npos; nl = buffer.find('\n')) {
        note(buffer.substr(0, nl));
        buffer.erase(0, nl + 1);
      }
    }
  }
  void note(const std::string& line) {
    const json m = json::parse(line, nullptr, false);
    if (!m.is_object() || !m.contains("id") || !m["id"].is_number_integer()) return;
    responses_.fetch_add(1);
    const bool failed = m.contains("error") || (m.contains("result") && m["result"].value("isError", false));
    if (failed) errors_.fetch_add(1);
    const std::lock_guard lock{mutex_};
    answered_.push_back(m["id"].get<int>());
    if (failed && first_error_.empty()) first_error_ = describe_error(m["id"].get<int>(), error_text(m));
  }
  /// A JSON-RPC error's message, or a tool error result's first text block.
  static std::string error_text(const json& m) {
    const json none;
    const json& e = m.contains("error") ? m["error"] : none;
    const json& r = m.contains("result") ? m["result"] : none;
    const json content = r.is_object() ? r.value("content", json::array()) : json::array();
    const json text = e.is_object()                                    ? e.value("message", json{})
                      : !content.empty() && content.front().is_object() ? content.front().value("text", json{})
                                                                        : json{};
    std::string out = text.is_string() ? text.get<std::string>() : m.dump();
    if (out.size() > 300) out.resize(300);
    return out;
  }

  int fd_ = -1;
  std::thread reader_;
  std::atomic<int> responses_{0};
  std::atomic<int> errors_{0};
  mutable std::mutex mutex_;
  std::vector<int> answered_;
  std::string first_error_;
};

/// Sends read calls at `rate` per second, never more than 100 in any 1 s
/// (the users' per-connection limit, design D7), until stopped.
class ReadSender {
 public:
  ReadSender(Client& client, double rate) : client_(client), period_(1.0 / rate) {
    thread_ = std::thread([this] { loop(); });
  }
  ~ReadSender() { stop(); }
  ReadSender(const ReadSender&) = delete;
  ReadSender& operator=(const ReadSender&) = delete;

  void stop() {
    stop_.store(true);
    if (thread_.joinable()) thread_.join();
  }
  [[nodiscard]] int sent() const { return sent_.load(); }

 private:
  void loop() {
    const Clock::time_point start = Clock::now();
    std::deque<Clock::time_point> window;
    for (int i = 0; !stop_.load(); ++i) {
      Clock::time_point at = start + std::chrono::duration_cast<Clock::duration>(std::chrono::duration<double>(i * period_));
      if (window.size() >= 100) at = std::max(at, window.front() + std::chrono::milliseconds{1002});
      std::this_thread::sleep_until(at);
      window.push_back(Clock::now());
      if (window.size() > 100) window.pop_front();
      if (i % 2 == 0) {
        client_.call(1000 + i, "query_region", {{"cell", "grid"}, {"include", {"paint"}}, {"limit", 100}});
      } else {
        client_.call(1000 + i, "cell_info", {{"cell", "grid"}});
      }
      sent_.fetch_add(1);
    }
  }

  Client& client_;
  double period_;
  std::atomic<bool> stop_{false};
  std::atomic<int> sent_{0};
  std::thread thread_;
};

// --- the window's frame ------------------------------------------------------------------------

/// The layout drawn offscreen each frame (bench/canvas's indexed mode).
class Canvas {
 public:
  explicit Canvas(const Options& o) {
    hefesto::render::SyntheticLayoutParams params;
    params.count = o.rects;
    index_ = hefesto::render::CanvasIndex::build(hefesto::render::generate_synthetic_layout(params));
    canvas_ = std::make_unique<hefesto::render::HeadlessCanvas>(hefesto::render::HeadlessOptions{o.width, o.height, false});
    (void)canvas_->renderer().upload(index_.instances());
    camera_.set_viewport(o.width, o.height);
    camera_.fit(index_.bounds());
    camera_.zoom_at(8.0, 0.5 * o.width, 0.5 * o.height);  // a block-level view
  }
  void draw() {
    index_.visible_ranges(camera_.visible_window(), camera_.units_per_pixel(), ranges_);
    (void)canvas_->render(camera_.transform(), ranges_);
  }
  [[nodiscard]] std::string name() const { return canvas_->device_name(); }
  [[nodiscard]] const hefesto::render::Camera& camera() const { return camera_; }

 private:
  hefesto::render::CanvasIndex index_;
  std::unique_ptr<hefesto::render::HeadlessCanvas> canvas_;
  hefesto::render::Camera camera_;
  std::vector<hefesto::render::LayerBatch> ranges_;
};

/// One frame of the window: the card's and the highlight's models, then the
/// layout (none without a Vulkan device).
struct Frame {
  mcp::McpWindowWiring* wiring = nullptr;
  Canvas* canvas = nullptr;
  int presented = 0;

  /// True when the frame shows an approval card.
  bool present() {
    const auto now = wiring->now();
    const bool card = wiring->approvals().view(now).has_value();
    hefesto::render::Camera camera = canvas != nullptr ? canvas->camera() : hefesto::render::Camera{};
    (void)wiring->highlight().pixels(camera, 1.0, now);
    if (canvas != nullptr) canvas->draw();
    ++presented;
    return card;
  }
};

/// The approval-latency probe's state, read by the pump.
struct CardWatch {
  std::optional<Clock::time_point> sent;
  std::optional<Clock::time_point> arrived;  // the call is queued at the endpoint (polled every 100 µs)
  bool idle_drain = false;  // a frame of the idle tick, not a wake, drained the call
  std::optional<int> frames;
  std::optional<double> latency_s;

  /// The pump drew a frame showing the card.
  void card_shown() {
    if (frames) return;
    const Clock::time_point from = arrived ? *arrived : *sent;  // arrival not seen: from the send (an upper bound)
    const Clock::duration latency = Clock::now() - from;
    latency_s = seconds(latency);
    frames = std::max<int>(1, static_cast<int>(std::ceil(seconds(latency) / seconds(kFramePeriod))));
  }
};

// --- the two workloads -------------------------------------------------------------------------

json frame_time(mcp::McpWindowWiring& wiring, Client& client, Frame& frame, const Options& o) {
  ReadSender sender(client, o.rate);
  std::vector<double> times;
  const Clock::time_point start = Clock::now();
  const Clock::time_point end = start + std::chrono::duration_cast<Clock::duration>(std::chrono::duration<double>(o.seconds));
  for (Clock::time_point tick = start; tick < end; tick += kFramePeriod) {
    std::this_thread::sleep_until(tick);
    const Clock::time_point t0 = Clock::now();
    (void)wiring.drain(false);
    (void)frame.present();
    if (t0 - start >= kWarmup) times.push_back(seconds(Clock::now() - t0));
  }
  sender.stop();
  const int sent = sender.sent();
  for (int i = 0; i < 200 && client.responses() < sent; ++i) {  // the last calls drain
    (void)wiring.drain(false);
    std::this_thread::sleep_for(std::chrono::milliseconds{5});
  }
  if (client.errors() > 0) {
    return error(std::to_string(client.errors()) + " read calls answered with an error (first: " + client.first_error() + ")");
  }
  if (frame.canvas == nullptr) return error("no Vulkan device: the frames were not rendered");
  return json{{"status", "ok"},
              {"p99_s", percentile(times, 99.0)},
              {"median_s", percentile(times, 50.0)},
              {"frames", static_cast<int>(times.size())},
              {"reads_per_s", static_cast<double>(client.responses()) / seconds(Clock::now() - start)},
              {"renderer", frame.canvas->name()}};
}

// Frames (drain, models, render) until `until`, as the window draws while idle.
void idle_frames(mcp::McpWindowWiring& wiring, Frame& frame, Clock::time_point until) {
  for (Clock::time_point tick = Clock::now(); tick < until; tick += kFramePeriod) {
    std::this_thread::sleep_until(tick);
    (void)wiring.drain(false);
    (void)frame.present();
  }
}

/// The window's wake (McpWiringHost::wake): the next loop turn draws a frame.
struct Wake {
  std::atomic<bool> requested{false};
};

/// Waits until the wiring wakes the loop or the idle tick comes, noting the
/// call's arrival at the endpoint meanwhile. True when woken.
bool wait_for_frame(mcp::McpWindowWiring& wiring, Wake& wake, CardWatch& watch, Clock::time_point idle_tick) {
  for (;;) {
    if (!watch.arrived && wiring.endpoint().pending() > 0) watch.arrived = Clock::now();
    if (wake.requested.exchange(false)) return true;
    if (Clock::now() >= idle_tick) return false;
    std::this_thread::sleep_for(std::chrono::microseconds{100});
  }
}

json approval_latency(mcp::McpWindowWiring& wiring, Client& client, Frame& frame, CardWatch& watch, Wake& wake) {
  // The frame-time workload's reads fill the connection's call-rate window
  // (Limits::max_calls_per_window per rate_window); a paint sent at once is
  // refused (rate limit) without a card. Let the window pass first.
  idle_frames(wiring, frame, Clock::now() + hefesto::mcp::Limits{}.rate_window + std::chrono::milliseconds{250});
  const int errors_before = client.errors();
  wake.requested.store(false);
  watch.sent = Clock::now();
  client.call(1, "paint", {{"layer", "metal1"}, {"rects", {{0, 0, 1, 1}}}});
  const Clock::time_point give_up = Clock::now() + std::chrono::seconds{10};
  while (!client.answered(1) && Clock::now() < give_up) {
    const bool woken = wait_for_frame(wiring, wake, watch, Clock::now() + kIdleTick);
    const bool queued = wiring.endpoint().pending() > 0;
    if (wiring.drain(false) > 0 && queued && !woken) watch.idle_drain = true;
    (void)frame.present();
  }
  if (!watch.frames && client.answered(1)) {
    return error("the paint call was answered without an approval card (" +
                 std::to_string(client.errors() - errors_before) + " error responses)");
  }
  if (!watch.frames) return error("the approval card was not shown within 10 s");
  if (watch.idle_drain) return error("the waker did not wake the frame loop: an idle tick drained the call");
  return json{{"status", "ok"}, {"frames", *watch.frames}, {"latency_s", *watch.latency_s}};
}

std::unique_ptr<Canvas> make_canvas(const Options& o, std::string& why) {
  try {
    return std::make_unique<Canvas>(o);
  } catch (const std::exception& e) {
    why = e.what();
    return nullptr;
  }
}

/// Enables the endpoint as the user does in the MCP Server sheet (read and edit).
void enable(mcp::McpWindowWiring& wiring) {
  mcp::McpSheetModel sheet(wiring.port(), wiring.store());
  sheet.open(wiring.sheet_inputs());
  sheet.set(mcp::SheetToggle::enabled, true);
  sheet.set(mcp::SheetToggle::edit, true);
  if (const auto applied = sheet.apply(); !applied.ok()) {
    throw std::runtime_error("enable: " + applied.error().code + " " + applied.error().text);
  }
}

json run(const Options& o) {
  Session session;
  std::string no_canvas;
  const std::unique_ptr<Canvas> canvas = make_canvas(o, no_canvas);
  Frame frame;
  frame.canvas = canvas.get();
  CardWatch watch;
  Wake wake;
  std::random_device rd;
  const std::filesystem::path sockets = std::filesystem::temp_directory_path() / ("hmd-" + std::to_string(rd() % 1000000U));
  mcp::McpWiringHost host;
  session.fill_ports(host.session);
  host.project = std::string{kProject};
  host.preferences = std::string{kPreferences};
  host.files = &session.files();
  host.base_options = [&session, &sockets] {
    shell::McpEndpointOptions options =
        mcp::desktop_endpoint_options(session.files(), std::string{kProject}, std::string{kPreferences});
    options.socket_dir = sockets;
    options.audit_files = &session.files();
    options.max_calls_per_window = kBenchCallsPerWindow;
    return options;
  };
  mcp::McpWindowWiring* wiring_ptr = nullptr;
  host.pump = [&frame, &watch, &wiring_ptr] {  // a frame drawn while the card waits
    const bool card = frame.present();
    if (card && watch.sent) watch.card_shown();
    if (card) (void)wiring_ptr->approvals().choose(mcp::ApprovalChoice::deny, wiring_ptr->now());
  };
  host.wake = [&wake] { wake.requested.store(true); };  // the window posts a redraw
  mcp::McpWindowWiring wiring(std::move(host));
  wiring_ptr = &wiring;
  frame.wiring = &wiring;
  enable(wiring);
  const auto descriptors = hefesto::platform_posix::list_descriptors(sockets);
  if (descriptors.size() != 1) throw std::runtime_error("no endpoint descriptor");
  Client client(wiring.endpoint().state().socket, descriptors.front().token);
  client.send({{"jsonrpc", "2.0"}, {"id", 0}, {"method", "initialize"},
               {"params", {{"protocolVersion", "2025-06-18"}, {"capabilities", json::object()},
                           {"clientInfo", {{"name", "hefesto-bench-mcp-desktop"}, {"version", "1"}}}}}});
  for (int i = 0; i < 1000 && !client.answered(0); ++i) std::this_thread::sleep_for(std::chrono::milliseconds{5});
  client.send({{"jsonrpc", "2.0"}, {"method", "notifications/initialized"}});
  json frame_row = frame_time(wiring, client, frame, o);
  if (!canvas) frame_row = error("no Vulkan device: " + no_canvas);
  json latency_row = approval_latency(wiring, client, frame, watch, wake);
  std::error_code ec;
  std::filesystem::remove_all(sockets, ec);
  return json{{"workloads", {{"desktop-frame-time", frame_row}, {"desktop-approval-latency", latency_row}}}};
}

}  // namespace

int main(int argc, char** argv) {
  const auto options = parse_args(argc, argv);
  if (!options) {
    std::cerr << "usage: hefesto-bench-mcp-desktop [--seconds S] [--rate N] [--width PX] [--height PX] [--rects N] "
                 "[--output FILE]\n";
    return 2;
  }
  json report;
  int status = 0;
  try {
    report = run(*options);
  } catch (const std::exception& e) {
    report = json{{"workloads", {{"desktop-frame-time", error(e.what())}, {"desktop-approval-latency", error(e.what())}}}};
    status = 1;
  }
  hefesto::script::release_thread_tcl_state();
  const std::string text = report.dump();
  std::cout << text << '\n';
  if (!options->output.empty()) std::ofstream(options->output) << text << '\n';
  return status;
}
