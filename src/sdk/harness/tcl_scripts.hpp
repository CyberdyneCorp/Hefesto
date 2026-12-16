// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The Tcl the harness runs around a test file (task 16.1, 16.2): the prelude
// that defines the assertion commands, the epilogue that marks a test file
// that ran to its end, and the importer fuzz loop. Each runs in the test's
// hefesto-cli session, inside the project folder's sandbox, and writes its
// records to `.hftest/results` (results.hpp).
//
// Owner: HARNESS.

#pragma once

#include <cstdint>
#include <string>

namespace hefesto::plugin_test {

/// Relative to the work folder (the session's project folder and working directory).
inline constexpr const char* kHarnessDir = ".hftest";
inline constexpr const char* kResultsFile = ".hftest/results";
inline constexpr const char* kDiagnosticsFile = ".hftest/diagnostics.jsonl";
inline constexpr const char* kConsoleFile = ".hftest/console.txt";
inline constexpr const char* kPreludeFile = ".hftest/prelude.tcl";
inline constexpr const char* kEpilogueFile = ".hftest/epilogue.tcl";
inline constexpr const char* kRunFile = ".hftest/run.tcl";
inline constexpr const char* kFuzzFile = ".hftest/fuzz.tcl";
inline constexpr const char* kCorpusDir = ".hftest/corpus";

/// `cd <work>` (Tcl caches the working directory per process, and the
/// harness runs one session per test file in one process), then
/// expect_ok, expect_error, expect_result, expect_layout_equal,
/// expect_diagnostics, and the diagnostics mark the first
/// expect_diagnostics counts from.
[[nodiscard]] std::string prelude_script(const std::string& work);

/// Sources `test_file` (relative to the work folder), so that the
/// assertion commands can name the line that called them.
[[nodiscard]] std::string run_script(const std::string& test_file);

/// Writes the `end` record.
[[nodiscard]] std::string epilogue_script();

struct FuzzBatch {
  std::string format;          // the importer's format id
  std::uint32_t seed = 1;      // Tcl's srand
  std::uint32_t max_runs = 200;       // this batch's runs (the harness sizes batches to the time left)
  std::uint32_t max_len = 4096;
  std::uint32_t max_corpus = 256;
};

/// One batch of the importer fuzz loop (the embedded Tcl has no `clock`, so
/// the harness bounds the time by sizing the batches): picks an input of the corpus
/// folder (an empty input when it is empty), mutates it, imports it with
/// `import -format <format>`, undoes an accepted import, keeps inputs of a
/// new length in the corpus, and prints `runs N accepted N refused N corpus N`.
[[nodiscard]] std::string fuzz_script(const FuzzBatch& batch);

}  // namespace hefesto::plugin_test
