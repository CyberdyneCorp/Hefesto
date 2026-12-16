// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// hefesto-plugin-test's main logic. Owner: HARNESS.

#include "harness.hpp"

#include <unistd.h>

#include <ctime>
#include <fstream>
#include <string>
#include <string_view>
#include <vector>

#include "fuzz.hpp"
#include "junit.hpp"
#include "options.hpp"
#include "plugin_dir.hpp"
#include "runner.hpp"
#include "sanitize.hpp"

namespace hefesto::plugin_test {
namespace {

namespace fs = std::filesystem;

void print_result(const FileResult& r, std::FILE* out) {
  std::fprintf(out, "%s %s (%zu assertions, %.2f s)\n", r.passed() ? "PASS" : "FAIL", r.file.string().c_str(),
               r.assertions, r.seconds);
  for (const auto& f : r.failures) {
    std::fprintf(out, "  %s: %s\n", f.where.c_str(), f.message.c_str());
  }
  if (!r.passed()) {
    std::fprintf(out, "  work folder kept: %s\n", r.work.string().c_str());
  }
}

std::string utc_now() {
  const std::time_t now = std::time(nullptr);
  std::tm utc{};
  gmtime_r(&now, &utc);
  char text[32] = {};
  static_cast<void>(std::strftime(text, sizeof text, "%Y-%m-%dT%H:%M:%S", &utc));
  return text;
}

std::string host_name() {
  char name[256] = {};
  return ::gethostname(name, sizeof name - 1) == 0 ? std::string{name} : std::string{"localhost"};
}

bool write_junit(const Options& options, const PluginUnderTest& plugin, const std::vector<FileResult>& results,
                 std::FILE* err) {
  const SuiteInfo suite{plugin.id + "@" + plugin.version, plugin.id, utc_now(), host_name()};
  std::ofstream file(*options.junit, std::ios::binary);
  file << junit_xml(suite, results);
  if (!file) {
    std::fprintf(err, "hefesto-plugin-test: cannot write %s\n", options.junit->string().c_str());
    return false;
  }
  return true;
}

int run_tests(const Options& options, const PluginUnderTest& plugin, std::FILE* out, std::FILE* err) {
  std::vector<FileResult> results;
  std::size_t index = 0;
  for (const auto& test : expand_tests(options.tests)) {
    results.push_back(run_test_file(options, plugin, test, index++));
    print_result(results.back(), out);
  }
  std::size_t failed = 0;
  for (const auto& r : results) {
    failed += r.passed() ? 0U : 1U;
  }
  std::fprintf(out, "%zu test files, %zu failed\n", results.size(), failed);
  const bool junit_ok = !options.junit || write_junit(options, plugin, results, err);
  return failed == 0 && junit_ok && !results.empty() ? kExitPassed : kExitFailed;
}

// --sanitize outside a sanitizer build: re-execute the sanitizer sibling.
int redirect_to_sanitizer_build(char** argv, std::FILE* err) {
  const fs::path self{argv[0]};
  if (const auto sibling = sanitizer_sibling(self)) {
    std::fflush(nullptr);
    exec_program(*sibling, argv);
    std::fprintf(err, "hefesto-plugin-test: cannot run %s\n", sibling->string().c_str());
    return kExitUsage;
  }
  std::fputs(no_sanitizer_build_text(self).c_str(), err);
  return kExitUsage;
}

}  // namespace

int harness_main(int argc, char** argv, std::FILE* out, std::FILE* err) {
  const std::vector<std::string_view> args(argv + 1, argv + argc);
  auto parsed = parse_options(args);
  if (auto* usage = std::get_if<UsageError>(&parsed)) {
    const bool help = usage->message.empty();
    if (!help) {
      std::fprintf(err, "hefesto-plugin-test: %s\n", usage->message.c_str());
    }
    std::fputs(usage_text().c_str(), help ? out : err);
    return help ? kExitPassed : kExitUsage;
  }
  const Options& options = std::get<Options>(parsed);
  if (options.sanitize && !sanitized_build()) {
    return redirect_to_sanitizer_build(argv, err);
  }
  auto located = locate_plugin(options.plugin, options.plugin_paths);
  if (auto* error = std::get_if<PluginError>(&located)) {
    std::fprintf(err, "hefesto-plugin-test: %s\n", error->message.c_str());
    return kExitUsage;
  }
  const PluginUnderTest& plugin = std::get<PluginUnderTest>(located);
  if (options.sanitize) {
    std::fputs("hefesto-plugin-test: running under AddressSanitizer and UndefinedBehaviorSanitizer\n", out);
  }
  const PrivateStateDir state;  // the sessions never write the user's app state
  if (options.fuzz) {
    return run_fuzz(options, plugin, out);
  }
  return run_tests(options, plugin, out, err);
}

}  // namespace hefesto::plugin_test
