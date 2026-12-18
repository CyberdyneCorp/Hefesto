// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// hefesto-plugin-test command line. Owner: HARNESS.

#include "options.hpp"

#include <algorithm>
#include <charconv>
#include <functional>
#include <map>
#include <system_error>

namespace hefesto::plugin_test {
namespace {

namespace fs = std::filesystem;

std::optional<std::uint32_t> parse_count(std::string_view text) {
  std::uint32_t value = 0;
  const auto* end = text.data() + text.size();
  const auto [ptr, ec] = std::from_chars(text.data(), end, value);
  if (ec != std::errc{} || ptr != end || text.empty()) {
    return std::nullopt;
  }
  return value;
}

FuzzOptions& fuzz_of(Options& o) {
  if (!o.fuzz) {
    o.fuzz.emplace();
  }
  return *o.fuzz;
}

// An option that takes a value: applies it, or returns an error text.
using Setter = std::function<std::optional<std::string>(Options&, std::string_view)>;

Setter path_into(fs::path Options::*member) {
  return [member](Options& o, std::string_view v) -> std::optional<std::string> {
    o.*member = fs::path{v};
    return std::nullopt;
  };
}

Setter count_into(std::uint32_t FuzzOptions::*member, std::string_view name) {
  return [member, name](Options& o, std::string_view v) -> std::optional<std::string> {
    const auto n = parse_count(v);
    if (!n) {
      return std::string{name} + ": not a non-negative integer: " + std::string{v};
    }
    fuzz_of(o).*member = *n;
    return std::nullopt;
  };
}

const std::map<std::string_view, Setter, std::less<>>& value_options() {
  static const std::map<std::string_view, Setter, std::less<>> table{
      {"--plugin", path_into(&Options::plugin)},
      {"--plugin-path",
       [](Options& o, std::string_view v) -> std::optional<std::string> {
         o.plugin_paths.emplace_back(v);
         return std::nullopt;
       }},
      {"--tech", [](Options& o, std::string_view v) -> std::optional<std::string> {
         o.tech = fs::path{v};
         return std::nullopt;
       }},
      {"--yes-permissions", [](Options& o, std::string_view v) -> std::optional<std::string> {
         o.yes_permissions = std::string{v};
         return std::nullopt;
       }},
      {"--junit", [](Options& o, std::string_view v) -> std::optional<std::string> {
         o.junit = fs::path{v};
         return std::nullopt;
       }},
      {"--work-dir", [](Options& o, std::string_view v) -> std::optional<std::string> {
         o.work_dir = fs::path{v};
         return std::nullopt;
       }},
      {"--timeout", [](Options& o, std::string_view v) -> std::optional<std::string> {
         const auto n = parse_count(v);
         if (!n || *n == 0) {
           return "--timeout: not a positive integer: " + std::string{v};
         }
         o.timeout = *n;
         return std::nullopt;
       }},
      {"--fuzz-importer", [](Options& o, std::string_view v) -> std::optional<std::string> {
         fuzz_of(o).format = std::string{v};
         return std::nullopt;
       }},
      {"--seconds", count_into(&FuzzOptions::seconds, "--seconds")},
      {"--seed", count_into(&FuzzOptions::seed, "--seed")},
      {"--max-len", count_into(&FuzzOptions::max_len, "--max-len")},
      {"--corpus", [](Options& o, std::string_view v) -> std::optional<std::string> {
         fuzz_of(o).corpus = fs::path{v};
         return std::nullopt;
       }},
  };
  return table;
}

const std::map<std::string_view, bool Options::*, std::less<>>& flag_options() {
  static const std::map<std::string_view, bool Options::*, std::less<>> table{
      {"--keep", &Options::keep},
      {"--sanitize", &Options::sanitize},
      {"--conformance", &Options::conformance},
  };
  return table;
}

// `--name=value` or `--name value`; nullopt for a word that is not an option.
struct Split {
  std::string_view name;
  std::optional<std::string_view> value;
};

Split split(std::string_view arg) {
  const auto eq = arg.find('=');
  if (arg.starts_with("--") && eq != std::string_view::npos) {
    return {arg.substr(0, eq), arg.substr(eq + 1)};
  }
  return {arg, std::nullopt};
}

std::optional<std::string> check(const Options& o) {
  if (o.plugin.empty()) {
    return std::string{"--plugin <dir> is required"};
  }
  if (o.conformance) {
    return std::string{"--conformance: the conformance suite comes with the packaging tool (task 21.2)"};
  }
  if (o.fuzz && o.fuzz->format.empty()) {
    return std::string{"--seconds, --seed, --corpus and --max-len need --fuzz-importer <format-id>"};
  }
  if (o.fuzz && !o.tests.empty()) {
    return std::string{"--fuzz-importer takes no test files"};
  }
  if (o.fuzz && (o.fuzz->max_len == 0 || o.fuzz->seconds == 0)) {
    return std::string{"--seconds and --max-len must be positive"};
  }
  if (!o.fuzz && o.tests.empty()) {
    return std::string{"no test file given"};
  }
  return std::nullopt;
}

// A word that names no option: a test file, or an unknown option.
std::optional<UsageError> positional(Options& options, std::string_view word) {
  if (word.starts_with("-")) {
    return UsageError{"unknown option " + std::string{word}};
  }
  options.tests.emplace_back(word);
  return std::nullopt;
}

// args[i] (and, for a value option written `--name value`, args[i + 1],
// which advances i) into `options`; the usage error, if any (an empty one
// for --help).
std::optional<UsageError> take_word(Options& options, std::span<const std::string_view> args, std::size_t& i) {
  const auto [name, inline_value] = split(args[i]);
  if (name == "--help" || name == "-h") {
    return UsageError{};
  }
  if (const auto flag = flag_options().find(name); flag != flag_options().end()) {
    options.*(flag->second) = true;
    return std::nullopt;
  }
  const auto setter = value_options().find(name);
  if (setter == value_options().end()) {
    return positional(options, name);
  }
  if (!inline_value && i + 1 >= args.size()) {
    return UsageError{std::string{name} + " needs a value"};
  }
  const std::string_view value = inline_value ? *inline_value : args[++i];
  if (auto error = setter->second(options, value)) {
    return UsageError{std::move(*error)};
  }
  return std::nullopt;
}

}  // namespace

std::variant<Options, UsageError> parse_options(std::span<const std::string_view> args) {
  Options options;
  for (std::size_t i = 0; i < args.size(); ++i) {
    if (auto error = take_word(options, args, i)) {
      return std::move(*error);
    }
  }
  if (auto error = check(options)) {
    return UsageError{std::move(*error)};
  }
  return options;
}

std::string usage_text() {
  return "usage: hefesto-plugin-test --plugin <dir> [options] <test.tcl | dir>...\n"
         "       hefesto-plugin-test --plugin <dir> --fuzz-importer <format-id> [--seconds <n>] [--seed <n>]\n"
         "                           [--corpus <dir>] [--max-len <bytes>]\n"
         "\n"
         "  --plugin <dir>            the plugin under test, in installed form (<root>/<id>/<version>/)\n"
         "  --plugin-path <root>      a plugin root holding its dependencies (repeatable)\n"
         "  --tech <file>             the technology fixture (hefesto-cli -T)\n"
         "  --yes-permissions <list>  grants (default: the permissions the plugin and its dependencies declare)\n"
         "  --junit <file>            write JUnit XML\n"
         "  --work-dir <dir>          where each test file's work folder is made (default: the temporary folder)\n"
         "  --keep                    keep the work folders (failed tests always keep theirs)\n"
         "  --timeout <seconds>       stop a test file or fuzz run that hangs (default 300)\n"
         "  --sanitize                run under AddressSanitizer and UndefinedBehaviorSanitizer\n"
         "  --fuzz-importer <format>  mutate inputs for the importer until --seconds (default 60) elapse\n"
         "\n"
         "Test files are Tcl scripts run by a fresh hefesto-cli session each, in a copy of their folder (the\n"
         "project folder), with expect_ok, expect_error <code>, expect_result <value>,\n"
         "expect_layout_equal <cell> <golden.mag> and expect_diagnostics <golden.jsonl>.\n"
         "Exit status: 0 every test passed, 1 a test failed, 2 usage error.\n";
}

std::vector<fs::path> expand_tests(const std::vector<fs::path>& tests) {
  std::vector<fs::path> files;
  for (const auto& path : tests) {
    std::error_code ec;
    if (!fs::is_directory(path, ec)) {
      files.push_back(path);
      continue;
    }
    std::vector<fs::path> found;
    for (const auto& entry : fs::directory_iterator(path, ec)) {
      if (entry.is_regular_file() && entry.path().extension() == ".tcl") {
        found.push_back(entry.path());
      }
    }
    std::sort(found.begin(), found.end());
    files.insert(files.end(), found.begin(), found.end());
  }
  return files;
}

}  // namespace hefesto::plugin_test
