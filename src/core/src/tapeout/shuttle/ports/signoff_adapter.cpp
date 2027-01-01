// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// ChecklistSignoffPort: the shuttle SignoffPort onto the sign-off checklist
// (openspec/changes/m13-tapeout-shuttle design.md D4, task 11.1;
// Q-TAPEOUT-330, -331). See the header.
//
// Owner: INTEGRATION.

#include "hefesto/tapeout/shuttle/ports/signoff_adapter.hpp"

#include <algorithm>
#include <array>
#include <atomic>
#include <map>
#include <memory>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include "hefesto/platform/clock.hpp"
#include "hefesto/platform/file_system.hpp"
#include "hefesto/platform/storage.hpp"
#include "hefesto/platform/services.hpp"
#include "hefesto/tapeout/fill/api.hpp"
#include "hefesto/tapeout/shuttle/codes.hpp"
#include "hefesto/tapeout/signoff/cmd/command.hpp"
#include "hefesto/tapeout/signoff/providers/tapeout_providers.hpp"
#include "hefesto/tapeout/signoff/run/order.hpp"
#include "hefesto/tapeout/signoff/run/run.hpp"
#include "hefesto/tapeout/signoff/waivers/waivers.hpp"
#include "hefesto/version.hpp"

namespace hefesto::tapeout::shuttle {

namespace so = tapeout::signoff;

namespace {

/// Program check ids that are a checklist item under another id
/// (Q-TAPEOUT-330). The checklist item has the semantics of capability
/// tapeout-signoff-checklist; the program's own check may test more, which
/// the program's CI still runs.
constexpr std::array<std::pair<std::string_view, std::string_view>, 13> kProgramIds = {{
    {"topcell-check", "top-cell"},
    {"check-top-level", "top-cell"},
    {"boundary-check", "boundary"},
    {"check-size", "boundary"},
    {"layer-check", "layers"},
    {"cell-name-check", "cell-names"},
    {"illegal-cellname-check", "cell-names"},
    {"pin-check", "pins"},
    {"power-pin-check", "power-pins"},
    {"zero-area-polygons", "zero-area"},
    {"seal-ring-present", "seal-ring"},
    {"fillers-included", "fill"},
    {"klayout-offgrid", "off-grid"},
}};

std::string layer_text(const LayerRef& ref) {
  if (!ref.name.empty()) {
    return ref.name;
  }
  return std::to_string(ref.layer.value_or(0)) + "/" + std::to_string(ref.datatype.value_or(0));
}

std::vector<std::string> layer_texts(const std::vector<LayerRef>& refs) {
  std::vector<std::string> out;
  out.reserve(refs.size());
  std::transform(refs.begin(), refs.end(), std::back_inserter(out), layer_text);
  return out;
}

std::string first_or_empty(const std::vector<std::string>& names) {
  return names.empty() ? std::string{} : names.front();
}

so::TopRule top_rule(const TopRule& top) {
  so::TopRule out;
  out.equals_file_stem = top.equals_file_stem;
  switch (top.kind) {
    case TopRule::Kind::literal:
      if (!top.literals.empty()) {
        out.literal = top.literals.front();
      }
      break;
    case TopRule::Kind::pattern:
      out.pattern = top.pattern;
      break;
    case TopRule::Kind::from_field:
      out.from_field = top.from_field;
      break;
  }
  return out;
}

so::LayerRules layer_rules(const LayerRules& layers) {
  so::LayerRules out;
  out.valid = layer_texts(layers.valid);
  out.forbidden = layer_texts(layers.forbidden);
  out.boundary = layers.boundary;
  out.pin_layers = layer_texts(layers.pin_layers);
  for (const PowerPin& pin : layers.power_pins) {
    out.power_pins.push_back(pin.name);
  }
  return out;
}

so::Requirements requirements(const Requires& r) {
  so::Requirements out;
  out.seal_ring = r.seal_ring;
  out.fill = r.fill;
  out.lvs = r.lvs;
  out.origin_zero = r.origin_zero;
  out.dbu_0_001 = r.dbu_0_001;
  out.seal_ring_cell = first_or_empty(r.seal_ring_cell);
  out.fill_cell = first_or_empty(r.fill_cell);
  return out;
}

std::vector<so::Slot> slots(const std::vector<Slot>& in) {
  std::vector<so::Slot> out;
  for (const Slot& s : in) {
    out.push_back(so::Slot{s.name, s.width_um.value_or(0), s.height_um.value_or(0), s.generator.value_or("")});
  }
  return out;
}

so::ItemSpec item_spec(const CheckItem& check, std::string id) {
  so::ItemSpec spec;
  spec.id = std::move(id);
  if (const auto item = so::default_item(spec.id)) {
    spec.category = item->category;
    spec.optional = item->optional;
  }
  spec.title = check.program_name;
  spec.program_name = check.program_name;
  spec.severity = check.severity == CheckSeverity::warning ? so::Severity::warning : so::Severity::blocking;
  spec.waivable = check.waivable;
  spec.external = check.external.value_or("");
  if (check.klayout) {
    so::DeckSpec deck;
    deck.deck_path = check.klayout->deck;
    for (const KlayoutVariable& v : check.klayout->variables) {
      deck.variables.emplace_back(v.name, v.value);
    }
    spec.deck = std::move(deck);
    spec.category = so::Category::drc;
  }
  return spec;
}

/// "<variant>@<hash>" (or a bare variant) and the profile's family.
so::PdkPin pdk_pin(const SignoffRequest& request) {
  so::PdkPin pin;
  pin.family = request.profile.pdk.family;
  const std::size_t at = request.pdk_pin.find('@');
  pin.variant = request.pdk_pin.substr(0, at);
  if (at != std::string::npos) {
    pin.version_hash = request.pdk_pin.substr(at + 1);
  }
  if (pin.variant.empty() && !request.profile.pdk.variants.empty()) {
    pin.variant = request.profile.pdk.variants.front();
  }
  return pin;
}

std::vector<std::string> message_texts(const so::ItemResult& item) {
  std::vector<std::string> out;
  for (const so::Message& m : item.messages) {
    out.push_back(m.code.empty() ? m.text : m.code + " " + m.text);
  }
  return out;
}

/// The check's result from its checklist item (header).
CheckResult result_of(so::Result result, std::vector<std::string>& messages) {
  switch (result) {
    case so::Result::pass:
      return CheckResult::pass;
    case so::Result::fail:
      return CheckResult::fail;
    case so::Result::waived:
      return CheckResult::waived;
    case so::Result::external:
      return CheckResult::external;
    case so::Result::warning:
      messages.insert(messages.begin(), "passed with warnings");
      return CheckResult::pass;
    case so::Result::not_applicable:
      messages.insert(messages.begin(), "not applicable to this layout");
      return CheckResult::pass;
    case so::Result::not_run:
      break;
  }
  return CheckResult::not_run;
}

const so::ItemResult* find_item(const so::RunResult& run, std::string_view id) {
  const auto it = std::find_if(run.items.begin(), run.items.end(), [id](const so::ItemResult& i) { return i.id == id; });
  return it == run.items.end() ? nullptr : &*it;
}

/// The summary of a run: one item per profile check, in the program's order.
SignoffSummary summary_of(const SignoffRequest& request, const so::ChecklistProfile& checklist,
                          const so::RunResult& run, const std::filesystem::path& folder) {
  SignoffSummary summary;
  summary.profile_id = request.profile.id;
  summary.profile_version = request.profile.version;
  summary.report_folder = folder;
  for (std::size_t i = 0; i < request.profile.checks.size(); ++i) {
    const CheckItem& check = request.profile.checks[i];
    SignoffItem item;
    item.id = check.id;
    item.program_name = check.program_name;
    item.title = check.program_name;
    item.severity = check.severity;
    if (const so::ItemResult* found = find_item(run, checklist.checks[i].id)) {
      item.messages = message_texts(*found);
      item.result = result_of(found->result, item.messages);
    }
    summary.items.push_back(std::move(item));
  }
  const bool complete = run.state == so::RunState::complete;
  summary.ready = complete && so::evaluate_ready(run, checklist, so::WaiverEvaluation{}).ready;
  if (!complete) {
    summary.reason = "sign-off run " + run.run_id + " is incomplete: " + run.incomplete_reason;
  }
  return summary;
}

/// The pinned PDK root of `variant` (`<root>/<variant>/libs.tech/magic`, as
/// `signoff run` finds it), or `fallback`.
std::filesystem::path pdk_root_of(const platform::PlatformServices* services, const std::string& variant,
                                  const std::filesystem::path& fallback) {
  if (!fallback.empty() || services == nullptr || variant.empty()) {
    return fallback;
  }
  auto tech = services->pdks.find_technology(variant);
  if (!tech.ok()) {
    return fallback;
  }
  const std::filesystem::path magic = tech.value().parent_path();
  if (magic.filename() != "magic" || magic.parent_path().filename() != "libs.tech") {
    return fallback;
  }
  return magic.parent_path().parent_path().parent_path();
}

}  // namespace

std::string checklist_item_id(const CheckItem& check) {
  if (check.klayout) {
    return "klayout:" + check.id;
  }
  if (so::default_item(check.id)) {
    return check.id;
  }
  const auto* mapped = std::find_if(kProgramIds.begin(), kProgramIds.end(),
                                    [&check](const auto& entry) { return entry.first == check.id; });
  return mapped == kProgramIds.end() ? check.id : std::string{mapped->second};
}

so::ChecklistProfile to_checklist_profile(const ProgramProfile& profile) {
  so::ChecklistProfile out;
  out.id = profile.id;
  out.version = profile.version;
  out.title = profile.title;
  out.pdk = so::PdkRule{profile.pdk.family, profile.pdk.variants, profile.pdk.required_version,
                        profile.pdk.minimum_version};
  out.slots = slots(profile.slots);
  out.top = top_rule(profile.top);
  out.layers = layer_rules(profile.layers);
  out.requirements = requirements(profile.requirements);
  std::set<std::string> taken;
  for (const CheckItem& check : profile.checks) {
    std::string id = checklist_item_id(check);
    if (!taken.insert(id).second) {
      id = check.id;
      taken.insert(id);
    }
    out.checks.push_back(item_spec(check, std::move(id)));
  }
  return out;
}

ChecklistSignoffPort::ChecklistSignoffPort(ChecklistPortOptions options) : options_(std::move(options)) {}

diag::Outcome<SignoffSummary> ChecklistSignoffPort::run(const SignoffRequest& request, const CancelToken& cancel) {
  if (request.report_base.empty()) {
    // No shared fallback folder (a fixed /tmp path another user could own).
    return diag::make(codes::kSignoffUnavailable, "sign-off: no report folder was given for the checklist run");
  }
  // The session's file system (a sandboxed or redirected one stays in
  // force for the run's reads and its report folder); the local disk only
  // without a session (the CLI's default_ports()).
  platform::LocalFileSystem local;
  platform::FileSystem& files = options_.services != nullptr ? options_.services->files : local;
  platform::SystemClock clock;
  so::RunRequest run_request;
  run_request.input = request.gds;
  run_request.profile = to_checklist_profile(request.profile);
  run_request.pdk = pdk_pin(request);
  run_request.pdk_root = pdk_root_of(options_.services, run_request.pdk.variant, options_.pdk_root);
  run_request.out_base = request.report_base;
  so::RunContext context{files, clock};
  context.services = options_.services;
  context.magic_compat = options_.magic_compat;
  context.hefesto_version = std::string{version()};
  context.tool_runner = so::signoff_host().tool_runner;
  // The export's cancel flag reaches the run between items.
  context.progress = [&cancel, &context](const so::ItemSpec&, std::size_t, std::size_t) {
    if (cancel.requested()) {
      context.cancel.store(true, std::memory_order_relaxed);
    }
  };
  so::add_default_evaluators(context, so::signoff_host().klayout);
  so::register_tapeout_providers(context.providers);
  if (request.fill != FillFreshness::unknown) {
    context.providers.set_fill_status(std::make_shared<so::FillStateProvider>(
        request.fill == FillFreshness::current ? fill::FillStatus::current : fill::FillStatus::stale));
  }
  auto ran = so::run_signoff(run_request, context);
  if (!ran.ok()) {
    return ran.error();
  }
  return summary_of(request, run_request.profile, ran.value(), run_request.out_base / ran.value().run_id);
}

}  // namespace hefesto::tapeout::shuttle
