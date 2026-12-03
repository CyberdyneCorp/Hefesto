# Shuttle metadata fixtures

Inputs of META's unit tests (`tests/unit/tapeout/shuttle/meta/`) and seed of `fuzz_shuttle_info_yaml` (openspec/changes/m13-tapeout-shuttle tasks 4.1–4.3, 9.3).

- `ttsky-verilog-template/info.yaml`: the Tiny Tapeout project template file, copied unchanged from [TinyTapeout/ttsky-verilog-template](https://github.com/TinyTapeout/ttsky-verilog-template) at commit `a42e6662fab316e93b4e26399e21d41664a460b7` (2026-10-14), path `info.yaml`, read on 2026-12-02. SHA-256 `3b149957d61b8516f55e0d613919691eb04c1728daa762e17343b919f13b78f2`. The repository is licensed Apache-2.0 (its `LICENSE` at the same commit), which permits redistribution as a test fixture; Hefesto is Apache-2.0 too. Do not edit it: the round-trip tests require it byte-identical to upstream.

The expected outputs of the golden cases TAPEOUT-SHUTTLE-04 and -05 (tt-support-tools @ `9d13ff3e` loader verdicts and messages) are captured in CI only (`tests/golden/TAPEOUT/`); the unit tests here use hand-derived expectations from tt-support-tools' `project_info.py` and `precheck/precheck.py` at that commit.
