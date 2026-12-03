# Bundled shuttle program files

Program files that shuttle export copies or reads, bundled after a licence
check (openspec/changes/m13-tapeout-shuttle design D2, task 3.6). Each is
copied unmodified from the pinned commit; do not edit them, replace them only
with the files of a new pin (and a new profile version).

| Folder | Source (pinned) | Licence | Files |
|---|---|---|---|
| `tinytapeout/tech/<pdk>/def/` | TinyTapeout/tt-support-tools @ `9d13ff3e3e6202090740110438c6a10c1d62ca0f`, `tech/<pdk>/def/` | Apache-2.0 (`tinytapeout/LICENSE`) | the 70 pin-template DEFs (`tt_block_*`, `analog/tt_analog_*`) of sky130A, gf180mcuD, ihp-sg13g2 and ihp-sg13cmos5l |
| `ihp-openmpw/` | IHP-GmbH/Open-Silicon-MPW @ `18b9e30fcc6d4cbb229099201ebb0ef562e82e42` | Apache-2.0 (`ihp-openmpw/LICENSE`) | `ip-categories.json`, `TRL-templates/TRL-{Analog,Digital-Hard-IP,Mixed-Signal-IP,RF}.md` |

The Tiny Tapeout pin template of a project is chosen by
`select_tt_template` ("Tiny Tapeout pin template selection") from the list
in each Tiny Tapeout profile's `tinytapeout.templates`; the profile's
`tinytapeout.bundled` names the folder here. The IHP category table is also
transcribed into `ihp-openmpw.json` (`ip_categories`).

Their notices are listed in `THIRD_PARTY_NOTICES.md` ("bundled data" rows).
