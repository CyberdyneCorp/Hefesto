// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// What one test file gave (task 16.1). The prelude's assertion commands
// append one record per call to the work folder's results file:
//
//   pass        <n> <where> <command>
//   fail        <n> <where> <command> <message>
//   error       <n> <where> <code> <from> <to> <caught> <message>   expect_error
//   layout      <n> <where> <saved .mag> <golden .mag>
//   diagnostics <n> <where> <golden .jsonl> <from> <to>
//   end                                                     the test file ran to its end
//
// Fields are separated by TAB; backslash, TAB, CR and LF inside a field are
// written as \\, \t, \r and \n. <from> and <to> are byte offsets into the
// session's diagnostics file (hefesto-cli --diagnostics=json), so `error` and
// `diagnostics` records are judged here, after the session, against the
// diagnostics emitted between them. <caught> is 1 when the script raised a
// Tcl error; expect_error passes when that error names the code or when a
// diagnostic with the code was emitted (a failed Magic command reports and
// returns without a Tcl error).
//
// Owner: HARNESS.

#pragma once

#include <filesystem>
#include <string>
#include <string_view>
#include <vector>

namespace hefesto::plugin_test {

struct Failure {
  std::string where;    // "line 12 expect_result", or the test file for a session failure
  std::string message;
};

struct FileResult {
  std::filesystem::path file;
  std::filesystem::path work;   // the work folder (kept when the test failed)
  std::size_t assertions = 0;
  std::vector<Failure> failures;
  bool completed = false;       // the `end` record was written
  int exit_status = 0;          // hefesto-cli's status (informational; caught failures may set it)
  double seconds = 0.0;
  std::string console;          // what the session printed (results and diagnostics), for failures

  [[nodiscard]] bool passed() const noexcept { return completed && failures.empty(); }
};

/// Splits one record line into its unescaped fields.
[[nodiscard]] std::vector<std::string> record_fields(std::string_view line);

/// Judges every record of `records` into `result`; files named by records
/// are read relative to `work`, and `diagnostics` is the session's
/// diagnostics file.
void judge_records(std::string_view records, const std::filesystem::path& work, std::string_view diagnostics,
                   FileResult& result);

}  // namespace hefesto::plugin_test
