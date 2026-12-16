// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// hefesto-plugin-test entry point. Owner: HARNESS.

#include <cstdio>

#include "harness.hpp"

int main(int argc, char** argv) { return hefesto::plugin_test::harness_main(argc, argv, stdout, stderr); }
