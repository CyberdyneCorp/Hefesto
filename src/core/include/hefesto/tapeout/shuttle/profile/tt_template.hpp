// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Tiny Tapeout pin-template selection (capability tapeout-shuttle-packages
// "Tiny Tapeout pin template selection"; tt-support-tools @ 9d13ff3e
// precheck/precheck.py:462-478). The rule is code; the template file names
// are profile data: the Tiny Tapeout profiles carry a `tinytapeout` member
// {"def_root": "tech/<pdk>/def", "templates": [paths under def_root], ...}
// (kept in ProgramProfile::extra).
//
// Owner: PROFILE.

#pragma once

#include <string>
#include <vector>

#include "hefesto/diag/outcome.hpp"
#include "hefesto/tapeout/shuttle/profile/profile.hpp"

namespace hefesto::tapeout::shuttle {

/// The `tinytapeout` member of a Tiny Tapeout profile.
struct TtTemplateData {
  std::string def_root;                 // "tech/sky130A/def"
  std::vector<std::string> templates;   // "tt_block_1x1_pg.def", "analog/tt_analog_1x2.def", ...
  std::string bundled;                  // where Hefesto bundles them, e.g. "assets/tapeout/shuttle/templates/..."
  std::string source;                   // upstream URL at the pinned commit

  friend bool operator==(const TtTemplateData&, const TtTemplateData&) = default;
};

/// Reads the `tinytapeout` member; TAPEOUT-SHUTTLE-115 when the profile has none.
[[nodiscard]] diag::Outcome<TtTemplateData> tt_template_data(const ProgramProfile& profile);

/// The pin template DEF for a project, as `<def_root>/<file>`:
/// - analog (`analog_pins > 0`): `analog/tt_analog_<tiles>` plus `_pgvaa.def`
///   with VAPWR (`_3v3.def` when the profile has no `_pgvaa` file), else `.def`;
/// - digital on ihp-sg13g2, ihp-sg13cmos5l or gf180mcuD: `tt_block_<tiles>_pgvdd.def`;
/// - digital otherwise: `tt_block_<tiles>_pg.def`.
/// The PDK is `query.pdk`, or the profile's first variant when empty.
/// TAPEOUT-SHUTTLE-115 when the profile lists no such file (unknown tiles,
/// or a PDK the profile does not cover).
[[nodiscard]] diag::Outcome<std::string> select_tt_template(const ProgramProfile& profile,
                                                            const TtTemplateQuery& query);

}  // namespace hefesto::tapeout::shuttle
