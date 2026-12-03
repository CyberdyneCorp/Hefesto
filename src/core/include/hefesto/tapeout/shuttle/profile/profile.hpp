// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The program profile model (capability tapeout-shuttle-packages "Program
// profile format", "Built-in program profiles", "Program sources and
// verification"; openspec/changes/m13-tapeout-shuttle/design.md D4, D5).
//
// This header is the read-only contract of Q-TAPEOUT-27: the shuttle change
// owns the model, and the sign-off checklist (m13-tapeout-signoff) reads
// `checks`, `requirements`, `layers` and `slots`. It holds types only; the
// reader, validator, diff, sources and registry are PROFILE's, in their own
// headers next to this one. Published in round 1; from then on it changes
// only additively (new fields with defaults, new enumerators at the end).
//
// Everything a program decides is data here, with a version and a
// verification record (Q-TAPEOUT-15, -21); code holds generators and
// validators, not program facts.
//
// Owner: SCAFFOLD (types); PROFILE (everything else in profile/).

#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace hefesto::tapeout::shuttle {

/// The PDK a profile targets (JSON `pdk`).
struct PdkRule {
  std::string family;                           // "sky130", "gf180mcu", "ihp-sg13g2"
  std::vector<std::string> variants;            // allowed variants: "sky130A", "gf180mcuD"
  std::optional<std::string> required_version;  // an exact PDK version hash, when the program pins one
  std::optional<std::string> minimum_version;   // the oldest accepted version hash

  friend bool operator==(const PdkRule&, const PdkRule&) = default;
};

/// One die area a package may take (JSON `slots[]`): a fixed size, or a
/// generator rule that derives it (e.g. the Tiny Tapeout tile table).
struct Slot {
  std::string name;                  // "1x1", "0p5x1", "user_area"
  std::optional<double> width_um;    // fixed die width; empty with a generator
  std::optional<double> height_um;   // fixed die height; empty with a generator
  std::optional<std::string> generator;     // rule name, e.g. "tt-tiles"; empty for a fixed size
  std::optional<std::string> template_def;  // pin-template DEF whose DIEAREA gives the size (Tiny Tapeout)

  friend bool operator==(const Slot&, const Slot&) = default;
};

/// How the package top cell is named (JSON `top`): exactly one form.
struct TopRule {
  enum class Kind : std::uint8_t {
    literal,     // {"literal": NAME} (one or more accepted names, the first is the default)
    pattern,     // {"pattern": GLOB, "equals_file_stem": bool}
    from_field,  // {"from_field": PATH} (a metadata field, e.g. doc/info.json top_cell_name)
  };
  Kind kind = Kind::literal;
  std::vector<std::string> literals;  // Kind::literal
  std::string pattern;                // Kind::pattern, e.g. "tt_um_*"
  std::string from_field;             // Kind::from_field, e.g. "top_cell_name"
  bool equals_file_stem = false;      // the layout file stem must equal the top name
  /// JSON `default`: the name proposed when the user names no top, for a
  /// pattern or from_field rule (wafer.space `chip_top`); empty when the
  /// program has none. A literal rule's default is its first name.
  std::string default_name;

  friend bool operator==(const TopRule&, const TopRule&) = default;
};

/// A layer named by the PDK `.lyp` name, or by a GDS layer/datatype pair.
struct LayerRef {
  std::string name;                   // "met5"; may be empty when layer/datatype are given
  std::optional<std::int32_t> layer;  // GDS layer number
  std::optional<std::int32_t> datatype;

  friend bool operator==(const LayerRef&, const LayerRef&) = default;
};

/// How a power pin is marked in LEF (`USE POWER` / `USE GROUND`).
enum class PinUse : std::uint8_t { power, ground };

/// A power pin the program expects on the top (Tiny Tapeout VGND, VDPWR, VAPWR).
struct PowerPin {
  std::string name;
  PinUse use = PinUse::power;
  bool optional = false;  // e.g. VAPWR, present only for analog projects

  friend bool operator==(const PowerPin&, const PowerPin&) = default;
};

/// JSON `layers`.
struct LayerRules {
  std::vector<LayerRef> valid;
  std::vector<LayerRef> forbidden;
  std::string boundary;  // layer name of the boundary (prBoundary), empty when none
  std::vector<LayerRef> pin_layers;
  std::vector<PowerPin> power_pins;

  friend bool operator==(const LayerRules&, const LayerRules&) = default;
};

/// JSON `requires`: assembly steps and layout properties the program
/// demands. `seal_ring_cell` and `fill_cell` are name patterns (globs) that
/// accept a seal-ring or fill cell already in the layout while the
/// generator ports are stubs (Q-TAPEOUT-26).
struct Requires {
  bool seal_ring = false;
  bool fill = false;
  bool lvs = false;
  bool origin_zero = false;
  bool dbu_0_001 = false;
  std::vector<std::string> seal_ring_cell;  // name patterns of an accepted existing seal-ring cell
  std::vector<std::string> fill_cell;       // name patterns of an accepted existing fill cell
  /// Program identification cells placed in step 4 of "Final layout
  /// assembly" (wafer.space Chip-on-Board), each exactly once, required
  /// when `identification_option` is selected ("cob"), or always when it is empty.
  std::vector<std::string> identification_cells;
  std::string identification_option;

  friend bool operator==(const Requires&, const Requires&) = default;
};

/// Severity of a checklist item: an `error` item blocks `ready`, a
/// `warning` item does not (e.g. ChipFoundry `magic_drc`, non-gating).
enum class CheckSeverity : std::uint8_t { error, warning };

/// One `-rd name=value` variable of a KLayout deck run.
struct KlayoutVariable {
  std::string name;
  std::string value;

  friend bool operator==(const KlayoutVariable&, const KlayoutVariable&) = default;
};

/// A KLayout deck a checklist item runs (externally, P-18).
struct KlayoutDeck {
  std::string deck;  // deck file name or path as the program names it
  std::vector<KlayoutVariable> variables;

  friend bool operator==(const KlayoutDeck&, const KlayoutDeck&) = default;
};

/// One checklist item, in the program's order (JSON `checks[]`).
struct CheckItem {
  std::string id;            // stable id within the profile, e.g. "klayout-feol"
  std::string program_name;  // the program's own check name: "KLayout FEOL", "topcell_check"
  CheckSeverity severity = CheckSeverity::error;
  bool waivable = false;
  /// Set for a repository-policy item outside layout scope (shown as
  /// `external`): the link to the program's own precheck.
  std::optional<std::string> external;
  std::optional<KlayoutDeck> klayout;
  /// PDK variants the item applies to; empty = every variant of the profile.
  std::vector<std::string> pdk_variants;

  friend bool operator==(const CheckItem&, const CheckItem&) = default;
};

/// How a package file is produced (JSON `package[].generator`).
enum class Generator : std::uint8_t {
  gds,
  gds_gz,
  oas,
  lef,
  def,
  mag,
  verilog_blackbox,
  verilog_gl,
  metadata,
  copy,
};

/// One package file (JSON `package[]`); `path` uses `{top}`, `{pdk}`, `{slot}`.
struct PackageEntry {
  std::string path;
  Generator generator = Generator::copy;
  bool required = true;
  std::optional<std::string> source;  // Generator::copy: what is copied (template or project file)

  friend bool operator==(const PackageEntry&, const PackageEntry&) = default;
};

/// Which metadata file a program needs (JSON `metadata_schema`).
enum class MetadataKind : std::uint8_t { tinytapeout_info_yaml, ihp_info_json };

struct MetadataSchema {
  MetadataKind kind = MetadataKind::tinytapeout_info_yaml;
  std::string path;            // "info.yaml", "doc/info.json"
  std::string schema_version;  // e.g. "6" (info.yaml yaml_version)

  friend bool operator==(const MetadataSchema&, const MetadataSchema&) = default;
};

/// How a program template clone is recognised in a target folder
/// (Q-TAPEOUT-30): every path listed exists.
struct TemplateMarker {
  std::vector<std::string> paths;  // e.g. "info.yaml", ".github/workflows/gds.yaml"
  std::string template_url;        // the template repository, for display

  friend bool operator==(const TemplateMarker&, const TemplateMarker&) = default;
};

/// A source a profile's facts were read from (Q-TAPEOUT-15).
struct VerificationSource {
  std::string url;
  std::string commit;     // repository commit hash; empty for a web page
  std::string date_read;  // ISO date, e.g. "2026-12-02"

  friend bool operator==(const VerificationSource&, const VerificationSource&) = default;
};

/// A fact that could not be confirmed from a primary source.
struct UnverifiedFact {
  std::string fact;           // e.g. "die-area limit"
  std::string check_against;  // URL to check it against

  friend bool operator==(const UnverifiedFact&, const UnverifiedFact&) = default;
};

/// JSON `verification` ("Program sources and verification").
struct Verification {
  std::vector<VerificationSource> sources;
  std::vector<UnverifiedFact> unverified;
  std::string last_confirmed;  // ISO date the facts were last confirmed

  friend bool operator==(const Verification&, const Verification&) = default;
};

/// A JSON member the model does not know, kept and ignored (design D5):
/// the key path from the document root ("/pdk/foo") and its value as
/// compact JSON text. The public model does not expose nlohmann::json,
/// which the core links privately.
struct UnknownMember {
  std::string path;
  std::string json;

  friend bool operator==(const UnknownMember&, const UnknownMember&) = default;
};

/// A program profile ("Program profile format").
struct ProgramProfile {
  std::string id;  // "tinytapeout-sky130A", "chipfoundry-caravel"
  std::uint32_t version = 0;
  std::string title;
  std::string url;
  std::vector<std::string> aliases;  // e.g. "caravel-user-project"
  PdkRule pdk;
  std::vector<Slot> slots;
  TopRule top;
  LayerRules layers;
  Requires requirements;  // JSON `requires` (a C++ keyword)
  std::vector<CheckItem> checks;
  std::vector<PackageEntry> package;
  std::optional<MetadataSchema> metadata;  // JSON `metadata_schema`
  TemplateMarker template_marker;
  std::vector<std::string> external_steps;
  Verification verification;
  std::string notes;  // free text, deadlines when known
  std::vector<UnknownMember> extra;

  friend bool operator==(const ProgramProfile&, const ProgramProfile&) = default;
};

/// What the Tiny Tapeout pin-template selection needs from `info.yaml`
/// ("Tiny Tapeout pin template selection"), so PROFILE's
/// select_tt_template does not depend on META's model.
struct TtTemplateQuery {
  std::string pdk;  // PDK variant
  int analog_pins = 0;
  bool uses_vapwr = false;
  std::string tiles;  // "1x1", "2x2", ...

  friend bool operator==(const TtTemplateQuery&, const TtTemplateQuery&) = default;
};

}  // namespace hefesto::tapeout::shuttle
