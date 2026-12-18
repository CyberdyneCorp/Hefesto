// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// `--sanitize` (task 16.2; Q-PLUGIN-68). A harness built with
// AddressSanitizer and UndefinedBehaviorSanitizer (HEFESTO_SANITIZERS=
// address,undefined, the preset of the linux-asan CI job) runs the tests in
// place. Any other build looks for `hefesto-plugin-test-sanitize` next to
// its own executable (an install may ship one) and re-executes it with the
// same arguments; without one it exits 2 and says how to get one. The
// sanitizers check the host and every library it maps, so a native plugin
// built with -fsanitize=address,undefined reports its own errors too.
//
// Owner: HARNESS.

#pragma once

#include <filesystem>
#include <optional>
#include <string>

namespace hefesto::plugin_test {

/// True when this executable was compiled with AddressSanitizer.
[[nodiscard]] bool sanitized_build() noexcept;

/// The sanitizer build next to `self`, when there is one.
[[nodiscard]] std::optional<std::filesystem::path> sanitizer_sibling(const std::filesystem::path& self);

/// Replaces the process with `program` and `argv`; returns only on failure.
void exec_program(const std::filesystem::path& program, char** argv);

[[nodiscard]] std::string no_sanitizer_build_text(const std::filesystem::path& self);

}  // namespace hefesto::plugin_test
