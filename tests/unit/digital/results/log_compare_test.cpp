// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The log viewer model and run comparison (tasks.md 11.3, 11.7;
// digital-flow-results "Log viewer", "Comparing runs"; golden DF-RES-04,
// DF-RES-12; Q-DIGITAL-29). The 300 MiB log of "Large log" is generated on
// the fly by a RangeSource (nothing is written to disk); its peak memory is
// the index plus one page and is printed for the record. Native (design D5).
// Owner: RESULTS.

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <chrono>
#include <cstring>
#include <iostream>
#include <string>

#include "hefesto/digital/codes.hpp"
#include "hefesto/digital/results/compare.hpp"
#include "hefesto/digital/results/log.hpp"

namespace results = hefesto::digital::results;
namespace codes = hefesto::digital::codes;
using results::LogSeverity;

namespace {

/// A log of fixed 64-byte lines ("line ... \n"), every 1,000,000th a warning, generated from the offset.
class GeneratedLog final : public results::RangeSource {
 public:
  explicit GeneratedLog(std::uint64_t bytes) : bytes_(bytes) {}
  std::uint64_t size() override { return bytes_; }
  hefesto::diag::Outcome<std::string> read(std::uint64_t offset, std::size_t length) override {
    const std::uint64_t end = std::min<std::uint64_t>(bytes_, offset + length);
    std::string out;
    out.reserve(hefesto::digital::to_size(end - offset));
    for (std::uint64_t at = offset; at < end;) {
      const std::uint64_t line = at / kLine;
      const std::string text = line_text(line);
      const auto from = hefesto::digital::to_size(at % kLine);
      const auto take = hefesto::digital::to_size(std::min<std::uint64_t>(kLine - from, end - at));
      out.append(text, from, take);
      at += take;
    }
    return out;
  }
  static std::string line_text(std::uint64_t line) {
    std::string text = (line % 1'000'000 == 0 ? "[WARNING GRT-0001] " : "info ") + std::to_string(line);
    text.resize(kLine - 1, '.');
    return text + "\n";
  }
  static constexpr std::uint64_t kLine = 64;

 private:
  std::uint64_t bytes_;
};

results::RunResults run(std::string tag, std::string design, std::string metrics_json,
                        std::vector<std::pair<std::string, std::string>> config = {}) {
  results::RunResults r;
  r.summary.tag = std::move(tag);
  r.summary.design = std::move(design);
  r.metrics = results::read_metrics_json(metrics_json);
  r.config = std::move(config);
  return r;
}

}  // namespace

TEST_CASE("Large log", "[cap:digital-flow-results][req:Log viewer]") {
  constexpr std::uint64_t kBytes = 300ULL << 20U;  // 300 MiB
  auto view = results::LogView::open(std::make_unique<GeneratedLog>(kBytes));
  REQUIRE(view.ok());
  CHECK(view.value().paged());
  CHECK(view.value().line_count() == kBytes / GeneratedLog::kLine);
  auto page = view.value().page(4'911'104, 3);  // 4,911,104 = 1,199 * 4,096: a checkpoint
  REQUIRE(page.ok());
  REQUIRE(page.value().size() == 3);
  CHECK(page.value()[0].text == GeneratedLog::line_text(4'911'104).substr(0, 63));
  CHECK(page.value()[0].number == 4'911'105);
  const std::size_t index_bytes = view.value().memory_bytes();
  // One 8-byte offset per 4,096 lines: about 9.4 KiB for 4.9 M lines, far below the file size.
  CHECK(index_bytes < (64U << 10U));
  results::LogFilter warnings;
  warnings.severities = {LogSeverity::warning};
  auto found = view.value().find(warnings, 999'000, 2);
  REQUIRE(found.ok());
  REQUIRE(found.value().size() == 2);
  CHECK(found.value()[0].number == 1'000'001);
  CHECK(found.value()[1].number == 2'000'001);
  std::cout << "DF-RES-04: 300 MiB flow.log, paged mode, index " << index_bytes << " bytes (peak above baseline: index "
            << "plus one page)\n";
}

TEST_CASE("Small logs load whole; following a growing log adds its new lines",
          "[cap:digital-flow-results][req:Log viewer]") {
  auto view = results::LogView::open(results::memory_range("a\r\nb\n"));
  REQUIRE(view.ok());
  CHECK_FALSE(view.value().paged());
  CHECK(view.value().line_count() == 2);
  auto page = view.value().page(0, 10);
  REQUIRE(page.ok());
  CHECK(page.value()[0].text == "a");
  CHECK(page.value()[1].text == "b");
}

TEST_CASE("Following a growing file, in whole and paged mode", "[cap:digital-flow-results][req:Log viewer]") {
  class Growing final : public results::RangeSource {
   public:
    std::string text;
    std::uint64_t size() override { return text.size(); }
    hefesto::diag::Outcome<std::string> read(std::uint64_t offset, std::size_t length) override {
      return offset >= text.size() ? std::string{} : text.substr(hefesto::digital::to_size(offset), length);
    }
  };
  for (const std::uint64_t threshold : {std::uint64_t{1} << 20U, std::uint64_t{4}}) {
    auto source = std::make_unique<Growing>();
    Growing* raw = source.get();
    raw->text = "one\ntw";
    results::ResultLimits limits;
    limits.log_paged_threshold = threshold;
    limits.log_index_stride = 2;
    auto view = results::LogView::open(std::move(source), limits);
    REQUIRE(view.ok());
    CHECK(view.value().line_count() == 2);
    raw->text += "o\nthree\nfour\n";
    auto added = view.value().follow();
    REQUIRE(added.ok());
    CHECK(added.value() == 2);
    auto page = view.value().page(1, 3);
    REQUIRE(page.ok());
    REQUIRE(page.value().size() == 3);
    CHECK(page.value()[0].text == "two");
    CHECK(page.value()[2].text == "four");
  }
}

TEST_CASE("Severity and text filters", "[cap:digital-flow-results][req:Log viewer]") {
  auto view = results::LogView::open(results::memory_range(
      "Running 'Yosys.Synthesis'\n[WARNING GRT-0012] x\nOverriding minimum distance\n[ERROR DRT-0001] y\n"));
  REQUIRE(view.ok());
  view.value().set_severity_sets(results::line_set("Overriding minimum distance\n"), {});
  results::LogFilter f;
  f.severities = {LogSeverity::warning};
  auto w = view.value().find(f, 0, 10);
  REQUIRE(w.ok());
  REQUIRE(w.value().size() == 2);
  CHECK(w.value()[1].text == "Overriding minimum distance");  // a warning.log line
  f.severities = {LogSeverity::error};
  CHECK(view.value().find(f, 0, 10).value().size() == 1);
  results::LogFilter text;
  text.text = "Yosys";
  CHECK(view.value().find(text, 0, 10).value().at(0).number == 1);
}

TEST_CASE("Metric change", "[cap:digital-flow-results][req:Comparing runs]") {
  const auto base = run("RUN_A", "spm", R"({"design__instance__area": 1200})");
  const auto other = run("RUN_B", "spm", R"({"design__instance__area": 1140})");
  const auto c = results::compare_runs(base, other);
  REQUIRE(c.metrics.size() == 1);
  CHECK(c.metrics[0].values[1] == "1140");
  CHECK(c.metrics[0].deltas[1].absolute == "-60");
  CHECK(c.metrics[0].deltas[1].relative == "-5.00 %");
  CHECK(c.metrics[0].deltas[1].verdict == results::Verdict::better);
}

TEST_CASE("Configuration change", "[cap:digital-flow-results][req:Comparing runs]") {
  const auto base = run("RUN_A", "spm", "{}", {{"FP_CORE_UTIL", "45"}, {"OLD", "1"}});
  const auto other = run("RUN_B", "spm", "{}", {{"FP_CORE_UTIL", "40"}, {"NEW", "true"}});
  const auto c = results::compare_runs(base, other);
  REQUIRE(c.config.size() == 3);
  CHECK(c.config[0] == results::ConfigChange{"FP_CORE_UTIL", results::ChangeKind::changed, "45", "40"});
  CHECK(c.config[1].kind == results::ChangeKind::removed);
  CHECK(c.config[2] == results::ConfigChange{"NEW", results::ChangeKind::added, "", "true"});
}

TEST_CASE("Comparing more than two runs, a baseline choice, other designs and the disabled layout diff (DF-RES-12)",
          "[cap:digital-flow-results][req:Comparing runs]") {
  auto a = run("RUN_A", "spm", R"({"timing__setup__ws": 2.0, "x__y": 0})");
  auto b = run("RUN_B", "spm", R"({"timing__setup__ws": 2.5})");
  auto c = run("RUN_C", "counter", R"({"timing__setup__ws": 1.5, "x__y": 3})");
  a.summary.librelane_version = "3.0.17";
  b.summary.librelane_version = "3.0.18";
  const std::array<const results::RunResults*, 3> runs{&a, &b, &c};
  const auto cmp = results::compare_runs(runs, 1);
  CHECK(cmp.baseline == 1);
  REQUIRE(cmp.metrics.size() == 2);
  CHECK(cmp.metrics[0].values.size() == 3);
  CHECK(cmp.metrics[0].deltas[0].verdict == results::Verdict::worse);   // 2.0 vs 2.5: setup slack, higher is better
  CHECK(cmp.metrics[0].deltas[2].relative == "-40.00 %");
  CHECK(cmp.metrics[1].deltas[2].relative == "n/a");  // missing in the baseline
  CHECK_FALSE(cmp.layout_diff_available);
  CHECK(cmp.layout_diff_notice.find("hefesto-collaboration-and-diff") != std::string::npos);
  int different = 0;
  bool layout = false;
  for (const auto& d : cmp.diagnostics) {
    different += d.code == codes::kDifferentDesigns ? 1 : 0;
    layout = layout || d.code == codes::kLayoutDiff;
  }
  CHECK(different == 1);
  CHECK(layout);
  REQUIRE(cmp.environment.size() == 1);
  CHECK(cmp.environment[0] == results::EnvironmentChange{"librelane_version", "3.0.18", "3.0.17"});
  const auto zero = results::compare_runs(run("A", "d", R"({"design__die__area": 0})"),
                                          run("B", "d", R"({"design__die__area": 5})"));
  CHECK(zero.metrics[0].deltas[1].relative == "n/a");
  CHECK(zero.metrics[0].deltas[1].verdict == results::Verdict::worse);
  CHECK(results::comparison_text(zero).find("design__die__area") != std::string::npos);
}

TEST_CASE("Comparing runs at a large metric count stays linear", "[cap:digital-flow-results][req:Comparing runs]") {
  // Regression: each row looked every run's metric up with a linear scan, so
  // two runs near the 1,000,000-metric limit took about 10^12 comparisons.
  constexpr std::size_t kCount = 100'000;
  results::RunResults a;
  results::RunResults b;
  for (std::size_t i = 0; i < kCount; ++i) {
    const std::string name = "m__n" + std::to_string(i);
    a.metrics.items.push_back(results::Metric{name, results::MetricKind::number, "1", 1.0});
    b.metrics.items.push_back(results::Metric{name, results::MetricKind::number, "2", 2.0});
  }
  const auto start = std::chrono::steady_clock::now();
  const auto cmp = results::compare_runs(a, b);
  const auto elapsed = std::chrono::steady_clock::now() - start;
  REQUIRE(cmp.metrics.size() == kCount);
  CHECK(cmp.metrics.back().values[1] == "2");
  CHECK(cmp.metrics.back().deltas[1].absolute == "1");
  CHECK(elapsed < std::chrono::seconds{30});
}
