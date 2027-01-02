// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors

#include <catch2/catch_test_macros.hpp>

#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <optional>
#include <random>
#include <sstream>
#include <string>
#include <string_view>
#include <vector>

#include "app.hpp"
#include "hefesto/platform_posix/executable.hpp"
#include "hefesto/platform_posix/process_runner.hpp"
#include "options.hpp"

#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>

namespace cli = hefesto::cli;
using Args = std::vector<std::string_view>;

#define CLI_TAGS "[cap:hefesto-architecture][req:Headless command-line tool]"
#define PRESENTATION_TAGS "[cap:hefesto-diagnostics][req:Diagnostic presentation and logging]"
#define SERVICES_TAGS "[cap:hefesto-architecture][req:Platform services abstraction]"

namespace {

// Startup prints the technology in use once, after the command-line files,
// whatever supplied it; with none given it is the built-in minimum
// (scripting-pdk-integration "Script-host startup sequence" step 12): on
// stdout in Magic's console format, as an APP-TECH-002 note on stderr
// otherwise.
constexpr std::string_view kMinimumTechMagic = "Using technology \"minimum\", version 0.0\n";
constexpr std::string_view kMinimumTechText = "info: APP-TECH-002: Using technology \"minimum\", version 0.0\n";
constexpr std::string_view kMinimumTechJson =
    "{\"severity\":\"info\",\"code\":\"APP-TECH-002\",\"text\":\"Using technology \\\"minimum\\\", version 0.0\","
    "\"location\":null,\"related\":null}\n";

std::string slurp(std::FILE* f) {
  std::fflush(f);
  std::rewind(f);
  std::string text;
  char buffer[4096];
  std::size_t n = 0;
  while ((n = std::fread(buffer, 1, sizeof buffer, f)) > 0) {
    text.append(buffer, n);
  }
  return text;
}

struct Run {
  int status;
  std::string out;
  std::string err;
};

Run run_cli(Args args) {
  std::FILE* out = std::tmpfile();
  std::FILE* err = std::tmpfile();
  REQUIRE(out != nullptr);
  REQUIRE(err != nullptr);
  const int status = cli::run(args, out, err);
  Run r{status, slurp(out), slurp(err)};
  std::fclose(out);
  std::fclose(err);
  return r;
}

class ScratchDir {
 public:
  ScratchDir() {
    std::random_device rd;
    path_ = std::filesystem::temp_directory_path() / ("hefesto-cli-test-" + std::to_string(rd()));
    std::filesystem::create_directories(path_);
  }
  ScratchDir(const ScratchDir&) = delete;
  ScratchDir& operator=(const ScratchDir&) = delete;
  ~ScratchDir() {
    std::error_code ec;
    std::filesystem::remove_all(path_, ec);
  }
  [[nodiscard]] std::string str() const { return path_.string(); }
  [[nodiscard]] const std::filesystem::path& path() const { return path_; }

 private:
  std::filesystem::path path_;
};

std::string read_file(const std::filesystem::path& p) {
  std::ifstream in(p);
  std::stringstream s;
  s << in.rdbuf();
  return s.str();
}

}  // namespace

TEST_CASE("argument parsing", CLI_TAGS) {
  const Args args = {"-T", "sky130A", "-c", "echo a", "run.tcl", "--diagnostics=json", "--log-dir", "/tmp/x", "-",
                     "--", "-weird.tcl"};
  const auto parsed = cli::parse_args(args);
  REQUIRE_FALSE(parsed.error.has_value());
  const auto& o = parsed.options;
  CHECK(o.tech == "sky130A");
  CHECK(o.diagnostics == hefesto::diag::Format::json);
  CHECK(o.log_dir == std::filesystem::path{"/tmp/x"});
  using Kind = cli::ScriptSource::Kind;
  CHECK(o.sources == std::vector<cli::ScriptSource>{{Kind::inline_text, "echo a"},
                                                    {Kind::file, "run.tcl"},
                                                    {Kind::standard_input, "-"},
                                                    {Kind::file, "-weird.tcl"}});
  CHECK(cli::parse_args(Args{"--diagnostics", "text"}).options.diagnostics == hefesto::diag::Format::text);
  CHECK(cli::parse_args(Args{"--diagnostics=xml"}).error.has_value());
  CHECK(cli::parse_args(Args{"-c"}).error.has_value());
  CHECK(cli::parse_args(Args{"--frobnicate"}).error.has_value());
}

TEST_CASE("exit status: 0 success, 1 command failure, 2 usage", CLI_TAGS) {
  CHECK(run_cli({"--no-log", "-c", "echo hi; version"}).status == cli::kExitOk);
  CHECK(run_cli({"--no-log", "-c", "nosuch"}).status == cli::kExitFailure);
  CHECK(run_cli({"--no-log", "-c", "echo \"open"}).status == cli::kExitFailure);
  CHECK(run_cli({"--no-log", "/nonexistent/script.tcl"}).status == cli::kExitFailure);
  CHECK(run_cli({"--bogus"}).status == cli::kExitUsage);
  CHECK(run_cli({"--version"}).status == cli::kExitOk);
}

// -c text is Tcl: each complete command's non-empty result is printed, and a
// Tcl error stops it like `source` (m4-scripting tasks.md 13.2).
TEST_CASE("results go to stdout, diagnostics to stderr", PRESENTATION_TAGS) {
  const Run r = run_cli({"--no-log", "-c", "echo hello\nsetting get magic-compat\nnosuch\necho never"});
  CHECK(r.out == "hello\non\n");
  CHECK(r.err == std::string{kMinimumTechText} + "error: SCRIPT-TCL-001: invalid command name \"nosuch\" at -c:3\n");
}

TEST_CASE("JSON diagnostics option prints JSON lines", PRESENTATION_TAGS) {
  const Run r = run_cli({"--no-log", "--diagnostics=json", "-c", "nosuch"});
  CHECK(r.err == std::string{kMinimumTechJson} +
                     "{\"severity\":\"error\",\"code\":\"SCRIPT-TCL-001\","
                     "\"text\":\"invalid command name \\\"nosuch\\\"\","
                     "\"location\":{\"file\":\"-c\",\"line\":1},\"related\":null}\n");
}

TEST_CASE("Magic console diagnostics print each script command's result like puts", PRESENTATION_TAGS) {
  const Run r = run_cli({"--no-log", "--diagnostics=magic", "-c",
                         "puts [setting get magic-compat]\ncatch {nosuch} result; puts $result\nnosuch\nputs never"});
  // An unknown command is a Tcl error: its message is the result. The reference lines catch it
  // (`catch {cmd} result; puts $result`, Q-UI-41); an uncaught one stops -c and prints its message.
  CHECK(r.out == std::string{kMinimumTechMagic} + "on\ninvalid command name \"nosuch\"\n");
  CHECK(r.err == "invalid command name \"nosuch\"\n");
  CHECK(cli::parse_args(Args{"--diagnostics=magic"}).options.diagnostics == hefesto::diag::Format::magic);
}

// Regression (TECH-G41): an ordinary command error is TxError text on stderr
// and the Tcl result stays empty, so `puts` prints an empty line on stdout.
TEST_CASE("Magic console prints an ordinary command error on stderr and an empty result", PRESENTATION_TAGS) {
  const Run r = run_cli({"--no-log", "--diagnostics=magic", "-c",
                         "catch {tech foo} result; puts <$result>\ncatch {tech la} result; puts <$result>\nputs after"});
  CHECK(r.out == std::string{kMinimumTechMagic} + "<>\n<>\nafter\n");
  CHECK(r.err ==
        "\"foo\" isn't a valid tech option.  Type \":tech help\" for help.\n"
        "Ambiguous techinfo option: \"la\"\n  Type \":tech help\" for help.\n");
}

// Regression (TECH-G01/G31): Magic's Tcl `tech load` sets an explicit result
// on failure (no period, trailing LF) and prints no TxError line for it.
TEST_CASE("Magic console prints the tech load failure result on stdout", PRESENTATION_TAGS) {
  const ScratchDir dir;
  {
    std::ofstream bad(dir.path() / "bad.tech");
    bad << "tech\n  format 35\n  bad\nend\n";  // no planes section: the full load fails
  }
  const std::string missing = (dir.path() / "nothere").string();
  const std::string broken = (dir.path() / "bad").string();
  const Run r = run_cli({"--no-log", "--diagnostics=magic", "-c",
                         "catch {tech load " + missing + " -noprompt} result; puts $result\n" +
                             "catch {tech load " + broken + " -noprompt} result; puts $result"});
  CHECK(r.out == std::string{kMinimumTechMagic} +
                     "Technology file does not exist or is not readable\n\n"
                     "Error in loading technology file\n\n");
  CHECK(r.err.find("Could not find file '" + missing + ".tech' in any of these directories:") == 0);
  CHECK(r.err.find("does not exist or is not readable") == std::string::npos);
  CHECK(r.err.find("Error in loading") == std::string::npos);
}

// Regression for the M1 migration: -T used to only record the technology
// (CLI-TECH-001); it now loads it at startup and a failure is a warning.
TEST_CASE("the tech option loads the technology at startup", "[cap:app-startup][req:Startup file order]") {
  const Run r = run_cli({"--no-log", "-T", "no_such_technology", "-c", "echo ok; tech name"});
  CHECK(r.status == cli::kExitOk);  // startup continues with the minimum technology
  CHECK(r.out == "ok\nminimum\n");
  CHECK(r.err.find("CLI-TECH-001") == std::string::npos);
  CHECK(r.err.find("warning: APP-TECH-001: Failed to load technology \"no_such_technology\"") != std::string::npos);
}

TEST_CASE("layout files on the command line are startup file arguments",
          "[cap:app-startup][req:Command-line file arguments]") {
  const auto parsed = cli::parse_args(Args{"inv.mag", "run.tcl", "top.GDS", "x.lef", "dir.mag/script"});
  REQUIRE_FALSE(parsed.error.has_value());
  CHECK(parsed.options.files == std::vector<std::string>{"inv.mag", "top.GDS", "x.lef"});
  REQUIRE(parsed.options.sources.size() == 2);
  CHECK(parsed.options.sources[1].value == "dir.mag/script");
  const Run r = run_cli({"--no-log", "/nonexistent/inv.mag", "-c", "echo after"});
  CHECK(r.out == "after\n");
  CHECK(r.err.find("Loading \"/nonexistent/inv\" from command line.") != std::string::npos);
}

TEST_CASE("the magic option takes Magic's command line", "[cap:app-startup][req:Command-line options]") {
  const auto parsed = cli::parse_args(Args{"--no-log", "--magic", "-dnull", "-noconsole", "-T", "scmos", "a.mag"});
  REQUIRE_FALSE(parsed.error.has_value());
  CHECK(parsed.options.magic_mode);
  CHECK(parsed.options.magic_args == std::vector<std::string>{"-dnull", "-noconsole", "-T", "scmos", "a.mag"});
  const Run unknown = run_cli({"--no-log", "--magic", "-x"});
  CHECK(unknown.status == 1);
  CHECK(unknown.err.starts_with("Unknown option: '-x'\nUsage:  magic"));
  const Run display = run_cli({"--no-log", "--magic", "-d", "FOO"});
  CHECK(display.status == 1);
  CHECK(display.err.find("Use '-d NULL' if you don't need graphics.") != std::string::npos);
  // Magic's script host passes `-T` with the empty string (`lindex` past the
  // end), so Magic 8.3.694's Tcl build fails to load technology "" and
  // starts with "minimum" (checked with `magic -dnull -noconsole -T`).
  const Run missing = run_cli({"--no-log", "-c", "tech name", "--magic", "-dnull", "-noconsole", "-T"});
  CHECK(missing.status == 0);
  CHECK(missing.err.find("Failed to load technology \"\"") != std::string::npos);
  CHECK(missing.out == "minimum\n");
  const Run ok = run_cli({"--no-log", "-c", "tech name", "--magic", "-dnull", "-noconsole"});
  CHECK(ok.status == 0);
  CHECK(ok.out == "minimum\n");
}

// Regression (SCRIPT-AUX-03, SCRIPT-PDK-03, SCRIPT-API-23): Magic's launcher
// gives the batch interpreter `argv`, `argc` and `batch_mode`, and its Tcl
// build has no readline `history` command, so `history` is Tcl's.
TEST_CASE("the magic option starts the interpreter as Magic's launcher does",
          "[cap:scripting-auxiliary-tools][req:Interpreter launchers]") {
  const Run r = run_cli({"--no-log", "-c", "puts [list $batch_mode $argc $argv [info commands ::magic::history]]",
                         "--magic", "-dnull", "-noconsole", "-norc"});
  CHECK(r.status == 0);
  CHECK(r.out == "true 4 {-nowrapper -dnull -noconsole -norc} {}\n");
}

TEST_CASE("the version option names the Magic compatibility version", "[cap:app-startup][req:Tcl launcher options]") {
  const Run r = run_cli({"--version"});
  CHECK(r.status == 0);
  CHECK(r.out.find("(Magic 8.3.694 compatible)") != std::string::npos);
}

// The script host's table (scripting-pdk-integration "Command-line options in
// the script host", Q-SCRIPT-37) decides Magic's command line in --magic
// mode; outputs checked against Magic 8.3.694's `magic -dnull -noconsole ...`.
TEST_CASE("the magic option classifies its words with the script host's table",
          "[cap:scripting-pdk-integration][req:Command-line options in the script host]") {
  const Run version = run_cli({"--no-log", "--magic", "-dnull", "-noconsole", "-T", "scmos", "--version", "late"});
  CHECK(version.status == 0);
  CHECK(version.out == "8.3.694\n");
  const Run commit = run_cli({"--no-log", "--magic", "-dnull", "--commit"});
  CHECK(commit.status == 0);
  CHECK(commit.out == "fc5daa9e2856b89a0a3056f296ded1fd4474e39e\n");
  const Run prefix = run_cli({"--no-log", "--magic", "--prefix"});
  CHECK(prefix.status == 0);
  CHECK(prefix.err.empty());
  // `-nowrapper` is the script host's and never reaches the engine's parser.
  const Run nowrapper = run_cli({"--no-log", "-c", "tech name", "--magic", "-dnull", "-noconsole", "-nowrapper"});
  CHECK(nowrapper.status == 0);
  CHECK(nowrapper.out == "minimum\n");
  // `^-n*` passes an unknown option to the engine, which rejects it.
  const Run unknown = run_cli({"--no-log", "--magic", "-dnull", "-zz"});
  CHECK(unknown.status == 1);
  CHECK(unknown.err.starts_with("Unknown option: '-zz'"));
}

TEST_CASE("session settings from the command line", "[cap:hefesto-settings][req:Layered settings resolution]") {
  CHECK(cli::parse_args(Args{"--setting", "units=microns"}).options.settings ==
        std::vector<std::pair<std::string, std::string>>{{"units", "microns"}});
  CHECK(cli::parse_args(Args{"--setting", "novalue"}).error.has_value());
  const Run r = run_cli({"--no-log", "--setting", "magic-compat=off", "-c", "setting get magic-compat"});
  CHECK(r.out == "off\n");
}

TEST_CASE("script files run in order and quit stops the run", CLI_TAGS) {
  ScratchDir dir;
  const auto script = dir.path() / "run.tcl";
  std::ofstream(script) << "# a comment\necho one\nquit\necho never\n";
  const std::string path = script.string();
  const Run r = run_cli({"--no-log", "-c", "echo zero", path, "-c", "echo after"});
  CHECK(r.status == cli::kExitOk);
  CHECK(r.out == "zero\none\n");
}

TEST_CASE("quit ends the session with its exit status", "[cap:app-startup][req:quit command and exit status]") {
  const Run three = run_cli({"--no-log", "-c", "echo before; quit 3 -noprompt; echo never"});
  CHECK(three.status == 3);
  CHECK(three.out == "before\n");
  // A bad status cancels the quit: the script goes on and the run fails.
  const Run bad = run_cli({"--no-log", "-c", "quit 300; echo still"});
  CHECK(bad.status == cli::kExitFailure);
  CHECK(bad.out == "still\n");
  CHECK(bad.err.find("Invalid exit_status: 300") != std::string::npos);
  CHECK(bad.err.find("Usage: quit [exit_status] [-noprompt]") != std::string::npos);
  // A plain quit keeps the failure status of an earlier command.
  CHECK(run_cli({"--no-log", "-c", "nosuch; quit"}).status == cli::kExitFailure);
}

TEST_CASE("headless mode takes a command script from a file argument",
          "[cap:app-startup][req:Batch and headless operation]") {
  ScratchDir dir;
  const auto script = dir.path() / "batch.tcl";
  std::ofstream(script) << "box 0 0 10 10\nbox\nquit -noprompt\necho never\n";
  const std::string path = script.string();
  const Run r = run_cli({"--no-log", "--magic", "-dnull", "-noconsole", path});
  INFO(r.err);
  CHECK(r.status == cli::kExitOk);
  CHECK(r.out.find("never") == std::string::npos);
  // The null display draws nothing but the box is set in the startup window.
  CHECK(r.err.find("Root cell box:") != std::string::npos);
  CHECK(r.err.find("10 x 10") != std::string::npos);
}

TEST_CASE("a failing command fails the run but the script continues", CLI_TAGS) {
  const Run r = run_cli({"--no-log", "-c", "setting set nope on; echo still"});
  CHECK(r.status == cli::kExitFailure);
  CHECK(r.out == "still\n");
  CHECK(r.err.find("SETTINGS-NAME-001") != std::string::npos);
}

// Regression: reading a directory used to "succeed" with an empty script.
TEST_CASE("a directory given as a script file fails the run", CLI_TAGS) {
  ScratchDir dir;
  const Run r = run_cli({"--no-log", dir.str()});
  CHECK(r.status == cli::kExitFailure);
  CHECK(r.err.find("CLI-SCRIPT-001") != std::string::npos);
  CHECK(r.err.find("PLATFORM-IO-001") == std::string::npos);  // folded into the CLI diagnostic text
  CHECK(r.err.find("not a regular file") != std::string::npos);
}

// Regression: the usage error was an ordinary failure, so the script went on.
TEST_CASE("hefesto::strict with a bad argument stops the script", "[cap:hefesto-diagnostics][req:Script strict mode switch]") {
  const Run r = run_cli({"--no-log", "-c", "hefesto::strict maybe; echo continued"});
  CHECK(r.status == cli::kExitFailure);
  CHECK(r.out.empty());
  CHECK(r.err.find("CMD-USAGE-001") != std::string::npos);
}

TEST_CASE("each session keeps a rotating log in the app storage", PRESENTATION_TAGS) {
  ScratchDir dir;
  const std::string log_dir = (dir.path() / "logs").string();
  const Run r = run_cli({"--log-dir", log_dir, "-c", "setting get magic-compat; nosuch"});
  CHECK(r.status == cli::kExitFailure);
  const std::string log = read_file(dir.path() / "logs" / "hefesto-cli.log");
  CHECK(log.find("info session start hefesto-cli") != std::string::npos);
  // Through Tcl, with the origin of -c text: typed by the user (security finding S-01).
  CHECK(log.find("info cmd[cli] setting get magic-compat -> ok") != std::string::npos);
  CHECK(log.find("error error: SCRIPT-TCL-001") != std::string::npos);
  CHECK(log.find("info session end exit=1") != std::string::npos);
}

TEST_CASE("an unwritable log directory is a warning, not a failure", PRESENTATION_TAGS) {
  ScratchDir dir;
  std::ofstream(dir.path() / "file") << "x";
  const std::string bad = (dir.path() / "file" / "logs").string();
  const Run r = run_cli({"--log-dir", bad, "-c", "echo ok"});
  CHECK(r.status == cli::kExitOk);
  CHECK(r.err.find("warning: CLI-LOG-001") == 0);
}

TEST_CASE("help and diagnostic-codes options", CLI_TAGS) {
  CHECK(run_cli({"--help"}).out.find("usage: hefesto-cli") == 0);
  CHECK(run_cli({"--diagnostic-codes"}).out.find("| `CMD-DISPATCH-001` | error |") != std::string::npos);
}

TEST_CASE("POSIX process runner", SERVICES_TAGS) {
  hefesto::platform_posix::PosixProcessRunner runner;
  CHECK(runner.supported());
  const auto ok = runner.run({.program = "sh", .args = {"-c", "cat; echo err >&2; exit 3"}, .working_directory = {},
                              .stdin_data = "piped\n"});
  REQUIRE(ok.ok());
  CHECK(ok.value().exit_code == 3);
  CHECK(ok.value().stdout_data == "piped\n");
  CHECK(ok.value().stderr_data == "err\n");

  const auto pwd = runner.run({.program = "pwd", .args = {}, .working_directory = std::filesystem::path{"/"},
                               .stdin_data = {}});
  REQUIRE(pwd.ok());
  CHECK(pwd.value().stdout_data == "/\n");

  const auto missing = runner.run({.program = "hefesto-no-such-program", .args = {}, .working_directory = {},
                                   .stdin_data = {}});
  REQUIRE_FALSE(missing.ok());
  CHECK(missing.error().code == "PLATFORM-PROCESS-001");
}

// Regression: pipe fds were not close-on-exec. Each child kept extra copies of
// its own pipe ends besides 0-2, and a child spawned by another thread could
// inherit (and hold open) another run's write ends, so that run never saw EOF.
namespace {
// Pipes above fd 2 that this test process already holds without close-on-exec
// (inherited from CTest or the sanitizer runtime). A child inherits these
// regardless of the runner, so they are the baseline.
int inheritable_pipe_count() {
  int count = 0;
  const long max_fd = ::sysconf(_SC_OPEN_MAX);
  for (int fd = 3; fd < max_fd && fd < 4096; ++fd) {
    struct stat st {};
    const int flags = ::fcntl(fd, F_GETFD);
    if (flags != -1 && (flags & FD_CLOEXEC) == 0 && ::fstat(fd, &st) == 0 && S_ISFIFO(st.st_mode)) {
      ++count;
    }
  }
  return count;
}
}  // namespace

TEST_CASE("POSIX process runner: children inherit no pipe fds besides 0, 1 and 2", SERVICES_TAGS) {
  hefesto::platform_posix::PosixProcessRunner runner;
  const std::string baseline = std::to_string(inheritable_pipe_count()) + "\n";
  const char* script =
      "n=0; for f in /dev/fd/*; do case $f in /dev/fd/0|/dev/fd/1|/dev/fd/2) ;; "
      "*) if [ -p \"$f\" ]; then n=$((n+1)); fi ;; esac; done; echo $n";
  const auto r = runner.run({.program = "sh", .args = {"-c", script}, .working_directory = {}, .stdin_data = {}});
  REQUIRE(r.ok());
  CHECK(r.value().stdout_data == baseline);
}

// Regression (golden UI-G-001..004, Q-UI-41): script and -c lines need the exact command name.
TEST_CASE("the CLI resolves command names exactly, like Magic's Tcl build",
          "[cap:ui-command-dispatch][req:Command name lookup][golden:UI-G-004]") {
  const Run r = run_cli({"--no-log", "--diagnostics=magic", "-c",
                         "catch {vers} r; puts $r\ncatch {VERSION} r; puts $r\nputs [magic::echo ok]"});
  CHECK(r.out ==
        std::string{kMinimumTechMagic} + "invalid command name \"vers\"\ninvalid command name \"VERSION\"\nok\n");
  CHECK(r.err.empty());
}

// Regression (golden UI-G-060, UI-G-081, Q-UI-43): with no `setpoint`, each script command has the
// point at screen (100, 100) of the window under it, as Magic's null display gives every command.
TEST_CASE("the CLI gives script commands Magic's default point (100, 100)",
          "[cap:ui-command-dispatch][req:pushbutton and setpoint][golden:UI-G-081]") {
  const Run r = run_cli({"--no-log", "--diagnostics=magic", "-c", "load x\nsetpoint\n*winddebug\nbox\n*winddebug"});
  CHECK(r.out.find("100 100 ") != std::string::npos);
  CHECK(r.out.find("Sending command:\n 'box' at (100, 100)\n") != std::string::npos);
  CHECK(r.out.find("Sending command:\n '*winddebug' at (100, 100)\n") != std::string::npos);
}

// Regression (round 3 review): when the default point (100, 100) falls on a window's chrome (here the
// frame of a layout window opened at 95..400), Magic sends the command to the `*window` client
// (windSend.c), so a layout command such as `box` fails quietly with an empty result.
TEST_CASE("a default point on a window's chrome sends the command to the window client",
          "[cap:ui-command-dispatch][req:Command dispatch across global and client tables]") {
  const Run r = run_cli({"--no-log", "--diagnostics=magic", "-c",
                         "load x; closewindow; specialopen 95 95 400 400 layout; catch {box values} r; puts <$r>; echo end"});
  CHECK((r.out + r.err).find("Box tool must be present") == std::string::npos);
  CHECK(r.out.find("invalid command name") == std::string::npos);
  CHECK(r.out.find("<>\nend\n") != std::string::npos);
  // The same command with the point inside the default window reaches the layout client.
  const Run inside = run_cli({"--no-log", "--diagnostics=magic", "-c", "load x; box values"});
  CHECK((inside.out + inside.err).find("Box tool must be present") != std::string::npos);
}

// Regression (round 3 review): a `magic::`-qualified name of another client's command fails quietly
// (not `invalid command name`) and `*winddebug` echoes it with its qualifier, as Magic does.
TEST_CASE("a namespaced command of another client fails quietly and is echoed",
          "[cap:ui-command-dispatch][req:Command dispatch across global and client tables]") {
  const Run r = run_cli({"--no-log", "--diagnostics=magic", "-c", "load x; *winddebug; catch magic::color; echo end"});
  CHECK(r.out.find("invalid command name") == std::string::npos);
  // Magic also prints the `*winddebug` echo of `magic::color` (WindSendCommand prints before its
  // lookup); the binding refuses the name before dispatching it: open item for BINDING (13.2).
  CHECK(r.out.find("end\n") != std::string::npos);
}

// ---- M4: Tcl through the project's interpreter (m4-scripting tasks.md 13.2) --

TEST_CASE("script files are Tcl: each command's result is printed and a Tcl error stops the run with its line",
          "[cap:hefesto-architecture][req:Headless command-line tool]") {
  ScratchDir dir;
  const auto script = dir.path() / "run.hef";
  std::ofstream(script) << "set n [expr {2 * 3}]\nhefesto::debug::hashorder 32 +a +b\nforeach i {1 2} {\n  incr n\n}\n"
                           "set n\nerror boom\nputs never\n";
  const Run r = run_cli({"--no-log", script.string(), "-c", "puts after"});
  CHECK(r.status == cli::kExitFailure);
  CHECK(r.out == "6\nb a\n8\n");  // a later source does not run either
  CHECK(r.err == std::string{kMinimumTechText} + "error: SCRIPT-TCL-001: boom at " + script.string() + ":7\n");
}

TEST_CASE("Text given to -c continues a command over lines and reports a Tcl error at its line",
          "[cap:hefesto-architecture][req:Headless command-line tool]") {
  const Run r = run_cli({"--no-log", "-c", "set a {x\ny}\nputs [string length $a]\nif {1} {\n  nosuch\n}"});
  CHECK(r.out == "x\ny\n3\n");
  CHECK(r.err == std::string{kMinimumTechText} + "error: SCRIPT-TCL-001: invalid command name \"nosuch\" at -c:4\n");
}


TEST_CASE("a .tcl file argument in --magic mode runs as Tcl with the magic commands",
          "[cap:scripting-api][req:Global import of magic commands]") {
  ScratchDir dir;
  const auto script = dir.path() / "run.tcl";
  std::ofstream(script) << "set n 0\n"
                           "foreach w {a b c} { incr n }\n"
                           "puts \"n=$n [expr {[llength [info commands ::magic::box]] == 1}]\"\n"
                           "box 0 0 10 20\n"
                           "puts [box values]\n"
                           "puts -nonewline stdout \"[catch {nosuchcommand} message] \"\n"
                           "puts $message\n"
                           "puts stderr to-stderr\n"
                           "puts \"tag=[magic::tag select]\"\n"
                           "quit -noprompt\n"
                           "puts never\n";
  const Run r = run_cli({"--no-log", "--diagnostics=magic", "--magic", "-dnull", "-noconsole", "-norc",
                         script.string()});
  INFO(r.err);
  CHECK(r.status == cli::kExitOk);
  // `puts` goes to the session's streams; engine commands print no result.
  CHECK(r.out.find("n=3 1\n") != std::string::npos);
  CHECK(r.out.find("\n0 0 10 20\n1 invalid command name \"nosuchcommand\"\n") != std::string::npos);
  CHECK(r.out.find("never") == std::string::npos);  // `quit` unwinds the evaluation
  CHECK(r.err.find("to-stderr\n") != std::string::npos);
  // toolkit.tcl's select tag is installed with the interpreter (PCELL 7.3).
  CHECK(r.out.find("tag=magic::gencell_update %1\n") != std::string::npos);
}

TEST_CASE("a Tcl error in a .tcl file argument prints Magic's error text",
          "[cap:scripting-pdk-integration][req:Startup files are scripts]") {
  ScratchDir dir;
  const auto script = dir.path() / "bad.tcl";
  std::ofstream(script) << "puts before\nerror boom\nputs after\n";
  // -c: a source after startup, so standard input is not read.
  const Run r = run_cli({"--no-log", "-c", "quit -noprompt", "--diagnostics=magic", "--magic", "-dnull", "-noconsole",
                         "-norc", script.string()});
  CHECK(r.out.find("before\n") != std::string::npos);
  CHECK(r.out.find("after") == std::string::npos);
  CHECK(r.err.find("Error parsing \"" + script.string() + "\": boom") != std::string::npos);
}

// NULL graphics follows Magic's C startup (utils/main.c mainInitFinal; user
// decision 2026-11-11): `Loading "<f>" from command line.`, never magic.tcl.in's
// `handling file entry` line. Files load in command-line order (app-startup,
// Q-UI-25 fix); Magic 8.3.694 loads `inv nand a.tcl b.tcl` as a.tcl, nand, inv.
// A `.tcl` argument ends the file arguments in both.
TEST_CASE("file arguments in NULL graphics are announced as Magic's C startup does",
          "[cap:scripting-pdk-integration][req:Command-line file arguments]") {
  ScratchDir dir;
  const auto script = dir.path() / "a.tcl";
  std::ofstream(script) << "puts sourced\n";
  const auto late = dir.path() / "b.tcl";
  std::ofstream(late) << "puts late\n";
  const auto inv = (dir.path() / "inv").string();
  const auto nand = (dir.path() / "nand.mag").string();
  const Run r = run_cli({"--no-log", "-c", "quit -noprompt", "--diagnostics=magic", "--magic", "-dnull", "-noconsole",
                         "-norc", inv, nand, script.string(), late.string()});
  const std::string all = r.out + r.err;
  INFO(all);
  CHECK(all.find("andling file entry") == std::string::npos);  // neither `handling` nor `Handling`
  const auto at = [&](const std::string& name) { return all.find("Loading \"" + name + "\" from command line."); };
  const auto first = at(inv);
  const auto second = at((dir.path() / "nand").string());
  const auto third = at(script.string());
  REQUIRE(first != std::string::npos);
  REQUIRE(second != std::string::npos);
  REQUIRE(third != std::string::npos);
  CHECK(first < second);
  CHECK(second < third);
  CHECK(r.out.find("sourced\n") != std::string::npos);
  CHECK(at(late.string()) == std::string::npos);  // an argument of a.tcl, not a file
  CHECK(r.out.find("late") == std::string::npos);
}

// Regression: the final reload that ends the window on the first file
// argument (Q-UI-25 fix) used the argument's path, so a first cell whose
// file was missing printed "The cell was already read and points to
// conflicting location". Magic 8.3.694 (`magic -dnull /w/inv other`, reverse
// order) prints only each cell's own "File /w/inv couldn't be read" (a path)
// or "Cell other couldn't be read" (a name) and "Creating new cell".
TEST_CASE("missing command-line cells are reported as Magic reports them and print no conflict",
          "[cap:app-startup][req:Command-line file arguments]") {
  ScratchDir dir;
  const auto inv = (dir.path() / "inv").string();
  const auto gz = (dir.path() / "nand.mag.gz").string();
  const Run r = run_cli({"--no-log", "-c", "puts [cellname list window]; quit -noprompt", "--diagnostics=magic",
                         "--magic", "-dnull", "-noconsole", "-norc", inv, "other", gz});
  const std::string all = r.out + r.err;
  INFO(all);
  CHECK(all.find("conflicting location") == std::string::npos);
  CHECK(r.err.find("File " + inv + " couldn't be read\nNo such file or directory\n") != std::string::npos);
  CHECK(r.err.find("Cell other couldn't be read\nNo such file or directory\n") != std::string::npos);
  CHECK(r.out.find("other\" from command line.\nCreating new cell\n") != std::string::npos);  // TxPrintf: stdout
  // `.mag.gz` is cut off the recorded path, as DBWloadWindow does in place.
  CHECK(r.err.find("File " + (dir.path() / "nand").string() + " couldn't be read\n") != std::string::npos);
  CHECK(r.out.find("inv\n") != std::string::npos);  // the window ends on the first cell
}

// `load NAME -silent` prints nothing for a new cell (DBVerbose none, beQuiet);
// with NULL graphics "(UNNAMED)" stays in memory (Magic -dnull), with a
// display named by -d it is deleted by the load (Magic under X11).
TEST_CASE("load -silent prints nothing and keeps (UNNAMED) only in NULL graphics",
          "[cap:cmd-hierarchy][req:Load command]") {
  const char* script = "load top -silent; puts [cellname list allcells]; quit -noprompt";
  const Run null_run =
      run_cli({"--no-log", "-c", script, "--diagnostics=magic", "--magic", "-dnull", "-noconsole", "-norc"});
  INFO(null_run.out + null_run.err);
  CHECK(null_run.err.find("top") == std::string::npos);
  CHECK(null_run.out.find("(UNNAMED) top\n") != std::string::npos);
  const Run x11_run =
      run_cli({"--no-log", "-c", script, "--diagnostics=magic", "--magic", "-d", "X11", "-noconsole", "-norc"});
  INFO(x11_run.out + x11_run.err);
  CHECK(x11_run.err.find("top") == std::string::npos);
  CHECK(x11_run.out.find("top\n") != std::string::npos);
  CHECK(x11_run.out.find("(UNNAMED)") == std::string::npos);
}

// Q-MISC-114 (a): Magic's wrapper turns the chrome off before it creates the
// first window of a Tk display, so that window's screen area is its whole
// frame (512 x 484 here); in NULL graphics the startup window keeps the chrome.
TEST_CASE("regression: the first window of a Tk display has no chrome",
          "[cap:ui-windows-and-views][req:Window chrome flags]") {
  const char* script = "puts [windowpositions]; puts [windowpositions frame]; quit -noprompt";
  const Run xr_run =
      run_cli({"--no-log", "-c", script, "--diagnostics=magic", "--magic", "-d", "XR", "-noconsole", "-norc"});
  INFO(xr_run.out + xr_run.err);
  CHECK(xr_run.out.find("{0 0 511 483 layout}\n{0 0 511 483 layout}\n") != std::string::npos);
  const Run null_run =
      run_cli({"--no-log", "-c", script, "--diagnostics=magic", "--magic", "-dnull", "-noconsole", "-norc"});
  INFO(null_run.out + null_run.err);
  CHECK(null_run.out.find("{11 11 507 479 layout}\n{0 0 511 483 layout}\n") != std::string::npos);
}

TEST_CASE("the trust option names the PDKs whose scripts may run in batch mode",
          "[cap:hefesto-security][req:Consent before implicit script execution]") {
  const auto parsed = cli::parse_args(Args{"--trust-pdk", "sky130A", "--trust-pdk=gf180mcu", "--magic", "-dnull"});
  REQUIRE_FALSE(parsed.error.has_value());
  CHECK(parsed.options.trust_pdk == std::vector<std::string>{"sky130A", "gf180mcu"});
  CHECK(cli::parse_args(Args{"--trust-pdk"}).error.has_value());

  // A PDK's rc file given with -rcfile asks for consent: declined in batch
  // mode unless --trust-pdk names the PDK.
  ScratchDir dir;
  const auto magic = dir.path() / "sky130A" / "libs.tech" / "magic";
  std::filesystem::create_directories(magic);
  const auto rc = magic / "sky130A.magicrc";
  std::ofstream(rc) << "puts \"rc ran\"\nset VDD VPWR\n";
  const auto script = dir.path() / "probe.tcl";
  std::ofstream(script) << "puts \"VDD=$VDD\"\n";
  const Run declined = run_cli(
      {"--no-log", "-c", "quit -noprompt", "--magic", "-dnull", "-noconsole", "-rcfile", rc.string(), script.string()});
  CHECK(declined.out.find("rc ran") == std::string::npos);
  CHECK(declined.out.find("VDD=vdd!") != std::string::npos);
  CHECK(declined.err.find("SCRIPT-TRUST-001") != std::string::npos);
  const Run trusted = run_cli({"--no-log", "-c", "quit -noprompt", "--trust-pdk", "sky130A", "--magic", "-dnull",
                               "-noconsole", "-rcfile", rc.string(), script.string()});
  CHECK(trusted.out.find("rc ran\n") != std::string::npos);
  CHECK(trusted.out.find("VDD=VPWR") != std::string::npos);
  CHECK(trusted.err.find("SCRIPT-TRUST-001") == std::string::npos);
}

TEST_CASE("the reference-library stripper is a CLI option",
          "[cap:scripting-auxiliary-tools][req:Reference-library stripper]") {
  ScratchDir dir;
  std::ofstream(dir.path() / "a.mag") << "magic\ntech scmos\nstring GDS_START 0\nstring GDS_END 10\n<< end >>\n";
  const Run r = run_cli({"--no-log", "--strip-reflibs", dir.str()});
  CHECK(r.status == cli::kExitOk);
  std::ifstream in(dir.path() / "a.mag");
  const std::string text{std::istreambuf_iterator<char>{in}, std::istreambuf_iterator<char>{}};
  CHECK(text == "magic\ntech scmos\n<< end >>\n");
}

TEST_CASE("hefesto-cli --signoff takes --pdk", "[cap:tapeout-signoff-checklist][req:Sign-off command and headless mode]") {
  const auto parsed = cli::parse_args(Args{"--signoff", "top.gds", "--pdk", "gf180mcuD", "--profile", "generic-gf180mcu"});
  INFO(parsed.error.value_or(""));
  REQUIRE_FALSE(parsed.error.has_value());
  REQUIRE(parsed.options.signoff.has_value());
  CHECK(parsed.options.signoff->pdk == "gf180mcuD");
  CHECK_FALSE(cli::parse_args(Args{"--signoff", "top.gds"}).options.signoff->pdk.has_value());
  CHECK(cli::parse_args(Args{"--pdk", "gf180mcuD"}).error.has_value());  // needs --netlist or --signoff
  CHECK(cli::parse_args(Args{"--signoff", "top.gds", "--pdk"}).error.has_value());
}

// ---- schematic-command "Headless use": hefesto-cli --netlist ----------------

#define HEADLESS_TAGS "[cap:schematic-command][req:Headless use]"

namespace {

constexpr const char* kLabelSymbol =
    "v {xschem version=3.4.8RC file_version=1.3}\n"
    "K {type=label format=\"*.alias @lab\" template=\"name=l1 lab=xxx\"}\n"
    "B 5 -2.5 -2.5 2.5 2.5 {name=p dir=inout}\n";

// A two-pin device with `dir=inout` pins 100 units apart, so it drives a net.
constexpr const char* kDeviceSymbol =
    "v {xschem version=3.4.8RC file_version=1.3}\n"
    "K {type=resistor format=\"@name @pinlist 1k\" template=\"name=R1\"}\n"
    "B 5 -2.5 -2.5 2.5 2.5 {name=P dir=inout}\n"
    "B 5 97.5 -2.5 102.5 2.5 {name=M dir=inout}\n";

// One wire with a label at each end, named `left` and `right`.
std::string two_labels(const std::string& left, const std::string& right) {
  return "v {xschem version=3.4.8RC file_version=1.3}\nG {}\nK {}\nV {}\nS {}\nE {}\n"
         "N 0 0 100 0 {}\n"
         "C {lbl.sym} 0 0 0 0 {name=l1 lab=" +
         left + "}\nC {lbl.sym} 100 0 0 0 {name=l2 lab=" + right + "}\n";
}

void write_file(const std::filesystem::path& p, const std::string& text) {
  std::ofstream out(p, std::ios::binary);
  out << text;
}

}  // namespace

TEST_CASE("netlist option parsing", HEADLESS_TAGS) {
  const auto parsed = cli::parse_args(Args{"--netlist", "inv.sch", "--lvs", "--pdk", "sky130A", "-o", "inv.spice"});
  REQUIRE_FALSE(parsed.error.has_value());
  REQUIRE(parsed.options.netlist.has_value());
  CHECK(*parsed.options.netlist == cli::NetlistRequest{"inv.sch", "inv.spice", true, "sky130A"});
  CHECK_FALSE(cli::parse_args(Args{"-c", "echo"}).options.netlist.has_value());
  CHECK(cli::parse_args(Args{"-o", "x.spice"}).error.has_value());
  CHECK(cli::parse_args(Args{"--lvs"}).error.has_value());
  CHECK(cli::parse_args(Args{"--netlist", "a.sch", "-c", "echo"}).error.has_value());
  CHECK(cli::parse_args(Args{"--netlist"}).error.has_value());
}

TEST_CASE("CI netlist check", HEADLESS_TAGS) {
  ScratchDir dir;
  write_file(dir.path() / "lbl.sym", kLabelSymbol);
  write_file(dir.path() / "dev.sym", kDeviceSymbol);
  // The device on the wire drives net A, so the net driver check passes.
  write_file(dir.path() / "inv.sch", two_labels("A", "A") + "C {dev.sym} 0 0 0 0 {name=R1}\n");
  const std::string out = (dir.path() / "inv.spice").string();
  const std::string sch = (dir.path() / "inv.sch").string();
  // The files must lie in the sandbox's granted folders: here the project.
  const std::string project = "--project=" + dir.str();
  const Run r = run_cli({"--no-log", project, "--netlist", sch, "--lvs", "-o", out});
  CHECK(r.status == cli::kExitOk);
  CHECK(read_file(out).find(".subckt inv") != std::string::npos);  // --lvs: the top level is a .subckt
  // Without -o the netlist goes to stdout.
  const Run to_stdout = run_cli({"--no-log", project, "--netlist", sch});
  CHECK(to_stdout.status == cli::kExitOk);
  CHECK(to_stdout.out.find(".end") != std::string::npos);
}

TEST_CASE("netlist option: exits 10 on a failed netlist run and 1 on other errors", HEADLESS_TAGS) {
  ScratchDir dir;
  write_file(dir.path() / "lbl.sym", kLabelSymbol);
  write_file(dir.path() / "short.sch", two_labels("A", "B"));
  const std::string sch = (dir.path() / "short.sch").string();
  const std::string project = "--project=" + dir.str();
  const Run shorted = run_cli({"--no-log", project, "--netlist", sch});
  CHECK(shorted.status == cli::kExitNetlistFailed);
  CHECK(shorted.err.find("shorted") != std::string::npos);
  const std::string missing = (dir.path() / "missing.sch").string();
  CHECK(run_cli({"--no-log", project, "--netlist", missing}).status == cli::kExitFailure);
}

// schematic-netlisting "Net driver check": a run that fails only on the check
// exits 10 and still writes the netlist file.
TEST_CASE("netlist option: an undriven net exits 10 and still writes the file", HEADLESS_TAGS) {
  ScratchDir dir;
  write_file(dir.path() / "lbl.sym", kLabelSymbol);
  write_file(dir.path() / "open.sch", two_labels("A", "A"));
  const std::string out = (dir.path() / "open.spice").string();
  const std::string project = "--project=" + dir.str();
  const Run r = run_cli({"--no-log", project, "--netlist", (dir.path() / "open.sch").string(), "-o", out});
  CHECK(r.status == cli::kExitNetlistFailed);
  CHECK(r.err.find("undriven node") != std::string::npos);
  CHECK(read_file(out).find(".end") != std::string::npos);
}

// Regression (Q-SCHEM-71, approved by the user 2026-11-28, both modes): a
// plain `quit` after a failed `xschem netlist` made the run exit 0; it now
// keeps the status 10 the netlist run set, and `quit <n>` still exits n.
// With xschem-compat OFF `xschem netlist` raises instead (Q-SCHEM-61); a
// script that catches it and then runs a plain `quit` also exits 10.
TEST_CASE("plain quit after a failed xschem netlist keeps exit status 10",
          "[cap:app-startup][req:quit command and exit status]") {
  ScratchDir dir;
  write_file(dir.path() / "lbl.sym", kLabelSymbol);
  write_file(dir.path() / "short.sch", two_labels("A", "B"));
  // A readable project file, so that the session itself ends without error
  // and only the commands decide the status.
  write_file(dir.path() / "hefesto.project", R"({"format":"hefesto.project","version":1})");
  const std::string open = "schematic open {" + (dir.path() / "short.sch").string() + "}\n";
  const std::string project = "--project=" + dir.str();
  SECTION("xschem-compat ON") {
    const Run r = run_cli({"--no-log", project, "-c", open + "puts \"netlist [xschem netlist]\"\nquit\n"});
    INFO(r.err);
    CHECK(r.out.find("netlist 1\n") != std::string::npos);
    CHECK(r.status == cli::kExitNetlistFailed);
    CHECK(run_cli({"--no-log", project, "-c", open + "xschem netlist\nquit 0\n"}).status == cli::kExitOk);
    CHECK(run_cli({"--no-log", project, "-c", open + "xschem netlist\nquit 3\n"}).status == 3);
  }
  SECTION("xschem-compat OFF") {
    const Run r = run_cli({"--no-log", project, "--setting", "xschem-compat=off", "-c",
                           open + "puts \"caught [catch {xschem netlist}]\"\nquit\n"});
    INFO(r.err);
    CHECK(r.out.find("caught 1\n") != std::string::npos);
    CHECK(r.status == cli::kExitNetlistFailed);
    CHECK(run_cli({"--no-log", project, "--setting", "xschem-compat=off", "-c",
                   open + "catch {xschem netlist}\nquit 3\n"})
              .status == 3);
  }
}

// Q-SCHEM-75 (a), approved 2026-11-29 (scenario "Uncaught failed xschem
// netlist, xschem-compat OFF"): with xschem-compat OFF an uncaught failing
// `xschem netlist` stops the script and the run exits 10 (the status the
// failed netlist run set), not 1, the same status as the ON run and
// `hefesto-cli --netlist`. An uncaught failing `schematic netlist` still
// exits 1 in both modes.
TEST_CASE("Uncaught failed xschem netlist, xschem-compat OFF",
          "[cap:app-startup][req:quit command and exit status]"
          "[cap:schematic-command][req:xschem compatibility command]") {
  ScratchDir dir;
  write_file(dir.path() / "lbl.sym", kLabelSymbol);
  write_file(dir.path() / "short.sch", two_labels("A", "B"));
  write_file(dir.path() / "hefesto.project", R"({"format":"hefesto.project","version":1})");
  const std::string open = "schematic open {" + (dir.path() / "short.sch").string() + "}\n";
  const std::string project = "--project=" + dir.str();
  const Run r = run_cli({"--no-log", project, "--setting", "xschem-compat=off", "-c",
                         open + "xschem netlist\nputs after\nquit 0\n"});
  INFO(r.err);
  CHECK(r.out.find("after") == std::string::npos);  // the script stopped
  CHECK(r.status == cli::kExitNetlistFailed);
  const Run plain = run_cli({"--no-log", project, "--setting", "xschem-compat=off", "-c",
                             open + "schematic netlist {" + (dir.path() / "o.spice").string() + "}\n"});
  CHECK(plain.status == cli::kExitFailure);
}

// The driver-check report of a failed headless run goes to stderr with
// xschem-compat ON, as xschem prints it (schematic-netlisting "Errors and
// warnings", "Report text on stderr"), through the CLI's raw text channel;
// with xschem-compat OFF only the coded diagnostics are printed.
TEST_CASE("a failed headless netlist run prints the driver report on stderr with xschem-compat ON",
          "[cap:schematic-netlisting][req:Errors and warnings]") {
  ScratchDir dir;
  write_file(dir.path() / "lbl.sym", kLabelSymbol);
  write_file(dir.path() / "open.sch", two_labels("A", "A"));
  const std::string script = "schematic open {" + (dir.path() / "open.sch").string() + "}\ncatch {xschem netlist}\n";
  const std::string project = "--project=" + dir.str();
  const Run on = run_cli({"--no-log", project, "-c", script});
  CHECK(on.err.find("Error: undriven node: A\n") != std::string::npos);
  const Run off = run_cli({"--no-log", project, "--setting", "xschem-compat=off", "-c", script});
  CHECK(off.err.find("Error: undriven node: A\n") == std::string::npos);
  CHECK(off.err.find("undriven node") != std::string::npos);  // the coded diagnostic
}

// Regression (M8 round-9 integration, SCHEM-NL-14 stdout.txt): the netlister
// kept xschem's `has_included_subcircuit: ...` line in NetlistResult but no
// front end printed it. A headless run now prints it on stdout with
// xschem-compat ON (schematic-netlisting "Subcircuit definitions", paragraph
// "Included subcircuit pin order", step 4); OFF prints only the coded warning.
TEST_CASE("a headless netlist run prints the included-subcircuit line on stdout with xschem-compat ON",
          "[cap:schematic-netlisting][req:Subcircuit definitions]") {
  ScratchDir dir;
  write_file(dir.path() / "lbl.sym", kLabelSymbol);
  write_file(dir.path() / "withdef.sym",
             "v {xschem version=3.4.8RC file_version=1.3}\n"
             "K {type=subcircuit format=\"@name @pinlist @symname\" template=\"name=x1\" "
             "spice_sym_def=\".include x.spice\"}\n"
             "B 5 -2.5 -2.5 2.5 2.5 {name=A dir=inout}\n"
             "B 5 97.5 -2.5 102.5 2.5 {name=B dir=inout}\n");
  write_file(dir.path() / "top.sch", two_labels("N1", "N1") + "C {withdef.sym} 0 0 0 0 {name=x2}\n");
  const std::string script = "schematic open {" + (dir.path() / "top.sch").string() + "}\ncatch {schematic netlist {" +
                             (dir.path() / "top.spice").string() + "}}\n";
  const std::string project = "--project=" + dir.str();
  const Run on = run_cli({"--no-log", project, "-c", script});
  INFO(on.out << on.err);
  CHECK(on.out.find("has_included_subcircuit: error opening file ") != std::string::npos);
  const Run off = run_cli({"--no-log", project, "--setting", "xschem-compat=off", "-c", script});
  INFO(off.out << off.err);
  CHECK(off.out.find("has_included_subcircuit") == std::string::npos);
  CHECK(off.err.find("SCHEM-NET-022") != std::string::npos);
}

// Regression (M8 round-9 integration, task 7.4): no front end gave the
// symbol cache a raw stderr channel, so with xschem-compat ON a generator's
// stderr came out as SCHEM-LIB-013 warnings. A headless run now copies it to
// stderr as written (schematic-symbols-and-libraries "Symbol generators",
// paragraph "Standard error"); OFF keeps the warnings.
TEST_CASE("a headless run copies a generator's stderr as written with xschem-compat ON",
          "[cap:schematic-symbols-and-libraries][req:Symbol generators]") {
  ScratchDir dir;
  write_file(dir.path() / "gen.tcl",
             "puts stderr \"gen: making box\"\n"
             "puts {v {xschem version=3.4.8RC file_version=1.2}}\n"
             "puts \"K {type=subcircuit format=\\\"@name @pinlist @symname\\\" template=\\\"name=x1\\\"}\"\n"
             "puts \"B 5 0 0 5 5 {name=p dir=inout}\"\n");
  write_file(dir.path() / "top.sch",
             "v {xschem version=3.4.8RC file_version=1.3}\nG {}\nK {}\nV {}\nS {}\nE {}\n"
             "C {gen.tcl(1)} 0 0 0 0 {name=x1}\n");
  // The netlist run resolves the symbol, which runs the generator.
  const std::string script = "schematic open {" + (dir.path() / "top.sch").string() + "}\ncatch {schematic netlist}\n";
  const std::string project = "--project=" + dir.str();
  const Run on = run_cli({"--no-log", project, "-c", script});
  INFO(on.out << on.err);
  CHECK(on.err.find("gen: making box\n") != std::string::npos);
  CHECK(on.err.find("generator stderr:") == std::string::npos);
  const Run off = run_cli({"--no-log", project, "--setting", "xschem-compat=off", "-c", script});
  INFO(off.out << off.err);
  CHECK(off.err.find("generator stderr: gen: making box") != std::string::npos);
}

// ---- M8-D10: the default CAD_ROOT is the install root ----------------------

namespace {

// Sets or unsets one environment variable for a test's scope.
class EnvOverride {
 public:
  EnvOverride(const char* name, const char* value) : name_(name) {
    if (const char* old = std::getenv(name); old != nullptr) old_ = std::string{old};
    if (value == nullptr) {
      ::unsetenv(name);
    } else {
      ::setenv(name, value, 1);
    }
  }
  EnvOverride(const EnvOverride&) = delete;
  EnvOverride& operator=(const EnvOverride&) = delete;
  ~EnvOverride() {
    if (old_) {
      ::setenv(name_, old_->c_str(), 1);
    } else {
      ::unsetenv(name_);
    }
  }

 private:
  const char* name_;
  std::optional<std::string> old_;
};

// A schematic placing the system library's resistor by both reference
// forms, with an xschemrc whose search path is ${XSCHEM_SHAREDIR}'s library
// (as the PDK xschemrc files append it).
void write_devices_schematic(const std::filesystem::path& dir) {
  write_file(dir / "xschemrc",
             "set XSCHEM_LIBRARY_PATH ${XSCHEM_SHAREDIR}/xschem_library:${XSCHEM_SHAREDIR}/xschem_library/devices\n");
  write_file(dir / "div.sch",
             "v {xschem version=3.4.8RC file_version=1.3}\nG {}\nK {}\nV {}\nS {}\nE {}\n"
             "C {devices/res.sym} 0 0 0 0 {name=R1 value=1k m=1}\n"
             "C {res.sym} 200 0 0 0 {name=R2 value=2k m=1}\n");
}

}  // namespace

TEST_CASE("netlist option finds the system library without CAD_ROOT",
          "[cap:schematic-symbols-and-libraries][req:System library]") {
  ScratchDir dir;
  write_devices_schematic(dir.path());
  const std::string sch = (dir.path() / "div.sch").string();
  const std::string project = "--project=" + dir.str();
  const EnvOverride no_cad_root("CAD_ROOT", nullptr);
  const Run r = run_cli({"--no-log", project, "--netlist", sch});
  CHECK(r.status == cli::kExitOk);
  CHECK(r.out.find("R1 ") != std::string::npos);
  CHECK(r.out.find("R2 ") != std::string::npos);
  CHECK(r.out.find("1k") != std::string::npos);
}

TEST_CASE("CAD_ROOT overrides the install root", "[cap:schematic-symbols-and-libraries][req:System library]") {
  ScratchDir dir;
  write_devices_schematic(dir.path());
  const std::string sch = (dir.path() / "div.sch").string();
  const std::string project = "--project=" + dir.str();
  // A CAD_ROOT without assets/schematic: the resistors are missing symbols.
  const EnvOverride empty_root("CAD_ROOT", dir.str().c_str());
  const Run r = run_cli({"--no-log", project, "--netlist", sch});
  CHECK(r.out.find("R1 ") == std::string::npos);
  CHECK(r.out.find("R2 ") == std::string::npos);
}

// Regression (review of PR #101): the desktop app took its install root from
// argv[0], which is a bare name when it is started from PATH, so it resolved
// against the working directory. Both front ends now ask the operating
// system for the executable's folder, which no working directory changes.
TEST_CASE("the executable folder comes from the operating system",
          "[cap:app-startup][req:Installation root and search paths]") {
  const std::filesystem::path before = hefesto::platform_posix::executable_dir();
  REQUIRE(before.is_absolute());
  CHECK(std::filesystem::exists(before / "hefesto_cli_tests"));
  ScratchDir dir;
  const auto saved = std::filesystem::current_path();
  std::filesystem::current_path(dir.path());
  const std::filesystem::path after = hefesto::platform_posix::executable_dir();
  std::filesystem::current_path(saved);
  CHECK(after == before);
}

// Regression (m10-digital-flow round 1, Q-DIGITAL-12): `block` commands used
// the working directory's blocks/ even when --project named another folder;
// the opened project's block manifests are now indexed when it opens.
TEST_CASE("the opened project's blocks are indexed at startup",
          "[cap:digital-flow-block-import][req:Block discovery and loading]") {
  ScratchDir dir;
  write_file(dir.path() / "hefesto.project", R"({"format":"hefesto.project","version":1})");
  std::filesystem::create_directories(dir.path() / "blocks" / "bad");
  write_file(dir.path() / "blocks" / "bad" / "block.json", "{");
  const Run r = run_cli({"--no-log", "--project=" + dir.str(), "-c", "block list"});
  INFO(r.err);
  CHECK(r.err.find("DIGITAL-BLOCK-002") != std::string::npos);  // the unreadable manifest is isolated and reported
}

// m10-digital-flow round 2 (tasks.md 11.9, 12.7): --flow-results on the
// captured spm run (a copy under tests/unit/digital/data/results/) and
// --macro-export producing the DF-MS-07 package.
namespace {

std::filesystem::path digital_data(std::string_view relative) {
  return std::filesystem::path{__FILE__}.parent_path().parent_path() / "digital" / "data" / std::string{relative};
}

}  // namespace

TEST_CASE("hefesto-cli --flow-results on the captured spm run", "[cap:digital-flow-results][req:Run summary]") {
  ScratchDir dir;
  const std::filesystem::path run = std::filesystem::path{dir.str()} / "spm" / "runs" / "fixture";
  std::filesystem::create_directories(run.parent_path());
  std::filesystem::copy(digital_data("results/spm_run/runs/fixture"), run, std::filesystem::copy_options::recursive);
  const std::string run_dir = run.string();
  const Run json = run_cli({"--no-log", "--flow-results", run_dir, "--json"});
  INFO(json.err);
  CHECK(json.status == 0);
  CHECK(json.out.find("\"design\": \"spm\"") != std::string::npos);
  CHECK(json.out.find("\"librelane_version\": \"3.0.17\"") != std::string::npos);
  CHECK(json.out.find("\"metric\": \"timing__setup__ws\"") != std::string::npos);
  CHECK(json.out.find("\"state\": \"fail\"") == std::string::npos);
  const std::string equals = "--flow-results=" + run_dir;
  const Run text = run_cli({"--no-log", equals});
  CHECK(text.status == 0);
  CHECK(text.out.find("signoff magic__drc_error__count pass (0)") != std::string::npos);
  const std::string nope = (std::filesystem::path{dir.str()} / "nope").string();
  const Run missing = run_cli({"--no-log", "--flow-results", nope});
  CHECK(missing.status == 1);
  CHECK(cli::parse_args(Args{"--json"}).error.has_value());
  CHECK(cli::parse_args(Args{"--flow-results", "r", "a.mag"}).error.has_value());
}

TEST_CASE("hefesto-cli --macro-export writes the macro package",
          "[cap:digital-flow-mixed-signal][req:Export for top-level digital flows]") {
  ScratchDir dir;
  const std::filesystem::path root{dir.str()};
  {
    // A one-metal technology with a GDS output style and a LEF routing layer name (found in ".").
    std::ofstream tech(root / "mextest.tech", std::ios::binary);
    tech << "tech\n format 35\n mextest\nend\nplanes\n metal1,m1\nend\ntypes\n metal1 metal1,m1\nend\n"
            "contact\nend\nstyles\n styletype mos\nend\ncompose\nend\nconnect\nend\n"
            "cifoutput\nstyle gds\n scalefactor 5 nanometers\n gridlimit 5\n layer M1 metal1\n  calma 68 20\nend\n"
            "cifinput\nend\ndrc\nend\nlef\n routing metal1 met1\nend\nextract\nend\n";
    std::ofstream mag(root / "ldo.mag", std::ios::binary);
    mag << "magic\ntech mextest\ntimestamp 0\n<< metal1 >>\nrect 0 0 400 200\n<< labels >>\n"
           "rlabel metal1 s 0 160 40 200 0 vdd\nport 1 nsew power bidirectional\n"
           "rlabel metal1 s 0 0 40 40 0 vss\nport 2 nsew ground bidirectional\n"
           "rlabel metal1 s 0 80 40 120 0 en\nport 3 nsew signal input\n"
           "rlabel metal1 s 360 80 400 120 0 vout\nport 4 nsew signal output\n<< end >>\n";
  }
  const auto saved = std::filesystem::current_path();
  std::filesystem::current_path(root);
  // Regression: the cell name was passed to `load` in braces, which the command-line splitter keeps.
  const Run r = run_cli({"--no-log", "-T", "mextest", "--macro-export", "ldo", "out"});
  std::filesystem::current_path(saved);
  INFO(r.err);
  REQUIRE(r.status == 0);
  for (const char* file : {"gds/ldo.gds", "lef/ldo.lef", "vh/ldo.vh", "macro.json"}) {
    CHECK(std::filesystem::exists(root / "out" / "ldo" / file));
  }
  CHECK_FALSE(std::filesystem::exists(root / "out" / "ldo" / "spice"));
  CHECK(cli::parse_args(Args{"--macro-export", "ldo"}).error.has_value());
}
