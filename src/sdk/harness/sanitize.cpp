// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// --sanitize. Owner: HARNESS.

#include "sanitize.hpp"

#include <unistd.h>

#include <system_error>

namespace hefesto::plugin_test {

namespace fs = std::filesystem;

bool sanitized_build() noexcept {
#if defined(__SANITIZE_ADDRESS__)
  return true;
#elif defined(__has_feature)
#if __has_feature(address_sanitizer)
  return true;
#else
  return false;
#endif
#else
  return false;
#endif
}

std::optional<fs::path> sanitizer_sibling(const fs::path& self) {
  std::error_code ec;
  const fs::path sibling = fs::absolute(self, ec).parent_path() / "hefesto-plugin-test-sanitize";
  if (fs::is_regular_file(sibling, ec) && ::access(sibling.c_str(), X_OK) == 0) {
    return sibling;
  }
  return std::nullopt;
}

void exec_program(const fs::path& program, char** argv) { ::execv(program.c_str(), argv); }

std::string no_sanitizer_build_text(const fs::path& self) {
  return "hefesto-plugin-test: --sanitize: " + self.string() +
         " is not a sanitizer build and no hefesto-plugin-test-sanitize is installed next to it; configure Hefesto "
         "with -DHEFESTO_SANITIZERS=address,undefined (preset linux-asan or macos-asan) and run that build's "
         "hefesto-plugin-test\n";
}

}  // namespace hefesto::plugin_test
