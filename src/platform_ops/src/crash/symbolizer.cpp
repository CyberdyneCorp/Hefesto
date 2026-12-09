// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Owner: CRASH.

#include "hefesto/platform_ops/symbolizer.hpp"

#include <cstdlib>
#include <string>

#include <cxxabi.h>
#include <dlfcn.h>

#include "modules.hpp"

namespace hefesto::platform_ops {

namespace {

class DladdrSymbolizer final : public ops::crash::Symbolizer {
 public:
  std::optional<std::string> symbol(std::string_view module, std::uint64_t offset) const override {
    const auto base = detail::loaded_base(module);
    if (!base) {
      return std::nullopt;
    }
    Dl_info info{};
    const auto* address = reinterpret_cast<const void*>(*base + offset);
    if (dladdr(address, &info) == 0 || info.dli_sname == nullptr) {
      return std::nullopt;
    }
    int status = 0;
    char* demangled = abi::__cxa_demangle(info.dli_sname, nullptr, nullptr, &status);
    std::string name = status == 0 && demangled != nullptr ? std::string{demangled} : std::string{info.dli_sname};
    std::free(demangled);  // NOLINT(cppcoreguidelines-no-malloc): __cxa_demangle allocates with malloc
    return name;
  }
};

}  // namespace

std::unique_ptr<ops::crash::Symbolizer> make_dladdr_symbolizer() {
  return std::make_unique<DladdrSymbolizer>();
}

}  // namespace hefesto::platform_ops
