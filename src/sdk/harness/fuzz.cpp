// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The importer fuzz loop. Owner: HARNESS.

#include "fuzz.hpp"

#include <algorithm>
#include <chrono>
#include <charconv>
#include <fstream>
#include <sstream>
#include <string>
#include <system_error>

#include "results.hpp"
#include "runner.hpp"
#include "tcl_scripts.hpp"

namespace hefesto::plugin_test {
namespace {

namespace fs = std::filesystem;

constexpr std::uint32_t kFirstBatchRuns = 50;
constexpr std::uint32_t kMaxBatchRuns = 20000;
constexpr double kBatchSeconds = 30.0;
constexpr std::uint32_t kSessionSlackSeconds = 120;

// Runs for the next batch: what the last batch's rate fits into the time
// left (at most 30 s and 20 000 runs), at least one.
std::uint32_t next_batch_runs(double runs_per_second, double seconds_left) {
  const double budget = std::min(seconds_left, kBatchSeconds) * runs_per_second;
  return static_cast<std::uint32_t>(std::clamp(budget, 1.0, static_cast<double>(kMaxBatchRuns)));
}

std::uint64_t number(const std::string& text) {
  std::uint64_t value = 0;
  std::from_chars(text.data(), text.data() + text.size(), value);
  return value;
}

// Adds the batch's `stats` record to `totals`; false when the batch did not
// run to its end.
bool add_batch(const fs::path& work, FuzzTotals& totals) {
  std::ifstream in(work / kResultsFile);
  std::string line;
  bool ended = false;
  while (std::getline(in, line)) {
    const auto f = record_fields(line);
    if (f[0] == "stats" && f.size() >= 5) {
      totals.runs += number(f[1]);
      totals.accepted += number(f[2]);
      totals.refused += number(f[3]);
      totals.corpus = number(f[4]);
    }
    ended = ended || f[0] == "end";
  }
  return ended;
}

void seed_corpus(const Options& options, const fs::path& work) {
  if (!options.fuzz->corpus) {
    return;
  }
  std::error_code ec;
  for (const auto& entry : fs::directory_iterator(*options.fuzz->corpus, ec)) {
    if (entry.is_regular_file()) {
      fs::copy_file(entry.path(), work / kCorpusDir / entry.path().filename(), ec);
    }
  }
}

void echo_console(const fs::path& work, std::FILE* out) {
  std::ifstream console(work / kConsoleFile);
  std::ostringstream text;
  text << console.rdbuf();
  std::fputs(text.str().c_str(), out);
}

}  // namespace

int run_fuzz(const Options& options, const PluginUnderTest& plugin, std::FILE* out) {
  const FuzzOptions& fuzz = *options.fuzz;
  const fs::path work = make_work_folder(options, {}, "fuzz-importer", 0);
  fs::create_directories(work / kCorpusDir);
  seed_corpus(options, work);
  const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(fuzz.seconds);
  FuzzTotals totals;
  std::uint32_t runs = kFirstBatchRuns;
  for (std::uint32_t batch = 0;; ++batch) {
    const std::chrono::duration<double> left = deadline - std::chrono::steady_clock::now();
    if (left.count() <= 0) {
      break;
    }
    const FuzzBatch spec{fuzz.format, fuzz.seed + batch, runs, fuzz.max_len, 256};
    std::ofstream(work / kFuzzFile, std::ios::binary) << fuzz_script(spec);
    std::error_code ec;
    fs::remove(work / kResultsFile, ec);
    const SessionPlan plan{work, {kPreludeFile, kFuzzFile, kEpilogueFile}, {}, true,
                           static_cast<std::uint32_t>(kBatchSeconds) + kSessionSlackSeconds,
                           "fuzz batch " + std::to_string(batch)};
    const SessionOutcome outcome = run_session(options, plugin, plan);
    ++totals.batches;
    echo_console(work, out);
    if (!add_batch(work, totals)) {
      std::fprintf(out, "hefesto-plugin-test: fuzz batch %u stopped before its end (exit status %d); work folder %s\n",
                   batch, outcome.exit_status, work.c_str());
      return kExitFailed;
    }
    const double rate = static_cast<double>(runs) / std::max(outcome.seconds, 0.001);
    runs = next_batch_runs(rate, std::chrono::duration<double>(deadline - std::chrono::steady_clock::now()).count());
  }
  std::fprintf(out, "fuzz %s: %llu runs, %llu accepted, %llu refused, corpus %llu, %u batches\n", fuzz.format.c_str(),
               static_cast<unsigned long long>(totals.runs), static_cast<unsigned long long>(totals.accepted),
               static_cast<unsigned long long>(totals.refused), static_cast<unsigned long long>(totals.corpus),
               totals.batches);
  std::error_code ec;
  if (!options.keep) {
    fs::remove_all(work, ec);
  }
  return totals.runs > 0 ? kExitPassed : kExitFailed;
}

}  // namespace hefesto::plugin_test
