// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Provider-backed items, fallbacks and the LVS command provider (see
// hefesto/tapeout/signoff/providers/evaluators.hpp; design D6,
// Q-TAPEOUT-42, -64, -92).
//
// Owner: PROVIDERS.

#include <memory>
#include <nlohmann/json.hpp>
#include <string>
#include <utility>

#include "hefesto/diag/diagnostic.hpp"
#include "hefesto/pdk/sha256.hpp"
#include "hefesto/tapeout/signoff/session/session.hpp"
#include "hefesto/tapeout/signoff/drc/magic_drc.hpp"
#include "hefesto/tapeout/signoff/providers/evaluators.hpp"
#include "hefesto/tapeout/signoff/session/evaluators.hpp"
#include "hefesto/tapeout/signoff/structure/evaluators.hpp"
#include "tapeout/signoff/model/json_text.hpp"
#include "tapeout/signoff/providers/codes.hpp"

namespace hefesto::tapeout::signoff {

namespace {

using nlohmann::json;

ItemOutcome with_message(Result result, std::string_view code, std::string text) {
  ItemOutcome outcome;
  outcome.result = result;
  outcome.messages.push_back(Message{std::string{code}, std::move(text), std::nullopt});
  return outcome;
}

ItemOutcome not_available(const ItemSpec& spec) {
  const std::string title = spec.title.empty() ? spec.id : spec.title;
  return with_message(Result::not_run, provider_codes::kNotAvailable, title + ": not available in this build");
}

bool pair_of_counts_equal(const json& entry) {
  return entry.is_array() && entry.size() == 2 && entry[0] == entry[1];
}

bool empty_lists(const json& value) {
  if (!value.is_array()) {
    return value.is_null();
  }
  for (const auto& side : value) {
    if (side.is_array() && !side.empty()) {
      return false;
    }
  }
  return true;
}

void check_field(const json& pair, const char* key, bool ok, LvsPairSummary& summary) {
  if (!pair.contains(key) || !ok) {
    summary.problems.push_back(std::string{key} + " differ");
  }
}

bool pins_only(const json& entry) {
  return entry.is_object() && entry.size() == 1 && entry.contains("pins");
}

bool pair_of_lists_equal(const json& pins) {
  return pins.is_array() && pins.size() == 2 && pins[0] == pins[1];
}

diag::Outcome<LvsPairSummary> summarize_pair(const json& pair) {
  if (!pair.is_object() || !pair.contains("name") || !pair["name"].is_array() || pair["name"].size() != 2 ||
      !pair["name"][0].is_string() || !pair["name"][1].is_string()) {
    return diag::make(provider_codes::kLvsMalformed, "LVS JSON pair has no name pair");
  }
  LvsPairSummary summary;
  summary.layout_cell = pair["name"][0].get<std::string>();
  summary.reference_cell = pair["name"][1].get<std::string>();
  check_field(pair, "devices", pair.contains("devices") && pair_of_counts_equal(pair["devices"]), summary);
  check_field(pair, "nets", pair.contains("nets") && pair_of_counts_equal(pair["nets"]), summary);
  for (const char* key : {"badnets", "badelements", "properties"}) {
    if (pair.contains(key) && !empty_lists(pair[key])) {
      summary.problems.push_back(std::string{key} + " listed");
    }
  }
  if (pair.contains("pins") && pair["pins"].is_array() && pair["pins"].size() == 2 && pair["pins"][0] != pair["pins"][1]) {
    summary.problems.emplace_back("pins differ");
  }
  summary.unique_match = summary.problems.empty();
  return summary;
}

ProviderInput provider_input(ItemContext& item, const structure::StructureTable* records, SignoffSession* session) {
  return ProviderInput{item.request, records,      session, item.context.cancel, item.evidence_dir,
                       &item.spec,   item.run.top, &item.context.files,
                       item.run.key.input_sha256};
}

const structure::StructureTable* records_of(ItemContext& item, structure::StructurePass* pass) {
  if (pass == nullptr) {
    return nullptr;
  }
  const auto& table = pass->table(item);
  return table.ok() ? &table.value() : nullptr;
}

template <typename Provider>
ItemOutcome run_provider(Provider* provider, ItemContext& item, structure::StructurePass* pass, SignoffSession* session) {
  return provider->run(provider_input(item, records_of(item, pass), session));
}

// The run's read-back session for a provider adapter that queries it (the
// seal ring and density adapters, Q-TAPEOUT-322, -323); nullptr when it
// cannot be opened (the adapter then falls back or reports not-run).
SignoffSession* session_for(ItemContext& item, const std::shared_ptr<SessionCache>& sessions) {
  if (!sessions) {
    return nullptr;
  }
  auto got = sessions->get(item);
  return got.ok() ? got.value() : nullptr;
}

void wrap_with_provider(RunContext& context, const std::string& kind, std::shared_ptr<structure::StructurePass> pass,
                        std::shared_ptr<SessionCache> sessions, bool fill) {
  auto it = context.evaluators.find(kind);
  ItemEvaluator fallback = it == context.evaluators.end() ? ItemEvaluator{} : it->second;
  context.evaluators[kind] = [fallback, pass, sessions, fill](ItemContext& item) {
    auto& providers = item.context.providers;
    if (fill && providers.fill_status() != nullptr) {
      return run_provider(providers.fill_status(), item, pass.get(), nullptr);
    }
    if (!fill && providers.seal_ring() != nullptr) {
      // The session is opened only for a profile that requires a seal ring.
      SignoffSession* session =
          item.request.profile.requirements.seal_ring ? session_for(item, sessions) : nullptr;
      return run_provider(providers.seal_ring(), item, pass.get(), session);
    }
    return fallback ? fallback(item) : not_available(item.spec);
  };
}

}  // namespace

diag::Outcome<std::vector<LvsPairSummary>> read_lvs_json(std::string_view text, std::size_t max_bytes) {
  if (text.size() > max_bytes) {
    return diag::make(provider_codes::kLvsTooLarge, "LVS JSON file is larger than " + std::to_string(max_bytes) + " bytes");
  }
  if (detail::json_too_deep(text)) {
    return diag::make(provider_codes::kLvsMalformed, "LVS JSON file nests deeper than 64 levels");
  }
  const json doc = json::parse(text, nullptr, false);
  if (doc.is_discarded() || !doc.is_array()) {
    return diag::make(provider_codes::kLvsMalformed, "LVS JSON file is not a JSON array of compared pairs");
  }
  std::vector<LvsPairSummary> pairs;
  for (const auto& entry : doc) {
    // netgen (and Hefesto's lvs, which writes its format) lists the pin
    // comparison of each device class as an object with only `pins` before
    // the circuit pairs (Q-TAPEOUT-327): equal pins carry no pair; unequal
    // ones are a problem of the run.
    if (pins_only(entry)) {
      if (!pair_of_lists_equal(entry["pins"])) {
        pairs.push_back(LvsPairSummary{"(device pins)", "(device pins)", false, {"pins differ"}});
      }
      continue;
    }
    auto pair = summarize_pair(entry);
    if (!pair.ok()) {
      return pair.error();
    }
    pairs.push_back(std::move(pair).value());
  }
  return pairs;
}

ProviderOutcome lvs_outcome(const std::vector<LvsPairSummary>& pairs, const ItemSpec& spec) {
  ProviderOutcome outcome;
  bool clean = !pairs.empty();
  for (const LvsPairSummary& p : pairs) {
    clean = clean && p.unique_match;
    std::string text = p.layout_cell + " vs " + p.reference_cell + ": ";
    if (p.unique_match) {
      text += "unique match";
    } else {
      for (std::size_t i = 0; i < p.problems.size(); ++i) {
        text += (i == 0 ? "" : ", ") + p.problems[i];
      }
    }
    outcome.messages.push_back(Message{std::string{provider_codes::kLvsPair}, std::move(text), std::nullopt});
  }
  if (pairs.empty()) {
    outcome.messages.push_back(Message{std::string{provider_codes::kLvsMalformed}, "the LVS JSON file lists no pair",
                                       std::nullopt});
  }
  outcome.result = clean ? Result::pass : failure_result(spec);
  return outcome;
}

std::string netgen_setup_path(std::string_view variant) {
  return "libs.tech/netgen/" + std::string{variant} + "_setup.tcl";
}

ProviderOutcome LvsCommandProvider::run(const ProviderInput& input) {
  const ChecklistProfile& profile = input.request.profile;
  if (!input.request.netlist) {
    if (!profile.requirements.lvs) {
      return with_message(Result::not_applicable, provider_codes::kNoNetlist,
                          "not-applicable: no reference netlist is set");
    }
    return with_message(Result::not_run, provider_codes::kNoNetlist,
                        "not run: no reference netlist; set it with signoff run -netlist <file> or the project's LVS "
                        "reference netlist setting");
  }
  if (input.session == nullptr || input.top.empty()) {
    return with_message(Result::not_run, provider_codes::kNotAvailable, "not run: no sign-off session for LVS");
  }
  const platform::Path setup =
      input.request.pdk_root / input.request.pdk.variant / netgen_setup_path(input.request.pdk.variant);
  const platform::Path log = input.evidence_dir / "comp.out";
  const platform::Path json_path = input.evidence_dir / "comp.json";
  if (input.files != nullptr) {
    (void)input.files->create_directories(input.evidence_dir);
  }
  // A mismatch fails the command too; the JSON file decides the item.
  (void)input.session->run("lvs -layout " + quote_word(input.top) + " " +
                           quote_word(input.request.netlist->generic_string()) + " " +
                           quote_word(setup.generic_string()) + " " + quote_word(log.generic_string()) + " -json");
  if (input.files == nullptr || !input.files->exists(json_path)) {
    return with_message(Result::not_run, provider_codes::kNoJson,
                        "not run: lvs wrote no JSON file " + json_path.filename().generic_string());
  }
  auto text = input.files->read_at_most(json_path, kMaxProviderFileBytes + 1);
  auto pairs = text.ok() ? read_lvs_json(text.value()) : diag::Outcome<std::vector<LvsPairSummary>>{text.error()};
  if (!pairs.ok()) {
    return with_message(Result::not_run, pairs.error().code, "not run: " + pairs.error().text);
  }
  ProviderOutcome outcome = lvs_outcome(pairs.value(), input.spec != nullptr ? *input.spec : ItemSpec{});
  const std::string folder = input.evidence_dir.filename().generic_string();
  outcome.evidence = {folder + "/comp.out", folder + "/comp.json"};
  if (auto netlist = input.files->read(*input.request.netlist); netlist.ok()) {
    pdk::Sha256 hash;
    hash.update(netlist.value());
    outcome.fingerprint.set("file:netlist", hash.finish_hex());
  }
  return outcome;
}

diag::Status register_builtin_providers(ProviderRegistry& registry) {
  registry.set_lvs(std::make_shared<LvsCommandProvider>());
  return diag::Done{};
}

void add_provider_evaluators(RunContext& context, std::shared_ptr<structure::StructurePass> pass,
                             std::shared_ptr<SessionCache> sessions) {
  for (const char* kind : {"density", "em-ir"}) {
    const bool density = std::string_view{kind} == "density";
    context.evaluators[kind] = [pass, density, sessions](ItemContext& item) {
      auto& providers = item.context.providers;
      if (density && providers.density() != nullptr) {
        return run_provider(providers.density(), item, pass.get(), session_for(item, sessions));
      }
      if (!density && providers.reliability() != nullptr) {
        return run_provider(providers.reliability(), item, pass.get(), nullptr);
      }
      return not_available(item.spec);
    };
  }
  wrap_with_provider(context, "fill", pass, sessions, true);
  wrap_with_provider(context, "seal-ring", pass, sessions, false);
  context.evaluators["lvs"] = [pass, sessions](ItemContext& item) {
    LvsProvider* provider = item.context.providers.lvs();
    if (provider == nullptr) {
      return not_available(item.spec);
    }
    SignoffSession* session = nullptr;
    if (item.request.netlist && sessions) {
      auto got = sessions->get(item);
      session = got.ok() ? got.value() : nullptr;
    }
    return run_provider(provider, item, pass.get(), session);
  };
}

}  // namespace hefesto::tapeout::signoff
