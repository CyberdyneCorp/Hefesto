// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The POSIX system probe (ops::SystemProbe; openspec/changes/m13-operations
// design D4, D10): OS name and version (the macOS product version, the
// kernel release on Linux), architecture, glibc version and physical
// memory. The Vulkan version is the desktop's (nullopt here).
//
// Owner: SYSREQ (minimal probe by the round-1 core workstream for the
// crash report's OS fields and the update policy's minimum OS).

#include <array>
#include <cstdint>
#include <optional>
#include <string>

#include <sys/utsname.h>
#include <unistd.h>

#if defined(__APPLE__)
#include <sys/sysctl.h>
#elif defined(__GLIBC__)
#include <gnu/libc-version.h>
#endif

#include "hefesto/ops/ports.hpp"
#include "hefesto/platform_ops/services.hpp"

namespace hefesto::platform_ops {

namespace {

class PosixSystemProbe final : public ops::SystemProbe {
 public:
  std::string os_name() const override {
#if defined(__APPLE__)
    return "macOS";
#else
    return "Linux";
#endif
  }

  std::string os_version() const override {
#if defined(__APPLE__)
    std::array<char, 64> buffer{};
    std::size_t size = buffer.size();
    if (sysctlbyname("kern.osproductversion", buffer.data(), &size, nullptr, 0) == 0) {
      return buffer.data();
    }
    return {};
#else
    utsname names{};
    return uname(&names) == 0 ? std::string{names.release} : std::string{};
#endif
  }

  std::string arch() const override {
#if defined(__aarch64__) || defined(__arm64__)
#if defined(__APPLE__)
    return "arm64";
#else
    return "aarch64";
#endif
#elif defined(__x86_64__)
    return "x86_64";
#else
    utsname names{};
    return uname(&names) == 0 ? std::string{names.machine} : std::string{};
#endif
  }

  std::optional<std::string> glibc_version() const override {
#if defined(__GLIBC__) && !defined(__APPLE__)
    return std::string{gnu_get_libc_version()};
#else
    return std::nullopt;
#endif
  }

  std::uint64_t physical_memory() const override {
#if defined(__APPLE__)
    std::uint64_t bytes = 0;
    std::size_t size = sizeof bytes;
    return sysctlbyname("hw.memsize", &bytes, &size, nullptr, 0) == 0 ? bytes : 0;
#else
    const long pages = sysconf(_SC_PHYS_PAGES);
    const long page_size = sysconf(_SC_PAGE_SIZE);
    return pages > 0 && page_size > 0 ? static_cast<std::uint64_t>(pages) * static_cast<std::uint64_t>(page_size) : 0;
#endif
  }

  std::optional<std::uint32_t> vulkan_api_version() const override { return std::nullopt; }
};

}  // namespace

void install_system_probe() noexcept {
  static const PosixSystemProbe probe;
  ops::set_system_probe(&probe);
}

}  // namespace hefesto::platform_ops
