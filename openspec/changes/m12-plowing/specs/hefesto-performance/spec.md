## ADDED Requirements

### Requirement: Plow throughput
Plowing SHALL meet these gates, tracked in CI (`perf.yml` job `plow-bench`, workloads in `bench/plow/`): on the Linux x86_64 runner, each of the workloads `chain` (LEG-PL-21's 40 metal1 wires at minimum spacing on scmos, the first plowed right by 10), `tut3d` (Magic's tutorial cell `tut3d` on scmos, plowed right across the whole cell) and `row` (20 cells of `sky130_fd_sc_hd` flattened into one row on sky130A, plowed left across the row) SHALL take at most Magic 8.3.694's callgrind instruction count for the same commands, measured by subtraction (the script with the plow minus the same script without it). Once Hefesto's count for a workload is recorded as its baseline, the workload SHALL take at most that baseline + 2 %. Wall times are reported for information. The gates block the M12 exit. See Q-LEGACY-65.

Compatibility: native

(Hefesto decision: docs/decisions/open-questions/LEGACY.md#Q-LEGACY-65)

#### Scenario: Chain plow against Magic
- **GIVEN** the `chain` workload and no recorded Hefesto baseline
- **WHEN** the plow runs under callgrind in Hefesto and in Magic on the same x86_64 runner
- **THEN** Hefesto's instruction count SHALL be at most Magic's

#### Scenario: Row plow after the baseline is recorded
- **GIVEN** a recorded Hefesto baseline for the `row` workload
- **WHEN** the workload runs under callgrind on the x86_64 runner
- **THEN** its instruction count SHALL be at most the baseline + 2 %
