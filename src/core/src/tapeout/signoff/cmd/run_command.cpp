// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// `signoff run` and the pieces it shares with `hefesto-cli --signoff`:
// profile resolution, the PDK of the run, the default evaluator table and
// the headless run (see hefesto/tapeout/signoff/cmd/command.hpp;
// Q-TAPEOUT-65, -67, -191).
//
// Owner: CMD.

#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "hefesto/diag/diagnostic.hpp"
#include "hefesto/tapeout/signoff/cmd/command.hpp"
#include "hefesto/tapeout/signoff/cmd/support.hpp"
#include "hefesto/tapeout/signoff/layers/evaluator.hpp"
#include "hefesto/tapeout/signoff/pins/pins.hpp"
#include "hefesto/tapeout/signoff/profile/program.hpp"
#include "hefesto/tapeout/signoff/providers/evaluators.hpp"
#include "hefesto/tapeout/signoff/providers/tapeout_providers.hpp"
#include "hefesto/tapeout/signoff/report/report.hpp"
#include "hefesto/tapeout/signoff/session/evaluators.hpp"
#include "hefesto/tapeout/signoff/structure/evaluators.hpp"
#include "hefesto/version.hpp"
#include "tapeout/signoff/cmd/codes.hpp"
#include "tapeout/signoff/model/codes.hpp"
#include "tapeout/signoff/profile/generic_data.hpp"

namespace hefesto::tapeout::signoff {

namespace {

const SignoffHost kDefaultHost{};
const SignoffHost* g_host = nullptr;

std::optional<std::string_view> generic_text(std::string_view id) {
  for (const auto& entry : detail::generic_profile_texts()) {
    if (id == "generic-" + std::string{entry.family}) {
      return entry.json;
    }
  }
  return std::nullopt;
}

// The family of a generic id, or of the PDK named by `pdk` ("sky130A" ->
// sky130), for the default profile.
std::string family_of(std::string_view variant) {
  if (variant.starts_with("sky130")) {
    return "sky130";
  }
  if (variant.starts_with("gf180mcu")) {
    return "gf180mcu";
  }
  if (variant.starts_with("ihp-sg13g2") || variant.starts_with("sg13g2")) {
    return "ihp-sg13g2";
  }
  return std::string{variant};
}

// `<root>/<variant>/libs.tech/magic/<variant>.tech` -> root and version hash.
void locate_pdk(platform::PlatformServices& services, RunRequest& request) {
  auto tech = services.pdks.find_technology(request.pdk.variant);
  if (!tech.ok()) {
    return;
  }
  const platform::Path magic = tech.value().parent_path();
  if (magic.filename() != "magic" || magic.parent_path().filename() != "libs.tech") {
    return;
  }
  const platform::Path variant_dir = magic.parent_path().parent_path();
  request.pdk_root = variant_dir.parent_path();
  const std::string text = variant_dir.generic_string();
  const std::size_t versions = text.find("/versions/");
  if (versions != std::string::npos) {
    const std::size_t start = versions + 10;
    request.pdk.version_hash = text.substr(start, text.find('/', start) - start);
  }
}

std::optional<platform::Path> path_of(const std::optional<std::string>& text) {
  return text ? std::optional<platform::Path>{platform::Path{*text}} : std::nullopt;
}

// The variant of a run without -pdk (Q-TAPEOUT-345): the profile's first
// variant that is installed, else its first one, whose missing files the
// items then name.
std::string default_variant(platform::PlatformServices& services, const PdkRule& pdk) {
  for (const std::string& variant : pdk.variants) {
    if (services.pdks.find_technology(variant).ok()) {
      return variant;
    }
  }
  return pdk.variants.empty() ? pdk.family : pdk.variants.front();
}

RunRequest request_of(platform::PlatformServices& services, const SignoffArguments& args, ChecklistProfile profile) {
  RunRequest request;
  request.input = platform::Path{args.positional.front()};
  request.profile = std::move(profile);
  request.pdk.family = request.profile.pdk.family;
  request.pdk.variant = args.pdk ? *args.pdk : default_variant(services, request.profile.pdk);
  request.out_base = platform::Path{args.out.value_or("signoff")};
  request.slot = args.slot;
  request.netlist = path_of(args.netlist);
  request.lef = path_of(args.lef);
  request.verilog = path_of(args.verilog);
  return request;
}

void apply_host(RunContext& context, const SignoffHost& host) {
  context.tool_runner = host.tool_runner;
  if (host.export_record) {
    if (auto record = host.export_record()) {
      context.export_records.push_back(std::move(*record));
    }
  }
  if (host.dropped_types) {
    context.dropped_types = host.dropped_types();
  }
}

// What the session's own `gds write` knows of its files (Q-TAPEOUT-344).
void apply_written(RunContext& context, const std::shared_ptr<const fill::WrittenLayouts>& written) {
  if (written == nullptr) {
    return;
  }
  for (const fill::WrittenLayout& layout : written->entries) {
    context.export_records.push_back(ExportRecord{layout.sha256, layout.renamed});
  }
  context.providers.set_fill_status(std::make_shared<WrittenFillProvider>(written));
}

void note_failure(std::vector<diag::Diagnostic>& warnings, const diag::Status& written, std::string_view what) {
  if (!written.ok()) {
    warnings.push_back(rewrite_warning(what, written.error()));
  }
}

}  // namespace

void set_signoff_host(const SignoffHost* host) noexcept { g_host = host; }

const SignoffHost& signoff_host() noexcept { return g_host != nullptr ? *g_host : kDefaultHost; }

diag::Outcome<ResolvedProfile> resolve_profile(platform::FileSystem& files, const std::optional<std::string>& profile,
                                               std::string_view family) {
  const std::string id = profile ? *profile : "generic-" + family_of(family);
  if (const auto text = generic_text(id)) {
    auto parsed = parse_profile(*text);
    if (!parsed.ok()) {
      return parsed.error();
    }
    return ResolvedProfile{std::move(parsed).value(), std::string{*text}};
  }
  if (auto program = find_builtin_program_profile(id)) {  // Q-TAPEOUT-320
    if (!program->ok()) {
      return program->error();
    }
    return ResolvedProfile{std::move(program->value().profile), std::move(program->value().json)};
  }
  if (!profile || !files.exists(platform::Path{*profile})) {
    return diag::make(profile_codes::kUnknown, "unknown checklist profile " + id + " (no generic profile or file has this id)");
  }
  auto text = files.read_at_most(platform::Path{*profile}, ProfileLimits{}.max_bytes + 1);
  if (!text.ok()) {
    return diag::make(profile_codes::kUnknown, "cannot read checklist profile " + *profile + ": " + text.error().text);
  }
  auto parsed = parse_profile(text.value());
  if (!parsed.ok()) {
    return parsed.error();
  }
  return ResolvedProfile{std::move(parsed).value(), std::move(text).value()};
}

void add_default_evaluators(RunContext& context, const KlayoutSettings& klayout) {
  auto pass = structure::add_structure_evaluators(context);
  add_layer_evaluator(context, pass);
  add_export_findings(context);
  auto sessions = std::make_shared<SessionCache>();
  add_engine_evaluators(context, sessions);
  add_provider_evaluators(context, pass, sessions);
  add_pin_evaluators(context);
  add_klayout_evaluator(context, klayout);
  if (context.providers.lvs() == nullptr) {
    (void)register_builtin_providers(context.providers);
  }
}

diag::Outcome<RunOutcome> run_with_arguments(const SignoffArguments& args, platform::PlatformServices services,
                                             bool magic_compat, const RunControls& controls) {
  const std::string family = args.pdk ? family_of(*args.pdk) : std::string{"sky130"};
  auto resolved = resolve_profile(services.files, args.profile, family);
  if (!resolved.ok()) {
    return resolved.error();
  }
  RunRequest request = request_of(services, args, resolved.value().profile);
  locate_pdk(services, request);
  RunContext context{services.files, services.clock};
  context.services = &services;
  context.magic_compat = magic_compat;
  context.hefesto_version = std::string{version()};
  apply_host(context, signoff_host());
  add_default_evaluators(context, signoff_host().klayout);
  register_tapeout_providers(context.providers);  // seal ring and density adapters (18.1)
  apply_written(context, controls.written);
  if (controls.providers) {
    controls.providers(context.providers);
  }
  context.progress = controls.progress;
  if (controls.cancel_flag) {
    controls.cancel_flag(&context.cancel);
  }
  auto run = run_signoff(request, context);
  if (controls.cancel_flag) {
    controls.cancel_flag(nullptr);
  }
  if (!run.ok()) {
    return run.error();
  }
  const platform::Path folder = request.out_base / run.value().run_id;
  std::vector<diag::Diagnostic> warnings;
  note_failure(warnings, write_file_atomic(services.files, folder / "profile.json", resolved.value().json),
               "profile.json");
  auto waivers = load_waivers(services.files, request.out_base);
  WaiverEvaluation evaluation;
  if (waivers.ok()) {
    auto evaluated = evaluate(waivers.value(), run.value(), request.profile);
    evaluation = evaluated.ok() ? evaluated.value() : WaiverEvaluation{};
    if (!evaluation.covered.empty() || !evaluation.lapsed.empty()) {
      note_failure(warnings, rewrite_reports(services.files, folder, run.value(), request.profile, evaluation),
                   "the reports");
    }
  }
  Readiness readiness = evaluate_ready(run.value(), request.profile, evaluation);
  return RunOutcome{std::move(run).value(), std::move(readiness), std::move(warnings)};
}

}  // namespace hefesto::tapeout::signoff
