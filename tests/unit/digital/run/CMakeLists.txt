# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 The Hefesto Authors
#
# Unit tests of digital/install and digital/run (openspec/changes/m10-digital-flow
# task 9). Owner: RUN. Every *_test.cpp here is compiled into
# hefesto_digital_tests; on Linux and macOS the POSIX flow host
# (platform_posix) is linked and its /bin/sh tests run too.

hefesto_digital_add_tests(run)

if(TARGET hefesto_digital_tests AND TARGET hefesto_platform_posix)
  target_link_libraries(hefesto_digital_tests PRIVATE hefesto_platform_posix)
  target_compile_definitions(hefesto_digital_tests PRIVATE HEFESTO_DIGITAL_HAS_POSIX_HOST=1)
endif()
