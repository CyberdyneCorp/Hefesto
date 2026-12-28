# m10-diff-collab

M10 collaboration and layout diff (decision P-8, capability `hefesto-collaboration-and-diff`): a structural diff of two versions of a layout (paint as geometric XOR per type, instances by id with rename detection, labels, ports, properties, elements, hidden metadata) at cell, hierarchy or flattened scope; the visual diff on the canvas with stepping through ordered regions and Show A / Show B from a read-only comparison session; a git diff driver and a three-way merge driver that merges per plane and keeps the file readable by Magic, with conflicts in a sidecar; read-only git on the desktop with repository-configured programs disabled; change-on-disk detection everywhere and iCloud conflict versions on Apple platforms. It also moves per-user window state out of `hefesto.project` and enables the digital flow's layout comparison (Q-DIGITAL-29).

Golden cases (`tests/golden/COLLAB/`) are hand oracles plus CI captures from Magic 8.3.694: no-op save bytes, `xor` cross-checks of the paint diff, and Magic loading Hefesto's merged files.

**Status: plan drafted 2026-12-25; decisions approved 2026-12-25.**
- The 22 rows this plan raised (Q-COLLAB-1..22, `docs/decisions/open-questions/COLLAB.md`) were approved with the recommended option under the user's standing rule of 2026-12-02 (follow the recommendation); `docs/decisions/m10-diff-collab-decision-table.md` lists them with their rounds.
- The spec deltas (`hefesto-collaboration-and-diff`, `hefesto-settings`) were synced into the living specs at gate G0 (task 1.3, 2026-12-27).
- Left with the user: the manual Linux and macOS runs, the two-device iCloud check and the M3 Pro benchmark.

Round 1 (tasks sections 2, 3, 4, 10.1–10.3, 11.1, 13.1) landed 2026-12-27; what it left open is in tasks.md's round notes and design.md "As landed (R1)". It raised Q-COLLAB-23..25 (approved under the standing rule).

Round 2 (tasks 2.1, 4.7, 5.1–5.6, 5.8, 7.1; 4.5 and 13.1 in part) landed 2026-12-28: the three-way merge, `hefesto-cli merge` and `git setup`, the workspace file, and `diff` in the job host. It raised Q-COLLAB-26..29 (approved under the standing rule). Open: the Magic captures (4.6, 5.7, 10.3, 10.5), git (6), sync (8), the shell screens (11.2–11.7), perf (12).
