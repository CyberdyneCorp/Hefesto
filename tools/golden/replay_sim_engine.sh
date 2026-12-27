#!/usr/bin/env bash
# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 The Hefesto Authors
#
# The SIM deck set replayed with the embedded engine (m9-lvs-simulation tasks 13.x-16.x, design D20): every SIM and
# SIMADV case and SCHEM-SIM-01, -08 and -09, compared by tools/golden/replay.py against the committed references
# (captured on Linux x86_64, the reference platform of simulation-engine-embedding "Cross-platform result
# consistency") with each output's comparator, raw-tolerance and meas-table within that requirement's tolerances.
# One list for every engine leg of ci.yml: `engine-boundary-release` (Linux x86_64) and `sim-engine-golden`
# (Linux arm64, macOS arm64), so the three platforms replay the same cases.
#
# Usage: tools/golden/replay_sim_engine.sh HEFESTO_CLI SUMMARY_JSON OUTPUT_DIR
#
# The PDK cases must find their ngspice sets (--require-inputs: a missing set fails the case instead of skipping
# it); the list is every SIM/SIMADV case with [[external]] PDK inputs, and SCHEM-SIM-01 (the ihp-xschem set).
set -euo pipefail

if [ "$#" -ne 3 ]; then
  echo "usage: $0 HEFESTO_CLI SUMMARY_JSON OUTPUT_DIR" >&2
  exit 2
fi

exec python3 tools/golden/replay.py --hefesto-cli "$1" \
  --engine --json "$2" --output-dir "$3" \
  --require-inputs SIM-CMD-02,SIM-CMD-04,SIM-ENG-02,SIM-ENG-11,SIM-ENG-13,SIM-NET-05,SIM-NET-07,SIM-NET-09 \
  --require-inputs SIM-UI-01,SIM-UI-04,SIM-XP-01 \
  --require-inputs SIMADV-CO-01,SIMADV-CO-02,SIMADV-CO-03,SIMADV-CO-04,SIMADV-CO-05,SIMADV-CO-07,SIMADV-CO-08 \
  --require-inputs SIMADV-MC-04,SIMADV-MC-05,SIMADV-MC-06,SIMADV-MC-07,SIMADV-MEAS-08 \
  --require-inputs SIMADV-SW-03,SIMADV-SW-06,SIMADV-SW-10 \
  --require-inputs SCHEM-SIM-01 \
  tests/golden/SIM/cases/* tests/golden/SIMADV/cases/* \
  tests/golden/SCHEM/cases/SCHEM-SIM-01 tests/golden/SCHEM/cases/SCHEM-SIM-08 tests/golden/SCHEM/cases/SCHEM-SIM-09
