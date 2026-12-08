// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Private: the loaded-module table of the running process (dyld on macOS,
// dl_iterate_phdr on Linux), for the crash record and the symbolizer.
// Never called inside a signal handler.
//
// Owner: CRASH.

#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string_view>

#include "hefesto/ops/crash/raw_record.hpp"

namespace hefesto::platform_ops::detail {

/// Fills `out` with the main executable first, then Hefesto's own modules,
/// then the others in load order, until `out` is full. Names are basenames.
/// Returns the number of entries written.
std::size_t capture_modules(std::span<ops::crash::RawModule> out) noexcept;

/// The load address of the module named `basename` in this process.
std::optional<std::uint64_t> loaded_base(std::string_view basename) noexcept;

}  // namespace hefesto::platform_ops::detail
