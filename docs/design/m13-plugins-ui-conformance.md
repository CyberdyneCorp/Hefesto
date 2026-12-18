# M13 plugins UI conformance

How the M13 plugin screens match the forge design system (`openspec/specs/hefesto-design-system/spec.md`) and their reference board `docs/design/mockups/Plugins.dc.html` (`openspec/changes/m13-plugins/design.md` D18, D20; Q-PLUGIN-23). Same format and rules as [m11-mcp-ui-conformance.md](m11-mcp-ui-conformance.md).

Every row names one element of the board, the `hefesto-design-system` pattern it follows, the view model that will implement it and the test that will check it. Where Raven cannot match the board, the shell does the closest faithful thing and the gap is recorded here. Layer colors come from the display styles, never from theme tokens.

Owner: DESIGN (task 17.1: the board, the tables below and the board review). PANEL fills in the panel row (task 14.2), SHELL the others (tasks 24.1–24.4), and both record the manual runs on Linux and macOS. Status values as in the M10 and M11 records: **done** (seen in a capture of the product app and matching the board), **partial** (built, gap recorded), **model** (the toolkit-free view model is built and unit-tested; the Raven screen is not wired yet), **todo** (not built yet). Nothing is claimed from code reading alone.

## Sign-off

- [x] Design review (task 17.2): signed off 2026-12-15 by delegation under the user's rule of 2026-12-04 (recorded as delegated; not a personal sign-off). What was checked: `Plugins.dc.html` rendered in a 1440 px WKWebView (macOS, headless snapshot) in both roots, the dark one and the light one, each 3780 px tall, with no element extending past its root and nothing clipped; every D18 state in the table below is drawn: the Plugin Manager Installed tab with the six list states (active, dependency, update available, unsigned, disabled, faulted) and the details pane with permissions, extension points, commands, dependencies, the native-plugin statement and the actions; the Catalogs tab with the disabled official catalog, a verified local catalog, a catalog whose signature fails (PLUGIN-CAT-001) and the entry table; the Developer tab with the switch, the warning, extra roots, reload and per-plugin script limits; the consent sheet for trust level `publisher` / kind native, `unsigned` / script with `process.exec` and an unlisted `network:` host in the warning style, and `hefesto` / built-in; the update-consent sheet with a new permission and a changed signing key; the post-crash prompt; the developer-mode status-bar segment with the exact text of the "Indicator" scenario; the safe-mode banner; and a plugin panel docked beside the DRC panel drawing all eleven node types (column, row, label, button, text-field, number-field, toggle, choice, table with a cross-probe row, image, plot). Cards and sheets follow the theme while the canvas keeps its dark tokens. No board change is asked for. No screen of the app exists yet, so none was compared.

## Board (DESIGN, task 17.1)

Drawn on 2026-12-15 (M13 plugins round 2, branch `m13-plugins-round2-harness-docs`) in the M2–M4/M10/M11 board format: the shared forge token `<style>` block (dark and light through `data-theme` on the root; a second root repeats every state in the light theme), the 1.6 px stroke icon set plus eight plugin icons, numbered annotation pins and "Notes for SHELL" under the board, every control naming the command or setting it drives. Checked in 1440 px WKWebView snapshots of both roots (not committed).

| Board | File | States drawn |
|---|---|---|
| Plugins | `Plugins.dc.html` (1440 × 7560: two roots of 3780) | Plugin Manager window and tabs (pin 1), installed list (2), details (3), actions (4); Catalogs (5); Developer (6); consent sheets per trust level and kind (7 publisher/native, 8 unsigned/script with warnings, 9 hefesto/built-in); update consent (10); post-crash prompt (11); developer-mode segment (12); safe-mode banner (13); plugin panel beside the DRC panel (14) |

## Screens (D18; tasks 14.2, 24.1–24.4)

| Board element (pin) | Spec pattern (`hefesto-design-system`) | View model (planned) | Test (planned) | Status |
|---|---|---|---|---|
| Plugin Manager window and tabs (1) | "Plugins" bullet; dialog frame of the M4/M11 boards; tabs | `PluginManagerModel` (`plugin/view/`) | `tests/unit/plugin/view/` | todo |
| Installed list (2) | list rows with a state chip: shape + text + color | `PluginManagerModel::rows` over `Runtime::list` | same | todo |
| Details (3) | inspector key–value list in JetBrains Mono; chips | `PluginManagerModel::details` | same | todo |
| Actions (4) | buttons; danger button for Uninstall | `plugin enable|disable`, revoke, update check, uninstall with dependents | same | todo |
| Catalogs (5) | list rows with switches; error line with ■ and the code; table | `CatalogsModel` (CATALOG, R4) | same | todo |
| Developer (6) | switch; warning banner; list rows; numeric fields | settings `plugins.developerMode`, `plugins.extraRoots`, `plugins.script.*` | same | todo |
| Consent sheets (7–9) | sheet frame; permission rows grouped; warning style for `process.exec` and unlisted hosts | `ConsentModel` (`plugin/view/`, the PACKAGE model of "Consent UI") | `tests/unit/plugin/view/consent_*` | todo |
| Update consent (10) | sheet frame; key-change warning | `ConsentModel` with the previous grant | same | todo |
| Post-crash prompt (11) | dialog of the operations board's "quit unexpectedly" | `fault::check_previous_session()` result | FAULT 12.4 tests | todo |
| Developer-mode segment (12) | status-bar segment; "Status is never color-only" | status bar model, append-only segment | status bar test | todo |
| Safe-mode banner (13) | info banner above the canvas | session flag | shell test | todo |
| Plugin panel (14) | dock panel of "M2 — dockable and collapsible panels" | `panel::Tree` rendered by `plugin_panel_host` (PANEL 14.2) | "Same panel on both shells" (desktop part, PLUGIN-UI-01) | todo |

## Open items

- PANEL (14.2) and SHELL (24.x) fill in the view-model and test columns as they land.
- PNG renders under `docs/images/ui/` come with a later render pass.
