# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 The Hefesto Authors
#
# Unit tests of tapeout/signoff/structure (openspec/changes/m13-tapeout-signoff/design.md D3).
# Owner: STRUCT.

hefesto_add_area_tests(signoff_structure DATA_DIR tapeout/signoff/structure)

if(TARGET hefesto_signoff_structure_tests)
  # The golden replay reads the cases' cmd.json and oracle.json.
  target_link_libraries(hefesto_signoff_structure_tests PRIVATE nlohmann_json::nlohmann_json)
endif()
