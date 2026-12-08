// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The next launch's symbolizer (design D2, D6; Q-TAPEOUT-128): a frame of
// one of Hefesto's own modules is named through dladdr at the same offset
// of that module in the running process (the report builder asks only for
// records of the same build, and only for Hefesto modules).
//
// Owner: CRASH.

#pragma once

#include <memory>

#include "hefesto/ops/crash/report.hpp"

namespace hefesto::platform_ops {

[[nodiscard]] std::unique_ptr<ops::crash::Symbolizer> make_dladdr_symbolizer();

}  // namespace hefesto::platform_ops
