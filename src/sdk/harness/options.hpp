// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// hefesto-plugin-test command line (capability plugin-sdk, Requirement "Test
// harness"; openspec/changes/m13-plugins design D3, task 16.1, 16.2).
//
//   hefesto-plugin-test --plugin <dir> [options] <test.tcl | dir>...
//   hefesto-plugin-test --plugin <dir> --fuzz-importer <format-id> [--seconds <n>]
//                       [--seed <n>] [--corpus <dir>] [--max-len <bytes>]
//
// Owner: HARNESS (m13-plugins design D3).

#pragma once

#include <cstdint>
#include <filesystem>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <variant>
#include <vector>

namespace hefesto::plugin_test {

inline constexpr int kExitPassed = 0;
inline constexpr int kExitFailed = 1;
inline constexpr int kExitUsage = 2;

struct FuzzOptions {
  std::string format;                         // --fuzz-importer <format-id>
  std::uint32_t seconds = 60;                 // --seconds
  std::uint32_t seed = 1;                     // --seed
  std::optional<std::filesystem::path> corpus;  // --corpus <dir>: seed inputs
  std::uint32_t max_len = 4096;               // --max-len: longest mutated input in bytes

  friend bool operator==(const FuzzOptions&, const FuzzOptions&) = default;
};

struct Options {
  std::filesystem::path plugin;                       // --plugin <dir>: the plugin's <id>/<version>/ folder
  std::vector<std::filesystem::path> plugin_paths;    // --plugin-path <root>: dependencies' roots
  std::optional<std::filesystem::path> tech;          // --tech <file>
  std::optional<std::string> yes_permissions;         // --yes-permissions <list>
  std::optional<std::filesystem::path> junit;         // --junit <file>
  std::optional<std::filesystem::path> work_dir;      // --work-dir <dir> (default: the system temporary folder)
  bool keep = false;                                  // --keep: keep every work folder
  bool sanitize = false;                              // --sanitize
  bool conformance = false;                           // --conformance (R3)
  std::uint32_t timeout = 300;                        // --timeout <seconds> per test file
  std::optional<FuzzOptions> fuzz;
  std::vector<std::filesystem::path> tests;           // test files and folders

  friend bool operator==(const Options&, const Options&) = default;
};

struct UsageError {
  std::string message;
};

/// Parses argv[1..]; `--help` gives a UsageError with an empty message.
[[nodiscard]] std::variant<Options, UsageError> parse_options(std::span<const std::string_view> args);

[[nodiscard]] std::string usage_text();

/// The test files named by `tests`: files as given, folders expanded to their
/// `*.tcl` files (not recursive) in name order.
[[nodiscard]] std::vector<std::filesystem::path> expand_tests(const std::vector<std::filesystem::path>& tests);

}  // namespace hefesto::plugin_test
