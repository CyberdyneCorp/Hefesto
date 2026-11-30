// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// printf-style formatting of the engine's lines, which keep Magic's
// TxPrintf wording and number formats ("%.0f" costs and percentages).
//
// Owner: MZ.

#pragma once

#include <cstdarg>
#include <cstdio>
#include <string>

namespace hefesto::route::maze::detail {

[[nodiscard]] inline std::string printf_text(const char* fmt, ...) __attribute__((format(printf, 1, 2)));

inline std::string printf_text(const char* fmt, ...) {
  char buf[256];
  va_list args;
  va_start(args, fmt);
  std::vsnprintf(buf, sizeof buf, fmt, args);
  va_end(args);
  return buf;
}

}  // namespace hefesto::route::maze::detail
