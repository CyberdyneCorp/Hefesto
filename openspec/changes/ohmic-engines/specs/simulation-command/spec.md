# Spec Delta

## MODIFIED Requirements

### Requirement: Engine subcommand
`sim engine` SHALL return a list of key-value pairs, in this order:
- `version <engineVersion>`
- `mode in-process|worker`
- `workers <n>`
- `state <state of each instance, comma-separated>`
- `features <comma-separated list of xspice, osdi, klu, openmp, as built>`
- `osdi <comma-separated built-in OSDI module names>`: the modules compiled into this build's engine, sorted by name, empty when none is (decision row R14-SIM-1)
- `engine ngspice|ohmic`: the default engine, which the keys above describe
- `engines <comma-separated list>`: the engines of this build, sorted by name

`sim engine use` SHALL return the default engine, and `sim engine use ngspice|ohmic` SHALL set it. An engine that the build does not contain SHALL fail with `sim engine use: <name> is not available in this build`, and any other name with a usage error; neither SHALL change the setting. The choice applies to jobs started later and never to a running one (capability `simulation-engine-selection`).

`sim engine workers <n>` SHALL set the desktop worker count, `1 ≤ n ≤ physical cores`. On iPadOS, any `n` other than 1 SHALL fail with `sim engine workers: only 1 engine is available on this platform`. `sim engine reset` SHALL be refused while a job is running, and SHALL otherwise reinitialise every engine instance as in Requirement "Cancellation and fault states" of capability `simulation-engine-embedding`.

As implemented (M9 R15; row R15-SIM-2, transcribed from the decision row and left to the spec team for review): `sim engine kill <point>` arms a one-shot worker kill, a fault-injection hook for crash-containment tests. The next job started for run-set point `<point>` (a whole number of at least 0; the point index of `sim runset points`, so Monte Carlo sample `k` of a run set with a nominal sample is point `k + 1`) has its worker process killed (SIGKILL) after its deck loads and before its run starts; the job then fails with `simulation engine terminated` as after a crash (capability `simulation-engine-embedding`, Requirement "Crash containment on desktop"), its worker gets a new engine for its next job, and the kill is disarmed. `sim engine kill` returns the armed point, or an empty string; `sim engine kill off` disarms it. On iPadOS, `sim engine kill <point>` SHALL fail with `sim engine kill: the engine has no worker process on this platform`. The same in both modes of `magic-compat`.

Compatibility: native

(Hefesto decision: docs/decisions/product.md#P-7)

#### Scenario: Engine info on iPad
- **WHEN** `sim engine` is executed on iPad
- **THEN** the result SHALL include `mode in-process` and `workers 1`, and `osdi` SHALL list at least `psp103_nqs`, `r3_cmc` and `mosvar`

#### Scenario: Choosing ohmic
- **GIVEN** a desktop build with both engines and the default engine `ngspice`
- **WHEN** `sim engine use ohmic` and then `sim engine` are executed
- **THEN** the result SHALL hold `engine ohmic`, `engines ngspice,ohmic` and ohmic's version under `version`

#### Scenario: Engine that is not in the build
- **GIVEN** a build without ohmic
- **WHEN** `sim engine use ohmic` is executed
- **THEN** it SHALL fail with `sim engine use: ohmic is not available in this build`, and the default engine SHALL stay `ngspice`

#### Scenario: Worker count on iPad
- **WHEN** `sim engine workers 4` is executed on iPad
- **THEN** it SHALL fail with `sim engine workers: only 1 engine is available on this platform`

#### Scenario: A killed worker fails only its point
- **GIVEN** a Monte Carlo run set of 500 samples with a nominal sample on 4 workers
- **WHEN** `sim engine kill 234` is executed and the run set is run
- **THEN** sample 233 (point 234) SHALL be `failed` with `simulation engine terminated`, the other 500 points SHALL be `completed`, and `sim engine kill` SHALL then return an empty string (row R15-SIM-2)
