# Layout diff and collaboration (M10)

Capability `hefesto-collaboration-and-diff`; change `openspec/changes/m10-diff-collab`. The user's view is in [../user/git.md](../user/git.md), the codes in [../diagnostics/codes/collab.md](../diagnostics/codes/collab.md), and the decisions in `docs/decisions/open-questions/COLLAB.md`.

## Where things are

| Part | Code | Tests |
|---|---|---|
| Snapshot, diff, regions, report | `src/core/src/collab/{snapshot,diff,regions,report}/` | `tests/unit/collab/` |
| Three-way merge, sidecar, two-way resolution (`resolve.cpp`) | `src/core/src/collab/merge/` | `tests/unit/collab/` |
| `diff` command, side specifiers, the kept comparison | `src/core/src/collab/cmd/` | `tests/unit/collab/` |
| Git service: arguments, environment, parsers | `src/core/src/collab/git/` | `tests/unit/collab/git_test.cpp` (fake runner), `tests/unit/platform/git_service_test.cpp` (real git) |
| Process execution | `src/platform_posix/src/process_runner.cpp` behind `platform::ProcessRunner` | `tests/unit/platform/process_runner_test.cpp` |
| File versions, and hook C1 in the save path | `src/platform_posix/src/file_versions_posix.cpp`, `src/core/src/cell/disk_changes.cpp` | `tests/unit/platform/file_versions_test.cpp`, `tests/unit/collab/disk_changes_test.cpp` |
| Copies of replaced files | `src/core/src/cell/replaced_files.cpp` | `tests/unit/collab/replaced_files_test.cpp` |
| View models | `src/shell/desktop/src/collab_*_model.cpp` | `tests/unit/shell/collab_*_model_test.cpp` |
| `hefesto-cli diff`, `merge`, `git setup` | `src/cli/collab_*.cpp` | `tests/unit/cli/` |

The view models build without the desktop, as `hefesto_shell_collab_models` (`src/shell/desktop/collab_models`).

## Rules

- **The core starts no process.** It describes a call to `platform::ProcessRunner`; the host runs it. A host without a runner has no git service, and `git:` sides answer `COLLAB-GIT-004`.
- **A repository is untrusted.** Its configuration must never run code. Every git call goes through `git_arguments()` and `git_environment()`, whose header says why each override exists. A new subcommand needs a case in "Repository configuration cannot run code", with a control that shows the trap firing under plain git: without it the test proves nothing.
- **Tests never use the developer's git configuration.** They make a repository in a temporary folder, with `HOME`, `GIT_CONFIG_GLOBAL` and `GIT_CONFIG_NOSYSTEM` set.
- **The services are optional.** Without `FileVersions`, hook C1 does nothing, so `hefesto-cli` and the CELL goldens are not affected.
- **Nothing is replaced without a copy.** Code that writes over a version the user did not load or choose to drop calls `cell::keep_replaced_file` first, and stops when it fails (Q-COLLAB-34).
- **Limits** are in `collab::Limits` (Q-COLLAB-21), and each has a `COLLAB-LIMIT-*` code.

## Running the tests

```sh
cmake --build build/linux-debug --target hefesto_collab_tests hefesto_platform_collab_tests hefesto_shell_collab_tests
ctest --test-dir build/linux-debug -R 'collab|COLLAB'
```

The real-git cases COLLAB-GIT-01..03 (setup, diff driver, merge driver on a scripted history) are not golden replays. They run with:

```sh
python3 scripts/collab_git_cases.py --cli build/linux-debug/src/cli/hefesto-cli \
  --probe build/linux-debug/tests/unit/platform/hefesto_git_log_probe
```

COLLAB-GIT-02 has no project or PDK store, so the script gives the merge driver its technology with `--tech` (`COLLAB-MRG-01/input/drctest.tech`).

The fuzz targets are `fuzz_collab_snapshot`, `fuzz_collab_sidecar` and `fuzz_collab_git_args`; their seeds are in `tests/fuzz/corpus/`.
