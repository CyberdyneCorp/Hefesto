// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// `hefesto-cli mcp` (capability agent-mcp-server "Headless stdio server",
// "Disabled by default, per-project opt-in", "Confidential projects",
// "Scratch-session isolation"; Q-AGENT-7, -11, -20, -28; m11-agent-mcp-server
// tasks.md 10.1-10.4).

#include <catch2/catch_test_macros.hpp>

#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <optional>
#include <random>
#include <sstream>
#include <string>
#include <string_view>
#include <thread>
#include <vector>

#include <chrono>
#include <csignal>
#include <set>

#include <nlohmann/json.hpp>

#include <fcntl.h>
#include <unistd.h>

#include "app.hpp"
#include "hefesto/script/tcl/tcl_interpreter.hpp"
#include "mcp_command.hpp"
#include "mcp_stdio.hpp"
#include "options.hpp"

namespace cli = hefesto::cli;
namespace fs = std::filesystem;
using Args = std::vector<std::string_view>;

#define HEADLESS_TAGS "[cap:agent-mcp-server][req:Headless stdio server]"
#define OPTIN_TAGS "[cap:agent-mcp-server][req:Disabled by default, per-project opt-in]"

namespace {

std::string read_text(const fs::path& path) {
  std::ifstream in{path, std::ios::binary};
  std::stringstream s;
  s << in.rdbuf();
  return s.str();
}

std::vector<std::string> split_lines(const std::string& text) {
  std::vector<std::string> lines;
  std::size_t start = 0;
  while (start < text.size()) {
    const auto end = text.find('\n', start);
    lines.push_back(text.substr(start, end == std::string::npos ? std::string::npos : end - start));
    start = end == std::string::npos ? text.size() : end + 1;
  }
  return lines;
}

void write_text(const fs::path& path, std::string_view text) {
  fs::create_directories(path.parent_path());
  std::ofstream out{path, std::ios::binary | std::ios::trunc};
  out << text;
}

// A temporary home with a project folder `p` and a preferences file; HOME
// points at it while the fixture lives, so nothing reaches the real user
// folders.
class McpFixture {
 public:
  McpFixture() {
    std::random_device rd;
    root_ = fs::temp_directory_path() / ("hefesto-mcp-cli-" + std::to_string(rd()) + std::to_string(rd()));
    fs::create_directories(root_ / "p");
    root_ = fs::canonical(root_);
    if (const char* home = std::getenv("HOME")) {
      saved_home_ = home;
    }
    ::setenv("HOME", root_.c_str(), 1);
  }
  ~McpFixture() {
    if (saved_home_) {
      ::setenv("HOME", saved_home_->c_str(), 1);
    }
    std::error_code ec;
    fs::remove_all(root_, ec);
  }
  McpFixture(const McpFixture&) = delete;
  McpFixture& operator=(const McpFixture&) = delete;

  [[nodiscard]] fs::path project() const { return root_ / "p"; }
  [[nodiscard]] fs::path preferences() const { return root_ / "prefs" / "preferences.json"; }

  struct Result {
    int status = 0;
    std::string out;
    std::string err;
  };

  // Runs `hefesto-cli mcp <args>` in-process with `input` on its standard
  // input. With `wait_for`, the input stays open until the output holds it
  // (the end of input cancels calls still queued, as a client's closing
  // does).
  Result run(Args args, std::string_view input = {}, std::string_view wait_for = {}) {
    const fs::path out_path = root_ / "out.txt";
    int pipe_fds[2] = {-1, -1};
    REQUIRE(::pipe(pipe_fds) == 0);
    const int in_fd = pipe_fds[0];
    const int out_fd = ::open(out_path.c_str(), O_WRONLY | O_CREAT | O_TRUNC, 0600);
    std::thread feeder{[&, write_fd = pipe_fds[1]] {
      std::string_view rest = input;
      while (!rest.empty()) {
        const ssize_t n = ::write(write_fd, rest.data(), rest.size());
        if (n <= 0) {
          break;
        }
        rest.remove_prefix(static_cast<std::size_t>(n));
      }
      for (int i = 0; i < 800 && !wait_for.empty() && read_text(out_path).find(wait_for) == std::string::npos; ++i) {
        std::this_thread::sleep_for(std::chrono::milliseconds{25});
      }
      ::close(write_fd);
    }};
    std::FILE* err = std::tmpfile();
    REQUIRE(in_fd >= 0);
    REQUIRE(out_fd >= 0);
    REQUIRE(err != nullptr);
    cli::McpIo io;
    io.in_fd = in_fd;
    io.out_fd = out_fd;
    io.err = err;
    io.preferences = preferences();
    io.terminal = false;
    io.handle_signals = false;
    Result result;
    result.status = cli::run_mcp(args, io);
    feeder.join();
    ::close(in_fd);
    ::close(out_fd);
    result.out = read_text(out_path);
    std::fflush(err);
    std::rewind(err);
    char buffer[4096];
    std::size_t n = 0;
    while ((n = std::fread(buffer, 1, sizeof buffer, err)) > 0) {
      result.err.append(buffer, n);
    }
    std::fclose(err);
    return result;
  }

  Result enable(std::string_view extra = {}) {
    const std::string project_dir = project().string();
    Args args{"enable", "--project", project_dir, "--yes"};
    if (!extra.empty()) {
      args.push_back(extra);
    }
    return run(args);
  }

 private:
  fs::path root_;
  std::optional<std::string> saved_home_;
};

constexpr std::string_view kInitialize =
    R"({"jsonrpc":"2.0","id":1,"method":"initialize","params":{"protocolVersion":"2025-06-18","capabilities":{},"clientInfo":{"name":"test-client","version":"1.0"}}})"
    "\n"
    R"({"jsonrpc":"2.0","method":"notifications/initialized"})"
    "\n";

}  // namespace

TEST_CASE("mcp as the first word dispatches to hefesto-cli mcp",
          "[cap:agent-mcp-server][req:Headless stdio server]") {
  CHECK(cli::is_mcp_command(Args{"mcp", "status"}));
  CHECK_FALSE(cli::is_mcp_command(Args{"-c", "mcp"}));
  CHECK_FALSE(cli::is_mcp_command(Args{}));
  CHECK(cli::usage_text().find("hefesto-cli mcp [enable|disable|status] --project <dir>") != std::string::npos);
  // Nothing else is parsed differently: `mcp` after an option is a script name.
  const auto parsed = cli::parse_args(Args{"--no-log", "mcp"});
  REQUIRE_FALSE(parsed.error);
  REQUIRE(parsed.options.sources.size() == 1);
  CHECK(parsed.options.sources[0].value == "mcp");
}

TEST_CASE("mcp options", HEADLESS_TAGS) {
  auto parsed = cli::parse_mcp_args(
      Args{"--project", "p", "--allow", "read,run", "--scratch", "--log-level=debug", "--trust-pdk", "sky130A"});
  REQUIRE_FALSE(parsed.error);
  CHECK(parsed.options.action == cli::McpAction::serve);
  CHECK(parsed.options.project == fs::path{"p"});
  CHECK(parsed.options.allow == std::set<std::string>{"read", "run"});
  CHECK(parsed.options.scratch);
  CHECK(parsed.options.log_level == "debug");
  CHECK(parsed.options.trust_pdk == std::vector<std::string>{"sky130A"});

  parsed = cli::parse_mcp_args(Args{"enable", "--project=p", "--classes", "read,edit", "--approve-without-asking",
                                    "--acknowledge-confidential", "--yes"});
  REQUIRE_FALSE(parsed.error);
  CHECK(parsed.options.action == cli::McpAction::enable);
  CHECK(parsed.options.classes == std::set<std::string>{"read", "edit"});

  CHECK(cli::parse_mcp_args(Args{"--allow", "read,root", "--project", "p"}).error);
  CHECK(cli::parse_mcp_args(Args{"--log-level", "loud", "--project", "p"}).error);
  CHECK(cli::parse_mcp_args(Args{"--scratch"}).error);                          // no --project
  CHECK(cli::parse_mcp_args(Args{"status", "--project", "p", "--scratch"}).error);  // server option
  CHECK(cli::parse_mcp_args(Args{"--project", "p", "--yes"}).error);            // enable option
  CHECK(cli::parse_mcp_args(Args{"--project", "p", "extra"}).error);
}

TEST_CASE("mcp usage errors and --attach exit 2", HEADLESS_TAGS) {
  McpFixture f;
  auto r = f.run(Args{"--bogus"});
  CHECK(r.status == 2);
  CHECK(r.err.find("CLI-USAGE-001") != std::string::npos);
  CHECK(r.out.empty());
  // --attach with no desktop session (HOME is the fixture's: no descriptor).
  r = f.run(Args{"--attach"});
  CHECK(r.status == 2);
  CHECK(r.err.find("MCP-ENDPOINT-005") != std::string::npos);
  CHECK(r.err.find("CORE-NOTIMPL-013") == std::string::npos);
  CHECK(r.out.empty());
  // --attach takes only --project.
  r = f.run(Args{"--attach", "--scratch"});
  CHECK(r.status == 2);
  CHECK(r.err.find("--attach takes only --project") != std::string::npos);
  r = f.run(Args{"--help"});
  CHECK(r.status == 0);
  CHECK(r.out.find("hefesto-cli mcp enable --project <dir>") != std::string::npos);
}

TEST_CASE("a missing project folder is a usage error (status 2)", HEADLESS_TAGS) {
  // Regression: --project on a folder that does not exist exited 1 although
  // the usage text says 2 for a usage error.
  McpFixture f;
  const std::string missing = (f.project() / "nonexistent").string();
  for (Args args : {Args{"--project", missing}, Args{"status", "--project", missing}}) {
    const auto r = f.run(args);
    CHECK(r.status == 2);
    CHECK(r.err.find("CLI-USAGE-001") != std::string::npos);
    CHECK(r.out.empty());
  }
}

TEST_CASE("the server does not start without the sandboxed file system", HEADLESS_TAGS) {
  // Regression: when the script prelude failed the sandbox was never
  // installed and agent commands used the plain file system.
  const auto refused = cli::require_tool_sandbox(nullptr);
  REQUIRE_FALSE(refused.ok());
  CHECK(refused.error().code == "CMD-INTERNAL-001");
  hefesto::platform::MemoryFileSystem files;
  CHECK(cli::require_tool_sandbox(&files).ok());
}

TEST_CASE("Not enabled", HEADLESS_TAGS) {
  McpFixture f;
  const std::string project = f.project().string();
  const auto r = f.run(Args{"--project", project}, kInitialize);
  CHECK(r.status == 2);
  CHECK(r.out.empty());
  CHECK(split_lines(r.err).size() == 1);  // exactly one line
  CHECK(r.err.find("MCP-SAFETY-001") != std::string::npos);
  CHECK(r.err.find("hefesto-cli mcp enable --project " + project) != std::string::npos);
}

TEST_CASE("an opt-in inside a downloaded project file is ignored", OPTIN_TAGS) {
  McpFixture f;
  const std::string key = f.project().generic_string();
  write_text(f.project() / "hefesto.project",
             R"({"format":"hefesto.project","version":1,"settings":{"mcp-allowed-classes":"read,edit,run",)"
             R"("mcp-optins":"{\")" + key + R"(\":{\"enabled\":true}}"}})");
  const std::string project = f.project().string();
  const auto r = f.run(Args{"--project", project});
  CHECK(r.status == 2);
  CHECK(r.err.find("MCP-SAFETY-001") != std::string::npos);
  CHECK(r.out.empty());
}

TEST_CASE("mcp enable, status and disable", OPTIN_TAGS) {
  McpFixture f;
  const std::string project = f.project().string();
  // Not a terminal and no --yes: nothing is written.
  auto r = f.run(Args{"enable", "--project", project});
  CHECK(r.status == 2);
  CHECK_FALSE(fs::exists(f.preferences()));
  r = f.enable("--classes=read,edit");
  CHECK(r.status == 0);
  CHECK(r.out.find("every cell of the project") != std::string::npos);  // the data a client can read
  const std::string prefs = read_text(f.preferences());
  CHECK(prefs.find("mcp-optins") != std::string::npos);
  CHECK_FALSE(fs::exists(f.project() / "hefesto.project"));  // never written into the project
  r = f.run(Args{"status", "--project", project});
  CHECK(r.status == 0);
  CHECK(r.out.find("mcp: enabled") != std::string::npos);
  CHECK(r.out.find("classes: read,edit") != std::string::npos);
  CHECK(r.out.find("server start: allowed") != std::string::npos);
  r = f.run(Args{"disable", "--project", project});
  CHECK(r.status == 0);
  r = f.run(Args{"status", "--project", project});
  CHECK(r.out.find("mcp: disabled") != std::string::npos);
  CHECK(r.out.find("MCP-SAFETY-001") != std::string::npos);
  // A missing project folder is a usage error (status 2, as the usage text says).
  r = f.run(Args{"status", "--project", (f.project() / "nope").string()});
  CHECK(r.status == 2);
}

TEST_CASE("Confidential without acknowledgment (CLI)",
          "[cap:agent-mcp-server][req:Confidential projects]"
          "[cap:agent-model-providers][req:Disabled by default, per-project opt-in]") {
  McpFixture f;
  write_text(f.project() / "hefesto.project",
             R"({"format":"hefesto.project","version":1,"settings":{"confidential":"true"}})");
  const std::string project = f.project().string();
  REQUIRE(f.enable().status == 0);
  auto r = f.run(Args{"--project", project});
  CHECK(r.status == 2);
  CHECK(r.out.empty());
  CHECK(r.err.find("MCP-SAFETY-002") != std::string::npos);
  CHECK(r.err.find("--acknowledge-confidential") != std::string::npos);
  REQUIRE(f.enable("--acknowledge-confidential").status == 0);
  r = f.run(Args{"status", "--project", project});
  CHECK(r.out.find("confidential: yes (acknowledged: yes)") != std::string::npos);
  CHECK(r.out.find("server start: allowed") != std::string::npos);
}

namespace {

// A project pinned to sky130A (the PDK need not be installed: the mark is
// decided before any session starts) and the user's pdk-confidential setting.
void pin_sky130a(const McpFixture& f, const std::string& marks) {
  write_text(f.project() / "hefesto.project",
             R"({"format":"hefesto.project","version":1,"pdk":{"family":"sky130","variant":"sky130A",)"
             R"("version":"0123456789abcdef0123456789abcdef01234567","libraries":[]}})");
  nlohmann::json prefs = nlohmann::json::parse(read_text(f.preferences()));
  prefs["pdk-confidential"] = marks;
  write_text(f.preferences(), prefs.dump());
}

}  // namespace

TEST_CASE("Confidential projects: a PDK marked by the user (CLI)", "[cap:agent-mcp-server][req:Confidential projects]") {
  McpFixture f;
  const std::string project = f.project().string();
  REQUIRE(f.enable().status == 0);
  pin_sky130a(f, R"({"sky130A":true})");
  auto r = f.run(Args{"--project", project});
  CHECK(r.status == 2);
  CHECK(r.out.empty());
  CHECK(r.err.find("MCP-SAFETY-002") != std::string::npos);
  REQUIRE(f.enable("--acknowledge-confidential").status == 0);
  r = f.run(Args{"status", "--project", project});
  CHECK(r.out.find("confidential: yes (acknowledged: yes)") != std::string::npos);
  CHECK(r.out.find("server start: allowed") != std::string::npos);
  // The user clears the mark: the project is no longer confidential.
  pin_sky130a(f, R"({"sky130A":false})");
  r = f.run(Args{"status", "--project", project});
  CHECK(r.out.find("confidential: no") != std::string::npos);
}

TEST_CASE("Confidential projects: a malformed pdk-confidential setting marks nothing (CLI)",
          "[cap:agent-mcp-server][req:Confidential projects]") {
  McpFixture f;
  const std::string project = f.project().string();
  REQUIRE(f.enable().status == 0);
  pin_sky130a(f, "{not json");
  const auto r = f.run(Args{"status", "--project", project});
  CHECK(r.status == 0);
  CHECK(r.out.find("confidential: no") != std::string::npos);
  auto loaded = cli::load_mcp_project(f.project(), f.preferences());
  REQUIRE(loaded.ok());
  CHECK_FALSE(loaded.value().confidential);
  CHECK(loaded.value().pdk_names == std::vector<std::string>{"sky130A", "sky130"});
  REQUIRE(loaded.value().pdk_mark_warning);
  CHECK(loaded.value().pdk_mark_warning->code == "APP-SETTINGS-001");
}

TEST_CASE("project settings that disable the server refuse it", OPTIN_TAGS) {
  McpFixture f;
  write_text(f.project() / "hefesto.project",
             R"({"format":"hefesto.project","version":1,"settings":{"mcp-disabled":"on"}})");
  REQUIRE(f.enable().status == 0);
  const auto r = f.run(Args{"--project", f.project().string()});
  CHECK(r.status == 2);
  CHECK(r.err.find("MCP-SAFETY-003") != std::string::npos);
}

TEST_CASE("audit log not writable refuses the start", "[cap:agent-mcp-server][req:Audit log and provenance]") {
  McpFixture f;
  REQUIRE(f.enable().status == 0);
  write_text(f.project() / ".hefesto" / "mcp", "a file where the audit folder goes");
  const auto r = f.run(Args{"--project", f.project().string()}, kInitialize);
  CHECK(r.status == 2);
  CHECK(r.out.empty());
  CHECK(r.err.find("MCP-SAFETY-004") != std::string::npos);
}

TEST_CASE("Clean end of input", HEADLESS_TAGS) {
  McpFixture f;
  REQUIRE(f.enable().status == 0);
  // A local startup file that prints: its output must not reach the MCP stream.
  write_text(f.project() / ".magicrc", "puts \"noise from a startup file\"\n");
  std::string input{kInitialize};
  input += R"({"jsonrpc":"2.0","id":2,"method":"tools/list"})" "\n";
  input += R"({"jsonrpc":"2.0","id":3,"method":"ping"})" "\n";
  const auto r = f.run(Args{"--project", f.project().string()}, input);
  CHECK(r.status == 0);
  const auto lines = split_lines(r.out);
  REQUIRE(lines.size() >= 3);
  for (const auto& line : lines) {
    const auto message = nlohmann::json::parse(line, nullptr, false);
    REQUIRE_FALSE(message.is_discarded());
    CHECK(message["jsonrpc"] == "2.0");
  }
  CHECK(r.out.find("noise") == std::string::npos);
  // A plain folder of cells (no hefesto.project) is a project too.
  CHECK(r.out.find("APP-PROJECT-002") == std::string::npos);
  const auto init = nlohmann::json::parse(lines.front());
  CHECK(init["id"] == 1);
  CHECK(init["result"]["protocolVersion"] == "2025-06-18");
  // The audit log records the session and, at exit, the discarded cells.
  const fs::path audit = f.project() / ".hefesto" / "mcp" / "audit";
  REQUIRE(fs::exists(audit));
  std::string records;
  for (const auto& entry : fs::directory_iterator(audit)) {
    records += read_text(entry.path());
  }
  CHECK(records.find("\"session-start\"") != std::string::npos);
  CHECK(records.find("\"cells_discarded\"") != std::string::npos);
}

TEST_CASE("Headless scratch save through hefesto-cli mcp", "[cap:agent-mcp-server][req:Scratch-session isolation]") {
  McpFixture f;
  REQUIRE(f.enable("--classes=read,edit").status == 0);
  write_text(f.project() / "lib" / "inv.mag", "original\n");
  std::string input{kInitialize};
  input += R"({"jsonrpc":"2.0","id":2,"method":"tools/call","params":{"name":"new_cell","arguments":{"cell":"inv"}}})" "\n";
  input += R"({"jsonrpc":"2.0","id":3,"method":"tools/call","params":{"name":"save_cell","arguments":{"cell":"inv","path":"lib/inv.mag","overwrite":true}}})" "\n";
  const auto r = f.run(Args{"--project", f.project().string(), "--scratch"}, input, R"("id":3,)");
  CHECK(r.status == 0);
  CHECK(r.out.find("scratch") != std::string::npos);  // the instructions say where files go
  CHECK(read_text(f.project() / "lib" / "inv.mag") == "original\n");
  std::vector<fs::path> saved;
  for (const auto& entry : fs::recursive_directory_iterator(f.project() / ".hefesto" / "mcp" / "scratch")) {
    if (entry.path().filename() == "inv.mag") {
      saved.push_back(entry.path());
    }
  }
  REQUIRE(saved.size() == 1);
  CHECK(saved.front().parent_path().filename() == "lib");
  // The saved cell carries the provenance property of the call that made it.
  const std::string text = read_text(saved.front());
  INFO(r.out);
  CHECK(text.find("string HEFESTO_agent v1:client=test-client;session=") != std::string::npos);
}

TEST_CASE("the project's narrowing reaches tools/list", OPTIN_TAGS) {
  McpFixture f;
  write_text(f.project() / "hefesto.project",
             R"({"format":"hefesto.project","version":1,"settings":{"mcp-allowed-classes":"read"}})");
  REQUIRE(f.enable("--classes=read,edit,run").status == 0);
  std::string input{kInitialize};
  input += R"({"jsonrpc":"2.0","id":2,"method":"tools/list"})" "\n";
  input += R"({"jsonrpc":"2.0","id":3,"method":"tools/call","params":{"name":"new_cell","arguments":{"cell":"x"}}})" "\n";
  const auto r = f.run(Args{"--project", f.project().string()}, input, R"("id":3,)");
  CHECK(r.status == 0);
  nlohmann::json list;
  nlohmann::json call;
  for (const auto& line : split_lines(r.out)) {
    const auto message = nlohmann::json::parse(line);
    if (message.contains("id") && message["id"] == 2) {
      list = message;
    } else if (message.contains("id") && message["id"] == 3) {
      call = message;
    }
  }
  REQUIRE(list.contains("result"));
  REQUIRE_FALSE(list["result"]["tools"].empty());
  for (const auto& tool : list["result"]["tools"]) {
    CHECK(tool["annotations"]["readOnlyHint"] == true);
    CHECK(tool["name"] != "paint");
  }
  REQUIRE(call.contains("result"));
  CHECK(call["result"]["isError"] == true);
  CHECK(call["result"]["structuredContent"]["diagnostics"][0]["code"] == "MCP-TOOL-004");
}

TEST_CASE("the stdio transport reads chunks and wakes on close_input", HEADLESS_TAGS) {
  int in[2] = {-1, -1};
  int out[2] = {-1, -1};
  REQUIRE(::pipe(in) == 0);
  REQUIRE(::pipe(out) == 0);
  cli::StdioTransport transport{in[0], out[1]};
  REQUIRE(::write(in[1], "abc\n", 4) == 4);
  CHECK(transport.read_chunk() == std::optional<std::string>{"abc\n"});
  transport.write_line("{\"jsonrpc\":\"2.0\"}\n");
  char buffer[64] = {};
  CHECK(::read(out[0], buffer, sizeof buffer) == 18);
  // A blocked read returns end of input once the input is closed (signals).
  std::thread closer{[&transport] {
    std::this_thread::sleep_for(std::chrono::milliseconds{50});
    transport.close_input();
  }};
  CHECK_FALSE(transport.read_chunk().has_value());
  closer.join();
  CHECK(transport.input_closed());
  // End of file is end of input too.
  cli::StdioTransport eof{in[0], out[1]};
  ::close(in[1]);
  CHECK_FALSE(eof.read_chunk().has_value());
  for (const int fd : {in[0], out[0], out[1]}) {
    ::close(fd);
  }
}

TEST_CASE("SIGTERM ends the server with status 0", HEADLESS_TAGS) {
  McpFixture f;
  REQUIRE(f.enable().status == 0);
  int in[2] = {-1, -1};
  REQUIRE(::pipe(in) == 0);
  const fs::path out_path = f.project().parent_path() / "signal-out.txt";
  const int out_fd = ::open(out_path.c_str(), O_WRONLY | O_CREAT | O_TRUNC, 0600);
  REQUIRE(out_fd >= 0);
  cli::McpIo io;
  io.in_fd = in[0];
  io.out_fd = out_fd;
  io.err = stderr;
  io.preferences = f.preferences();
  io.handle_signals = true;
  const std::string project = f.project().string();
  int status = -1;
  std::thread server{[&] {
    status = cli::run_mcp(Args{"--project", project}, io);
    // The session's interpreter lived on this thread (hefesto-cli runs it on
    // the main thread, whose Tcl data Tcl frees itself).
    hefesto::script::release_thread_tcl_state();
  }};
  const std::string init{kInitialize};
  REQUIRE(::write(in[1], init.data(), init.size()) == static_cast<ssize_t>(init.size()));
  for (int i = 0; i < 400 && read_text(out_path).empty(); ++i) {
    std::this_thread::sleep_for(std::chrono::milliseconds{25});
  }
  REQUIRE_FALSE(read_text(out_path).empty());  // initialized: the handlers are installed
  REQUIRE(::kill(::getpid(), SIGTERM) == 0);
  server.join();
  ::close(in[1]);
  ::close(in[0]);
  ::close(out_fd);
  CHECK(status == 0);
  std::string records;
  for (const auto& entry : fs::directory_iterator(f.project() / ".hefesto" / "mcp" / "audit")) {
    records += read_text(entry.path());
  }
  CHECK(records.find("\"reason\":\"signal\"") != std::string::npos);
}
