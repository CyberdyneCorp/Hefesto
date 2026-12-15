# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 The Hefesto Authors
#
# Unit tests of digital/config (readers, configuration document, catalogue,
# new flow designs, MACROS writer, `flow design|config|macro`). Owner: CONFIG.
# Every *_test.cpp here is compiled into hefesto_digital_tests; fixtures are
# in ../data/config/ (copies of the LibreLane example configurations, never
# read from tests/golden).

hefesto_digital_add_tests(config)
