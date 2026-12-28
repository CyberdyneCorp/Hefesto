// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// libFuzzer target for EM rule files (capability reliability-em-rules "Rule
// file validation", reliability-ir-drop "Reliability input limits";
// hefesto-testing-strategy "Parser fuzzing"; m10-reliability design D16,
// task 15.1). The input is a rule file: it is read, resolved against the
// reliability test technology (tests/data/reliability/rel.tech), printed as
// `emrules show` lines and looked up for every type, kind, metric and
// direction at three temperatures.
//
// Owner: RULES.

#include <cstddef>
#include <cstdint>
#include <memory>

#include "fuzz_common.hpp"
#include "hefesto/diag/sink.hpp"
#include "hefesto/platform/file_system.hpp"
#include "hefesto/reliability/rules/rules.hpp"
#include "hefesto/tech/loader.hpp"
#include "hefesto/tech/technology.hpp"

namespace {

std::shared_ptr<const hefesto::tech::Technology> technology() {
  static const auto tech = [] {
    hefesto::platform::MemoryFileSystem fs;
    hefesto::diag::NullSink sink;
    auto loaded = hefesto::tech::load_technology_text(hefesto::fuzz::source_file("tests/data/reliability/rel.tech"),
                                                      "/fuzz/rel.tech", fs, hefesto::tech::LoadOptions{}, sink);
    return loaded.ok() ? loaded.value() : hefesto::tech::builtin_technology();
  }();
  return tech;
}

void look_up_everything(const hefesto::reliability::RuleSet& set, const hefesto::tech::Technology& tech) {
  namespace rel = hefesto::reliability;
  hefesto::diag::NullSink sink;
  for (std::size_t t = 0; t < tech.type_count(); ++t) {
    for (const auto kind : {rel::Kind::wire, rel::Kind::via, rel::Kind::contact}) {
      for (const auto metric : {rel::Metric::avg, rel::Metric::peakdir, rel::Metric::rms}) {
        for (const auto dir : {rel::Direction::uni, rel::Direction::bi}) {
          for (const double temp : {-40.0, 100.0, 1e9}) {
            rel::LimitQuery q{static_cast<hefesto::tech::TileType>(t), kind, 0.5, metric, dir, temp};
            (void)set.lookup(q, sink);
          }
        }
      }
    }
  }
}

}  // namespace

extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t* data, std::size_t size) {
  namespace rel = hefesto::reliability;
  auto parsed = rel::parse_rule_file(hefesto::fuzz::as_text(data, size), "/fuzz/em-rules.json");
  if (!parsed.ok()) {
    return 0;
  }
  (void)rel::show_lines(parsed.value());
  hefesto::diag::NullSink sink;
  auto set = rel::resolve_rules(std::move(parsed).value(), *technology(), sink);
  if (set.ok()) {
    look_up_everything(set.value(), *technology());
  }
  return 0;
}
