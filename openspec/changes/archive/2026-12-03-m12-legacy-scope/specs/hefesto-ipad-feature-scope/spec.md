## MODIFIED Requirements

### Requirement: Desktop-only features
These features SHALL be desktop-only in the first iPadOS release:
- running the digital flow (`digital-flow-run`), which runs external tools, and importing or updating hardened blocks (`digital-flow-block-import`)
- plowing (`plow`)
- git integration (the git parts of `hefesto-collaboration-and-diff`)

The channel and gate-array routers, `net2ir`, the netlist window, IRSIM, the Scheme interpreter and OpenAccess are not on this list: they were removed from Hefesto's scope on every platform on 2026-12-03 (Q-LEGACY-149), and their Magic commands fail with UI-SCOPE-001 (capability `ui-command-dispatch`, "Commands of removed capabilities").

The `shell` command is not on this list: it runs no process on any platform (capability `cmd-misc-edit` "Shell command").

Compatibility: native

(Hefesto decision: docs/decisions/product.md#P-13)

#### Scenario: Desktop-only command on iPad
- **WHEN** a user or script runs `plow east` on iPadOS
- **THEN** the command SHALL fail with a diagnostic stating that plowing is available only in the desktop app, and the layout SHALL be unchanged
