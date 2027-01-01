// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The seal ring, fill and density provider adapters (see
// hefesto/tapeout/signoff/providers/tapeout_providers.hpp; design D6,
// Q-TAPEOUT-42, -50, -322, -323). The seal ring and fill changes' code is
// used read-only.
//
// Owner: PROVIDERS (round 3, INTEGRATION 18.1).

#include "hefesto/tapeout/signoff/providers/tapeout_providers.hpp"

#include <cmath>
#include <cstdio>
#include <memory>
#include <string>
#include <utility>

#include "hefesto/db/cell.hpp"
#include "hefesto/editor/editor_state.hpp"
#include "hefesto/tapeout/fill/api.hpp"
#include "hefesto/tapeout/fill/codes.hpp"
#include "hefesto/tapeout/fill/report/report.hpp"
#include "hefesto/tapeout/fill/recipe/catalog.hpp"
#include "hefesto/tapeout/sealring/place/place.hpp"
#include "hefesto/tapeout/signoff/drc/magic_drc.hpp"
#include "hefesto/tapeout/signoff/session/session.hpp"
#include "hefesto/tapeout/signoff/structure/items.hpp"
#include "hefesto/tapeout/signoff/structure/table.hpp"
#include "tapeout/signoff/providers/codes.hpp"

namespace hefesto::tapeout::signoff {

namespace {

ItemOutcome outcome_of(ItemResult r) {
  ItemOutcome o;
  o.result = r.result;
  o.messages = std::move(r.messages);
  o.markers = std::move(r.markers);
  o.unlisted_markers = r.unlisted_markers;
  return o;
}

ItemOutcome with_message(Result result, std::string_view code, std::string text) {
  ItemOutcome outcome;
  outcome.result = result;
  outcome.messages.push_back(Message{std::string{code}, std::move(text), std::nullopt});
  return outcome;
}

std::int64_t to_dbu(db::Coord internal, double um_per_unit) {
  return static_cast<std::int64_t>(std::llround(static_cast<double>(internal) * um_per_unit * 1000.0));
}

Geometry box_in_dbu(const db::Rect& r, double um_per_unit) {
  Geometry g;
  g.kind = GeometryKind::box;
  g.points = {Point{to_dbu(r.x0, um_per_unit), to_dbu(r.y0, um_per_unit)},
              Point{to_dbu(r.x1, um_per_unit), to_dbu(r.y1, um_per_unit)}};
  return g;
}

// The record-based decision (the fallback of Q-TAPEOUT-64), or not-run when
// the structural pass did not run.
ItemOutcome seal_ring_from_records(const ProviderInput& input) {
  if (input.records == nullptr) {
    return with_message(Result::not_run, provider_codes::kNotAvailable,
                        "not run: no structure table for the seal ring item");
  }
  return outcome_of(structure::check_seal_ring_presence(*input.records, input.request.profile));
}

std::string fixed3(double value) {
  std::string text(32, '\0');
  const int n = std::snprintf(text.data(), text.size(), "%.3f", value);
  text.resize(n > 0 ? static_cast<std::size_t>(n) : 0U);
  return text;
}

// One message per failing rule: the global value or the failing windows.
void add_rule_findings(const fill::RuleResult& rule, const std::string& top, double um_per_unit, ItemOutcome& out) {
  if (rule.pass || !rule.checked) {
    return;
  }
  std::size_t failing = 0;
  for (const fill::DensityWindow& w : rule.windows) {
    if (!w.pass) {
      ++failing;
      out.markers.push_back(Marker{rule.rule_id, top, std::nullopt, box_in_dbu(w.window, um_per_unit)});
    }
  }
  std::string text = rule.rule_id + " (" + rule.layer + "): ";
  text += rule.global_value ? "density " + fixed3(*rule.global_value) : std::to_string(failing) + " windows fail";
  text += rule.blocking ? "" : " (not blocking)";
  out.messages.push_back(Message{std::string{fill::codes::kDensityViolation}, std::move(text), std::nullopt});
}

}  // namespace

ItemOutcome density_item_outcome(const fill::DensityReport& report, const ItemSpec& spec, const std::string& top) {
  ItemOutcome out;
  for (const fill::RuleResult& rule : report.rules) {
    add_rule_findings(rule, top, report.um_per_unit, out);
  }
  // The density run's own notes (boundary fallback, violations, native
  // results, rules stopped at a limit) are kept with their codes.
  for (const diag::Diagnostic& note : report.notes) {
    out.messages.push_back(Message{note.code, note.text, std::nullopt});
  }
  out.result = report.pass ? Result::pass : failure_result(spec);
  out.fingerprint.set("density:rule_set", report.rule_set);
  return out;
}

namespace {

struct LoadedTop {
  SignoffSession* session = nullptr;
  db::CellDef* top = nullptr;
};

// The session's loaded top cell, or why the item cannot run.
diag::Outcome<LoadedTop> loaded_top(const ProviderInput& input) {
  if (input.session == nullptr || input.top.empty()) {
    return diag::make(provider_codes::kNotAvailable, "not run: no sign-off session for this item");
  }
  db::CellDef* top = input.session->root();
  if (top == nullptr) {
    auto loaded = input.session->load_top(input.top);
    if (!loaded.ok()) {
      return loaded.error();
    }
    top = loaded.value();
  }
  return LoadedTop{input.session, top};
}

diag::Outcome<fill::RecipeCatalog> density_catalog(const ProviderInput& input) {
  fill::CatalogSources sources;
  sources.fs = input.files;
  sources.pdk_variant = input.request.pdk.variant;
  if (!input.request.pdk_root.empty()) {
    sources.pdk_root = input.request.pdk_root / input.request.pdk.variant;
  }
  return fill::load_catalog(sources, fill::Limits{});
}

// Writes the density reports (Q-TAPEOUT-50) into the evidence folder and
// lists the ones written (a too-small layout in magic-compat mode has only
// the reference log, Q-TAPEOUT-247).
void write_density_evidence(const ProviderInput& input, const fill::DensityReport& report, ItemOutcome& out) {
  if (input.files == nullptr) {
    return;
  }
  (void)input.files->create_directories(input.evidence_dir);
  (void)fill::write_reports(report, fill::ReportPaths{input.evidence_dir, input.top, input.files});
  const std::string folder = input.evidence_dir.filename().generic_string();
  for (const char* suffix : {".json", ".txt", ".check_density.log"}) {
    if (input.files->exists(input.evidence_dir / (input.top + suffix))) {
      out.evidence.push_back(folder + "/" + input.top + suffix);
    }
  }
}

// The note that stops the verdict: the layout is under the density grid
// (TAPEOUT-DENSITY-001; magic-compat ON measures the tiles first and
// returns the report with this note, Q-TAPEOUT-247).
const diag::Diagnostic* too_small_note(const fill::DensityReport& report) {
  for (const diag::Diagnostic& note : report.notes) {
    if (note.code == fill::codes::kLayoutTooSmall) {
      return &note;
    }
  }
  return nullptr;
}

}  // namespace

ProviderOutcome SealRingQueryProvider::run(const ProviderInput& input) {
  if (!input.request.profile.requirements.seal_ring) {
    return seal_ring_from_records(input);  // not-applicable, as the fallback says
  }
  auto loaded = loaded_top(input);
  if (!loaded.ok() || loaded.value().session->editor().technology == nullptr) {
    return seal_ring_from_records(input);
  }
  const auto found = sealring::place::find_seal_ring(loaded.value().session->editor(), *loaded.value().top);
  if (!found) {
    return seal_ring_from_records(input);
  }
  const double scale = loaded.value().session->output_scale();
  ItemOutcome out;
  out.result = Result::pass;
  out.messages.push_back(Message{std::string{provider_codes::kSealRingFound},
                                 "Seal ring " + found->recipe + " found: instance " + found->instance + " of " +
                                     input.top,
                                 std::nullopt});
  out.markers.push_back(Marker{"seal-ring-outer", input.top, std::nullopt, box_in_dbu(found->outer, scale)});
  out.markers.push_back(Marker{"seal-ring-inner", input.top, std::nullopt, box_in_dbu(found->inner, scale)});
  out.fingerprint.set("seal-ring:recipe", found->recipe);
  return out;
}

ProviderOutcome FillStateProvider::run(const ProviderInput& input) {
  if (input.records == nullptr) {
    return with_message(Result::not_run, provider_codes::kNotAvailable,
                        "not run: no structure table for the fill item");
  }
  ItemOutcome out = outcome_of(structure::check_fill_presence(*input.records, input.request.profile));
  if (out.result != Result::warning || status_ == fill::FillStatus::none) {
    return out;  // not required, no fill cell, or nothing known about it
  }
  std::erase_if(out.messages, [](const Message& m) { return m.code == provider_codes::kFillFreshnessUnknown; });
  if (status_ == fill::FillStatus::current) {
    out.result = Result::pass;
    return out;
  }
  out.result = failure_result(input.spec != nullptr ? *input.spec : ItemSpec{});
  out.messages.push_back(Message{std::string{provider_codes::kFillStale},
                                 "The fill of " + input.top +
                                     " is stale: the layout changed after fillgen run; generate the fill again and "
                                     "export",
                                 std::nullopt});
  return out;
}

ProviderOutcome WrittenFillProvider::run(const ProviderInput& input) {
  const fill::WrittenLayout* layout = written_ != nullptr ? written_->find(input.input_sha256) : nullptr;
  return FillStateProvider{layout != nullptr ? layout->status : fill::FillStatus::none}.run(input);
}

ProviderOutcome DensityCheckProvider::run(const ProviderInput& input) {
  auto loaded = loaded_top(input);
  if (!loaded.ok()) {
    return with_message(Result::not_run, provider_codes::kNotAvailable, loaded.error().text);
  }
  auto catalog = density_catalog(input);
  const fill::RuleSet* rules = catalog.ok() ? fill::default_rule_set(catalog.value(), input.request.pdk.variant) : nullptr;
  if (rules == nullptr) {
    return with_message(Result::not_run, fill::codes::kNoRuleSet,
                        "not run: no density rule set for the PDK " + input.request.pdk.variant);
  }
  fill::DensityRequest request;
  request.session = &loaded.value().session->editor();
  request.top = loaded.value().top;
  request.rules = rules;
  request.controls.cancel = &input.cancel;
  auto report = fill::check(request);
  if (!report.ok()) {
    return with_message(Result::not_run, report.error().code, "not run: " + report.error().text);
  }
  ItemOutcome out;
  if (const diag::Diagnostic* small = too_small_note(report.value())) {
    out = with_message(Result::not_run, small->code, "not run: " + small->text);
    out.fingerprint.set("density:rule_set", report.value().rule_set);
  } else {
    out = density_item_outcome(report.value(), input.spec != nullptr ? *input.spec : ItemSpec{}, input.top);
  }
  write_density_evidence(input, report.value(), out);
  return out;
}

void register_tapeout_providers(ProviderRegistry& registry) {
  registry.set_seal_ring(std::make_shared<SealRingQueryProvider>());
  registry.set_density(std::make_shared<DensityCheckProvider>());
}

}  // namespace hefesto::tapeout::signoff
