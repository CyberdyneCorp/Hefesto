// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The breadcrumb write per plugin callback (openspec/changes/m13-plugins
// design D23: at most 50 ns; task 12.4, Q-PLUGIN-21): open and close of one
// record in a 4 KiB span, as bridge::invoke does around every callback.
//
//   hefesto-bench-plugin-breadcrumb [--calls N] [--gate]
//
// Prints the mean nanoseconds per open+close pair; with --gate exits 1 past
// 50 ns. Owner: FAULT (bench/plugin, design D3).

#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <string_view>

#include "hefesto/plugin/fault/breadcrumb.hpp"

namespace {

constexpr double kTargetNs = 50.0;

struct Args {
  std::uint64_t calls = 10'000'000;
  bool gate = false;
};

Args parse(int argc, char** argv) {
  Args args;
  for (int i = 1; i < argc; ++i) {
    const std::string_view a = argv[i];  // NOLINT(cppcoreguidelines-pro-bounds-pointer-arithmetic)
    if (a == "--gate") {
      args.gate = true;
    } else if (a == "--calls" && i + 1 < argc) {
      args.calls = std::strtoull(argv[++i], nullptr, 10);  // NOLINT(cppcoreguidelines-pro-bounds-pointer-arithmetic)
    }
  }
  return args;
}

}  // namespace

int main(int argc, char** argv) {
  const Args args = parse(argc, argv);
  hefesto::plugin::MemoryBreadcrumbStore store;
  hefesto::plugin::fault::Breadcrumb crumb{store.bytes()};
  crumb.start_session();
  const auto start = std::chrono::steady_clock::now();
  for (std::uint64_t i = 0; i < args.calls; ++i) {
    const auto ticket = crumb.open("org.example.viafix", "1.2.0", hefesto::plugin::fault::CallbackKind::command);
    crumb.close(ticket);
  }
  const auto elapsed = std::chrono::steady_clock::now() - start;
  const double ns = std::chrono::duration<double, std::nano>(elapsed).count() / static_cast<double>(args.calls);
  std::printf("breadcrumb open+close: %.2f ns per callback over %llu calls (target <= %.0f ns)\n", ns,
              static_cast<unsigned long long>(args.calls), kTargetNs);
  return args.gate && ns > kTargetNs ? 1 : 0;
}
