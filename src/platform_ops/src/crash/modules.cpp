// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Owner: CRASH.

#include "modules.hpp"

#include <algorithm>
#include <cstring>
#include <iterator>
#include <string>
#include <string_view>
#include <vector>

#if defined(__APPLE__)
#include <mach-o/dyld.h>
#include <mach-o/loader.h>
#else
#include <climits>
#include <link.h>
#include <unistd.h>
#endif

#include "hefesto/ops/crash/report.hpp"

namespace hefesto::platform_ops::detail {

namespace {

using ops::crash::RawModule;

struct Loaded {
  std::uint64_t base = 0;
  std::uint64_t size = 0;
  std::string name;  // basename
  bool main = false;
};

std::string basename_of(const char* path) {
  if (path == nullptr) {
    return {};
  }
  const char* slash = std::strrchr(path, '/');
  return slash == nullptr ? std::string{path} : std::string{slash + 1};
}

#if defined(__APPLE__)

// The size of the __TEXT segment, which starts at the header: return
// addresses fall inside it (other segments of shared-cache images are not
// contiguous with it).
std::uint64_t image_size(const mach_header_64* header) {
  const auto* command = reinterpret_cast<const load_command*>(header + 1);
  for (std::uint32_t i = 0; i < header->ncmds; ++i) {
    if (command->cmd == LC_SEGMENT_64) {
      const auto* segment = reinterpret_cast<const segment_command_64*>(command);
      if (std::strcmp(segment->segname, "__TEXT") == 0) {
        return segment->vmsize;
      }
    }
    command = reinterpret_cast<const load_command*>(reinterpret_cast<const char*>(command) + command->cmdsize);
  }
  return 0;
}

std::vector<Loaded> loaded_modules() {
  std::vector<Loaded> out;
  const std::uint32_t count = _dyld_image_count();
  for (std::uint32_t i = 0; i < count; ++i) {
    const auto* header = reinterpret_cast<const mach_header_64*>(_dyld_get_image_header(i));
    if (header == nullptr || header->magic != MH_MAGIC_64) {
      continue;
    }
    out.push_back({reinterpret_cast<std::uint64_t>(header), image_size(header), basename_of(_dyld_get_image_name(i)),
                   header->filetype == MH_EXECUTE});
  }
  return out;
}

#else

std::string executable_name() {
  char buffer[PATH_MAX] = {};
  const ssize_t n = readlink("/proc/self/exe", buffer, sizeof buffer - 1);
  return n > 0 ? basename_of(buffer) : std::string{};
}

int add_module(dl_phdr_info* info, std::size_t /*size*/, void* data) {
  auto* out = static_cast<std::vector<Loaded>*>(data);
  std::uint64_t low = UINT64_MAX;
  std::uint64_t high = 0;
  for (int i = 0; i < info->dlpi_phnum; ++i) {
    const auto& ph = info->dlpi_phdr[i];
    if (ph.p_type == PT_LOAD) {
      low = std::min<std::uint64_t>(low, ph.p_vaddr);
      high = std::max<std::uint64_t>(high, ph.p_vaddr + ph.p_memsz);
    }
  }
  if (high <= low) {
    return 0;
  }
  const bool main = info->dlpi_name == nullptr || info->dlpi_name[0] == '\0';
  out->push_back({info->dlpi_addr + low, high - low, main ? executable_name() : basename_of(info->dlpi_name), main});
  return 0;
}

std::vector<Loaded> loaded_modules() {
  std::vector<Loaded> out;
  dl_iterate_phdr(&add_module, &out);
  return out;
}

#endif

/// The C and C++ runtime, where abort and exception frames end.
bool is_runtime_module(std::string_view name) {
  static constexpr std::string_view kRuntime[] = {
      "libsystem_kernel.dylib", "libsystem_c.dylib", "libsystem_pthread.dylib", "libc++.1.dylib", "libc++abi.dylib",
      "libdyld.dylib",          "libc.so.6",         "libstdc++.so.6",          "libgcc_s.so.1",  "libm.so.6"};
  return std::find(std::begin(kRuntime), std::end(kRuntime), name) != std::end(kRuntime);
}

/// The table holds 64 modules and a macOS process loads hundreds: the
/// executable, Hefesto's own modules and the runtime first, then the rest
/// newest first, so modules loaded after startup (the Vulkan ICD, the GPU
/// driver) are kept when the table is refreshed.
int priority(const Loaded& m) {
  if (m.main) {
    return 0;
  }
  if (ops::crash::is_hefesto_module(m.name)) {
    return 1;
  }
  return is_runtime_module(m.name) ? 2 : 3;
}

}  // namespace

std::size_t capture_modules(std::span<RawModule> out) noexcept {
  try {
    std::vector<Loaded> modules = loaded_modules();
    std::reverse(modules.begin(), modules.end());  // newest first within a priority
    std::stable_sort(modules.begin(), modules.end(),
                     [](const Loaded& a, const Loaded& b) { return priority(a) < priority(b); });
    const std::size_t n = std::min(out.size(), modules.size());
    for (std::size_t i = 0; i < n; ++i) {
      RawModule& m = out[i];
      m = RawModule{};
      m.base = modules[i].base;
      m.size = modules[i].size;
      m.flags = ops::crash::is_hefesto_module(modules[i].name) ? ops::crash::kModuleHefesto : 0;
      std::strncpy(m.name.data(), modules[i].name.c_str(), m.name.size() - 1);
    }
    return n;
  } catch (...) {
    return 0;
  }
}

std::optional<std::uint64_t> loaded_base(std::string_view basename) noexcept {
  try {
    for (const auto& m : loaded_modules()) {
      if (m.name == basename) {
        return m.base;
      }
    }
  } catch (...) {
  }
  return std::nullopt;
}

}  // namespace hefesto::platform_ops::detail
