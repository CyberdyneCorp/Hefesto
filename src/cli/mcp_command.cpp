// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// `hefesto-cli mcp`: option parsing, enable/disable/status (agent-mcp-server
// "Disabled by default, per-project opt-in"; Q-AGENT-7, -11, -12, -28).

#include "mcp_command.hpp"

#include <array>
#include <cerrno>
#include <utility>

#include <unistd.h>

#include "app.hpp"
#include "hefesto/diag/codes.hpp"
#include "hefesto/diag/format.hpp"
#include "hefesto/mcp/codes.hpp"
#include "hefesto/mcp/safety/optin.hpp"
#include "hefesto/platform/file_system.hpp"
#include "hefesto/platform/session_log.hpp"
#include "mcp_attach.hpp"
#include "mcp_stdio.hpp"

namespace hefesto::cli {

namespace {

constexpr std::array<std::string_view, 3> kClassNames = {"read", "edit", "run"};
constexpr std::array<std::string_view, 8> kLogLevels = {"debug",    "info",  "notice", "warning",
                                                        "error",    "critical", "alert", "emergency"};

bool is_one_of(std::string_view word, std::span<const std::string_view> names) {
  for (const auto name : names) {
    if (word == name) {
      return true;
    }
  }
  return false;
}

// "read,edit": a non-empty comma-separated subset of read, edit, run.
std::optional<std::set<std::string>> parse_classes(std::string_view text) {
  std::set<std::string> out;
  while (true) {
    const auto comma = text.find(',');
    const std::string_view word = text.substr(0, comma);
    if (!is_one_of(word, kClassNames)) {
      return std::nullopt;
    }
    out.emplace(word);
    if (comma == std::string_view::npos) {
      return out;
    }
    text.remove_prefix(comma + 1);
  }
}

class McpArgParser {
 public:
  explicit McpArgParser(std::span<const std::string_view> args) : args_(args) {}

  McpParsed run() {
    if (!args_.empty()) {
      parse_action(args_.front());
    }
    while (!result_.error && index_ < args_.size()) {
      parse_word(args_[index_++]);
    }
    check_combination();
    return std::move(result_);
  }

 private:
  void parse_action(std::string_view word) {
    auto& action = result_.options.action;
    if (word == "enable") {
      action = McpAction::enable;
    } else if (word == "disable") {
      action = McpAction::disable;
    } else if (word == "status") {
      action = McpAction::status;
    } else {
      return;
    }
    index_ = 1;
  }

  // The value of "--name=value" or "--name value".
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

  static bool is_option(std::string_view arg, std::string_view name) {
    return arg == name || (arg.starts_with(name) && arg.size() > name.size() && arg[name.size()] == '=');
  }

  void parse_word(std::string_view arg) {
    if (!parse_flag(arg) && !parse_valued(arg)) {
      fail("mcp: unknown option or argument '" + std::string{arg} + "'");
    }
  }

  bool parse_flag(std::string_view arg) {
    auto& o = result_.options;
    if (arg == "--scratch") {
      o.scratch = true;
    } else if (arg == "--approve-without-asking") {
      o.approve_without_asking = true;
    } else if (arg == "--acknowledge-confidential") {
      o.acknowledge_confidential = true;
    } else if (arg == "--yes") {
      o.yes = true;
    } else if (arg == "--attach") {
      o.attach = true;
    } else if (arg == "--help" || arg == "-h") {
      o.show_help = true;
    } else {
      return false;
    }
    return true;
  }

  bool parse_valued(std::string_view arg) {
    auto& o = result_.options;
    if (is_option(arg, "--project")) {
      with(arg, "--project", [&](std::string_view v) { o.project = std::filesystem::path{v}; });
    } else if (is_option(arg, "--allow")) {
      with(arg, "--allow", [&](std::string_view v) { o.allow = classes_or_fail("--allow", v); });
    } else if (is_option(arg, "--classes")) {
      with(arg, "--classes", [&](std::string_view v) { o.classes = classes_or_fail("--classes", v); });
    } else if (is_option(arg, "--log-level")) {
      with(arg, "--log-level", [&](std::string_view v) { set_log_level(v); });
    } else if (is_option(arg, "--trust-pdk")) {
      with(arg, "--trust-pdk", [&](std::string_view v) { o.trust_pdk.emplace_back(v); });
    } else if (is_option(arg, "--pdk-root")) {
      with(arg, "--pdk-root", [&](std::string_view v) { o.pdk_root = std::filesystem::path{v}; });
    } else {
      return false;
    }
    return true;
  }

  template <typename Apply>
  void with(std::string_view arg, std::string_view name, Apply apply) {
    if (const auto value = value_of(arg, name)) {
      apply(*value);
    }
  }

  std::optional<std::set<std::string>> classes_or_fail(std::string_view option, std::string_view text) {
    auto classes = parse_classes(text);
    if (!classes) {
      fail(std::string{option} + " expects a comma-separated list of read, edit and run, got '" +
           std::string{text} + "'");
    }
    return classes;
  }

  void set_log_level(std::string_view level) {
    if (!is_one_of(level, kLogLevels)) {
      fail("--log-level expects debug, info, notice, warning, error, critical, alert or emergency, got '" +
           std::string{level} + "'");
      return;
    }
    result_.options.log_level = std::string{level};
  }

  // Options that belong to one action only.
  void check_combination() {
    const auto& o = result_.options;
    if (result_.error || o.show_help) {
      return;
    }
    if (o.attach) {
      check_attach();
      return;
    }
    const bool serve = o.action == McpAction::serve;
    const bool enable = o.action == McpAction::enable;
    if (!serve && (o.allow || o.scratch || o.log_level || !o.trust_pdk.empty() || o.pdk_root)) {
      fail("--allow, --scratch, --log-level, --trust-pdk and --pdk-root belong to the server, not to mcp " +
           std::string{action_name(o.action)});
    } else if (!enable && (o.classes || o.approve_without_asking || o.acknowledge_confidential || o.yes)) {
      fail("--classes, --approve-without-asking, --acknowledge-confidential and --yes belong to mcp enable");
    } else if (!o.project) {
      fail("mcp needs --project <dir>");
    }
  }

  // `--attach [--project <dir>]` takes no other option.
  void check_attach() {
    const auto& o = result_.options;
    const bool server_options = o.allow || o.scratch || o.log_level || !o.trust_pdk.empty() || o.pdk_root;
    const bool enable_options = o.classes || o.approve_without_asking || o.acknowledge_confidential || o.yes;
    if (o.action != McpAction::serve || server_options || enable_options) {
      fail("--attach takes only --project <dir>");
    }
  }

  static std::string_view action_name(McpAction action) {
    switch (action) {
      case McpAction::enable:
        return "enable";
      case McpAction::disable:
        return "disable";
      case McpAction::status:
        return "status";
      case McpAction::serve:
        break;
    }
    return "";
  }

  void fail(std::string text) {
    if (!result_.error) {
      result_.error = std::move(text);
    }
  }

  std::span<const std::string_view> args_;
  std::size_t index_ = 0;
  McpParsed result_;
};

}  // namespace

McpParsed parse_mcp_args(std::span<const std::string_view> args) {
  return McpArgParser{args}.run();
}

namespace {

namespace safety = mcp::safety;

void write_fd(int fd, std::string_view text) {
  while (!text.empty()) {
    const ssize_t n = ::write(fd, text.data(), text.size());
    if (n < 0 && errno == EINTR) {
      continue;
    }
    if (n <= 0) {
      return;
    }
    text.remove_prefix(static_cast<std::size_t>(n));
  }
}

void error_line(std::FILE* err, const diag::Diagnostic& d) {
  const std::string text = diag::format_text(d);
  std::fwrite(text.data(), 1, text.size(), err);
  std::fputc('\n', err);
  std::fflush(err);
}

int usage_error(std::FILE* err, const std::string& text) {
  error_line(err, diag::make(diag::codes::kCliUsage, text));
  std::fputs("try 'hefesto-cli mcp --help'\n", err);
  std::fflush(err);
  return kExitUsage;
}

// The data a connected client can read ("Disabled by default, per-project
// opt-in": enabling shows it).
constexpr std::string_view kReadableData =
    "A connected MCP client will be able to read: the technology and PDK rules,\n"
    "every cell of the project, and DRC, extraction, LVS and simulation results.\n"
    "What the client does with them (including sending them to a model provider)\n"
    "is outside Hefesto's control.\n";

}  // namespace

std::set<mcp::tools::ToolClass> to_classes(const std::set<std::string>& names) {
  std::string text;
  for (const auto& name : names) {
    text += (text.empty() ? "" : ",") + name;
  }
  return safety::parse_class_list(text).value_or(std::set<mcp::tools::ToolClass>{});
}

namespace {

std::string yes_no(bool value) {
  return value ? "yes" : "no";
}

std::string status_text(const McpProject& project) {
  const auto& o = project.optin;
  const auto grant = safety::compute_grant(o, project.settings, std::nullopt);
  std::string text = "project: " + project.folder.string() + "\n";
  text += "mcp: " + std::string{o.enabled ? "enabled" : "disabled"} + "\n";
  if (o.enabled) {
    text += "classes: " + safety::class_list(o.classes) + "\n";
    std::string denied;
    for (const auto& tool : o.denied_tools) {
      denied += (denied.empty() ? "" : ",") + tool;
    }
    text += "denied tools: " + (denied.empty() ? std::string{"none"} : denied) + "\n";
    text += "approve without asking: " + yes_no(o.approve_without_asking) + "\n";
    text += "granted: " + (grant.classes.empty() ? std::string{"none"} : safety::class_list(grant.classes)) + "\n";
  }
  text += "confidential: " + yes_no(project.confidential) +
          (project.confidential ? " (acknowledged: " + yes_no(o.confidential_ack) + ")" : std::string{}) + "\n";
  const auto start = safety::check_start(o, project.settings, project.confidential, project.folder);
  text += "server start: " + (start ? std::string{"allowed"} : std::string{start.error().code}) + "\n";
  return text + "\n" + std::string{kReadableData};
}

// Asks on the terminal; true for y or yes.
bool confirm(const McpIo& io) {
  write_fd(io.out_fd, "Enable the MCP server for this project? [y/N] ");
  std::string answer;
  char c = 0;
  while (::read(io.in_fd, &c, 1) == 1 && c != '\n' && answer.size() < 16) {
    answer += c;
  }
  return answer == "y" || answer == "Y" || answer == "yes";
}

bool is_terminal(const McpIo& io) {
  return io.terminal.value_or(::isatty(io.in_fd) == 1);
}

int run_enable(const McpOptions& options, const McpIo& io, McpProject& project) {
  write_fd(io.out_fd, std::string{kReadableData});
  if (project.confidential) {
    write_fd(io.out_fd, "This project is confidential (Q-AGENT-28): its layout and PDK data may leave this computer.\n");
    if (!options.acknowledge_confidential) {
      write_fd(io.out_fd, "The server will refuse to start until you enable it with --acknowledge-confidential.\n");
    }
  }
  if (!options.yes) {
    if (!is_terminal(io)) {
      return usage_error(io.err, "mcp enable needs --yes when standard input is not a terminal");
    }
    if (!confirm(io)) {
      write_fd(io.out_fd, "Not enabled.\n");
      return kExitFailure;
    }
  }
  safety::OptIn optin = project.optin;
  optin.enabled = true;
  optin.classes = options.classes ? to_classes(*options.classes)
                                  : std::set<mcp::tools::ToolClass>{mcp::tools::ToolClass::read};
  optin.approve_without_asking = options.approve_without_asking;
  // The acknowledgment is kept only for a confidential project, so it is
  // cleared whenever the project's confidential state changes.
  optin.confidential_ack = project.confidential && options.acknowledge_confidential;
  platform::LocalFileSystem fs;
  if (auto saved = safety::save_optin(fs, project.preferences, project.folder, optin); !saved) {
    error_line(io.err, saved.error());
    return kExitFailure;
  }
  project.optin = optin;
  write_fd(io.out_fd, "Enabled for " + project.folder.string() + " with classes " + safety::class_list(optin.classes) +
                          ".\n");
  return kExitOk;
}

int run_disable(const McpIo& io, McpProject& project) {
  platform::LocalFileSystem fs;
  if (auto saved = safety::save_optin(fs, project.preferences, project.folder, std::nullopt); !saved) {
    error_line(io.err, saved.error());
    return kExitFailure;
  }
  write_fd(io.out_fd, "Disabled for " + project.folder.string() + ".\n");
  return kExitOk;
}

std::filesystem::path preferences_path(const McpIo& io) {
  return io.preferences.value_or(platform::default_storage_dir() / "preferences.json");
}

int run_action(const McpOptions& options, const McpIo& io) {
  auto project = load_mcp_project(*options.project, preferences_path(io));
  if (!project) {
    error_line(io.err, project.error());
    // A missing or unresolvable project folder is a usage error (status 2).
    return project.error().code == diag::codes::kCliUsage ? kExitUsage : kExitFailure;
  }
  McpProject& p = project.value();
  switch (options.action) {
    case McpAction::enable:
      return run_enable(options, io, p);
    case McpAction::disable:
      return run_disable(io, p);
    case McpAction::status:
      write_fd(io.out_fd, status_text(p));
      return kExitOk;
    case McpAction::serve:
      break;
  }
  return run_mcp_server(options, io, p);
}

}  // namespace

int run_mcp(std::span<const std::string_view> args, const McpIo& io) {
  const McpParsed parsed = parse_mcp_args(args);
  if (parsed.error) {
    return usage_error(io.err, *parsed.error);
  }
  if (parsed.options.show_help) {
    write_fd(io.out_fd, mcp_usage_text());
    return kExitOk;
  }
  if (parsed.options.attach) {
    // The stdio bridge to a running desktop session (design D14).
    AttachIo attach;
    attach.in_fd = io.in_fd;
    attach.out_fd = io.out_fd;
    attach.err = io.err;
    attach.socket_dir = io.socket_dir;
    attach.handle_signals = io.handle_signals;
    return run_attach(parsed.options.project, attach);
  }
  return run_action(parsed.options, io);
}

int run_mcp(std::span<const std::string_view> args, std::FILE* err) {
  McpIo io;
  io.err = err;
  return run_mcp(args, io);
}

std::string mcp_usage_text() {
  return "usage: hefesto-cli mcp --project <dir> [--allow <classes>] [--scratch] [--log-level <level>]\n"
         "                       [--trust-pdk <selector>] [--pdk-root <dir>]\n"
         "       hefesto-cli mcp enable --project <dir> [--classes <classes>] [--approve-without-asking]\n"
         "                       [--acknowledge-confidential] [--yes]\n"
         "       hefesto-cli mcp disable --project <dir>\n"
         "       hefesto-cli mcp status --project <dir>\n"
         "       hefesto-cli mcp --attach [--project <dir>]\n"
         "\n"
         "Runs a Model Context Protocol server (MCP 2025-06-18) for one project over\n"
         "standard input and output, so an MCP client (an agent) can read the layout,\n"
         "edit cells and run DRC and extraction through Hefesto's commands. Standard\n"
         "output carries only MCP messages. The server is off for every project until\n"
         "`mcp enable` records your opt-in in your user settings (never in the project).\n"
         "\n"
         "server options:\n"
         "  --project <dir>           the project folder (required)\n"
         "  --allow <classes>         narrow the granted tool classes (read, edit, run)\n"
         "  --scratch                 write files under <project>/.hefesto/mcp/scratch/<session>/\n"
         "  --log-level <level>       lowest level sent as notifications/message (default warning)\n"
         "  --trust-pdk <selector>    let this PDK's scripts run (as hefesto-cli --trust-pdk)\n"
         "  --pdk-root <dir>          PDK root (as hefesto-cli --pdk-root)\n"
         "\n"
         "enable options:\n"
         "  --classes <classes>       classes to grant (default: read)\n"
         "  --approve-without-asking  desktop sessions run edit and run calls without a card\n"
         "  --acknowledge-confidential\n"
         "                            needed for a confidential project: its layout and PDK\n"
         "                            data become readable by the client and may leave this computer\n"
         "  --yes                     confirm without asking (needed when stdin is not a terminal)\n"
         "\n"
         "--attach connects standard input and output to the MCP endpoint of a running\n"
         "desktop session (of --project, or the only one; Agent > MCP Server...).\n"
         "\n"
         "exit status: 0 end of input or signal, 1 startup failure, 2 refused to start or usage error\n";
}

}  // namespace hefesto::cli
