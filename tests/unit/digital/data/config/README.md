# Configuration fixtures (CONFIG, m10-digital-flow round 2)

`librelane-3.0.17/` holds byte copies of the LibreLane 3.0.17 example
configurations committed by the capture PR under
`tests/golden/DIGITAL/fixtures/librelane-3.0.17/sky130A/` (Apache-2.0, see
`librelane-3.0.17/LICENSE`):

| file | source |
|---|---|
| `spm.config.yaml` | `spm/config.yaml` |
| `wrapper.config.json` | `spm-user_project_wrapper/config.json` |
| `wrapper.config-tut.json` | `spm-user_project_wrapper/config-tut.json` |

Unit tests read these copies only; they never read `tests/golden`.
