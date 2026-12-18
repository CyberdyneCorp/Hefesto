// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// hefesto-plugin-test (capability plugin-sdk, Requirement "Test harness";
// openspec/changes/m13-plugins design D3, tasks 16.1-16.3): the headless
// host that loads one plugin with its dependencies and runs its Tcl test
// files, or fuzzes one of its importers. Exit status 0 when every test
// passed, 1 when one failed, 2 for a usage error, 3 when a session hung.
//
// Owner: HARNESS.

#pragma once

#include <cstdio>

namespace hefesto::plugin_test {

[[nodiscard]] int harness_main(int argc, char** argv, std::FILE* out, std::FILE* err);

}  // namespace hefesto::plugin_test
