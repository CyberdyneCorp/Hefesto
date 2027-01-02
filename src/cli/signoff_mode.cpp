// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// `hefesto-cli --signoff` (see signoff_mode.hpp; Q-TAPEOUT-67).
//
// Owner: CMD (m13-tapeout-signoff).

#include "signoff_mode.hpp"

#include <charconv>
#include <string>
#include <string_view>

#include "external_tool_runner_posix.hpp"
#include "hefesto/reliability/signoff/signoff.hpp"
#include "hefesto/tapeout/signoff/cmd/command.hpp"

namespace hefesto::cli {

namespace {

namespace so = tapeout::signoff;

// Usage and input errors (exit 2): an unknown or invalid profile, an
// unreadable or corrupt input. Anything else stops the run (exit 3).
bool is_input_error(std::string_view code) {
  return code == "TAPEOUT-SIGNOFF-001" || code == "TAPEOUT-SIGNOFF-002" || code == "TAPEOUT-SIGNOFF-003" ||
         code == "TAPEOUT-SIGNOFF-004" || code == "TAPEOUT-SIGNOFF-005" || code == "TAPEOUT-SIGNOFF-006" ||
         code == "TAPEOUT-SIGNOFF-007" || code == "TAPEOUT-SIGNOFF-013" || code == "TAPEOUT-SIGNOFF-014";
}

void print_run(const so::RunOutcome& o, const std::filesystem::path& base, std::ostream& out) {
  out << "signoff run " << o.run.run_id << ": "
      << (o.run.state != so::RunState::complete ? "incomplete (" + o.run.incomplete_reason + ")"
                                                : (o.readiness.ready ? std::string{"ready"} : std::string{"not ready"}))
      << '\n';
  for (const auto& id : o.readiness.blocking) {
    out << "  blocking: " << id << '\n';
  }
  out << "  pdk: " << o.run.key.pdk.variant << '\n';
  out << "  reports: " << (base / o.run.run_id).generic_string() << '\n';
}

}  // namespace

so::KlayoutSettings klayout_settings(const std::vector<std::pair<std::string, std::string>>& settings) {
  so::KlayoutSettings klayout;
  for (const auto& [name, value] : settings) {
    if (name == "signoff.klayout_path" && !value.empty()) {
      klayout.executable = value;
    } else if (name == "signoff.klayout_timeout_s") {
      long long seconds = 0;
      const auto [end, ec] = std::from_chars(value.data(), value.data() + value.size(), seconds);
      if (ec == std::errc{} && end == value.data() + value.size() && seconds > 0) {
        klayout.timeout = std::chrono::seconds{seconds};
      }
    }
  }
  return klayout;
}

void install_cli_signoff_host(const so::KlayoutSettings& klayout) {
  static PosixExternalToolRunner runner;
  static so::SignoffHost host;
  host.tool_runner = &runner;
  host.klayout = klayout;
  so::set_signoff_host(&host);
}

int run_signoff_mode(const SignoffModeOptions& options, platform::PlatformServices services, bool magic_compat,
                     const so::KlayoutSettings& klayout, diag::DiagnosticSink& sink, std::ostream& out,
                     const editor::EditorState* session) {
  install_cli_signoff_host(klayout);
  so::SignoffArguments args;
  args.subcommand = "run";
  args.positional = {options.input.string()};
  args.profile = options.profile;
  args.pdk = options.pdk;
  args.out = options.out ? std::optional<std::string>{options.out->string()} : std::nullopt;
  so::RunControls controls;
  if (session != nullptr) {
    controls.providers = reliability::saved_signoff_item(*session, services, magic_compat);  // em-ir
  }
  auto outcome = so::run_with_arguments(args, services, magic_compat, controls);
  if (!outcome.ok()) {
    sink.emit(outcome.error());
    return is_input_error(outcome.error().code) ? 2 : 3;
  }
  for (const diag::Diagnostic& w : outcome.value().warnings) {
    sink.emit(w);
  }
  print_run(outcome.value(), std::filesystem::path{args.out.value_or("signoff")}, out);
  if (outcome.value().run.state != so::RunState::complete) {
    return 3;
  }
  return outcome.value().readiness.ready ? 0 : 1;
}

}  // namespace hefesto::cli
