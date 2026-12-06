# m13-operations

M13 operations, onboarding and packaging, pulled forward so that the user can take a design to a fab sooner: opt-in crash reporting and telemetry with a local preview of what is sent, signed update channels (stable, beta) with Ed25519 verification and no silent install, published and checked system requirements (`hefesto-product-operations`); the new-project wizard and `project new`, templates and example designs for sky130A, gf180mcuD and ihp-sg13g2, interactive tutorials and structured command help (`hefesto-onboarding-and-help`); and the M13 packaging deliverable: an AppImage and a `.deb` for x86_64 and aarch64, and a macOS `.app` with MoltenVK bundled, with code signing and notarization wired to run only when the user's secrets exist (`hefesto-build-and-distribution`, "Release packaging pipeline").

**Status: plan drafted 2026-12-06; every decision approved 2026-12-06 under the user's standing rule of 2026-12-02 (follow the recommendation); gate G0 passed 2026-12-06.**
- Neither capability cited an open question before the plan. Q-TAPEOUT-125 to -155 are new and approved (`docs/decisions/m13-operations-decision-table.md`); `check_milestone_readiness.py --milestone M13` lists no entry for the two capabilities.
- The spec amendments are applied directly to the living specs (`skip_specs: true`): six requirements added to `hefesto-product-operations`, four added and one bullet amended in `hefesto-onboarding-and-help`, one added to `hefesto-build-and-distribution` (proposal "Modified Capabilities").
- Personal items, never marked approved here: the Apple Developer ID certificate and notary key, the release signing key, the production endpoints and update feed host, the privacy policy text, and the outside review of the privacy design (decision table, "Personal items").

Rounds 1–4 of `tasks.md` may start (design D1). Round 1: tasks 2.1–2.5, 3.1–3.4, 4.1–4.3, 5.1–5.6, 8.1–8.4, 10.1–10.4, 14.1–14.3, 15.1–15.3, 16.1–16.4, 17.1–17.2 and 18.1.
