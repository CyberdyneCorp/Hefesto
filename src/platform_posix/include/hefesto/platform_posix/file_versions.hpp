// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The POSIX FileVersions service: stat() and SHA-256
// (openspec/changes/m10-diff-collab design D10). It knows no conflict
// versions; the Apple implementation (task 8.3) adds them.
//
// Owner: SYNC.

#pragma once

#include <memory>

#include "hefesto/platform/file_versions.hpp"

namespace hefesto::platform_posix {

[[nodiscard]] std::unique_ptr<platform::FileVersions> make_file_versions();

}  // namespace hefesto::platform_posix
