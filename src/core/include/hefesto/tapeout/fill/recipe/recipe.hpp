// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Fill recipes and density rule sets (capability tapeout-fill-and-density,
// "Fill recipe registry", "Density rule sets", "Fill recipe and rule-set
// data"; openspec/changes/m13-tapeout-fill/design.md D4, "Area contracts"
// RECIPE). These are the in-memory form of the JSON data files
// (assets/tapeout/fill/<family>.json, schema 1; Q-TAPEOUT-45). Every size is
// in nanometres; densities are fractions in [0, 1].
//
// Owner: RECIPE.

#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace hefesto::tapeout::fill {

/// A length in nanometres (data files give micrometres; whole nanometres only).
using Nm = std::int64_t;

/// "Fill recipe registry": how a recipe produces fill.
enum class RecipeKind : std::uint8_t {
  magic_tiled_style,  // a cifoutput style on flattened tiles (sky130 generate_fill.py)
  magic_paint_style,  // a cifoutput style painted back as fill types (gf180mcu metfill)
  native,             // Hefesto's lattice fill (IHP, gf180mcu-native; Q-TAPEOUT-52)
};

/// The sky130 tile clamp (Q-TAPEOUT-4): the reference script's comparison of
/// an absolute coordinate with a width, or the clamp to the extent.
enum class Clamp : std::uint8_t { reference, extent };

/// The output GDS layers of sky130 fill (Q-TAPEOUT-9): the recipe tech's
/// x/99 layers, or the x/28 layers through the recipe's mapping table.
enum class GdsLayers : std::uint8_t { x99, x28 };

struct GdsPair {
  int layer = 0;
  int datatype = 0;
  friend bool operator==(const GdsPair&, const GdsPair&) = default;
};

/// Where a value comes from (D2 licence boundary: rule values only): the
/// deck, script or tech file, the pinned commit, the rule or key name and,
/// when known, the lines.
struct SourceTrace {
  std::string file;
  std::string ref;
  std::string rule;
  std::string lines;
  friend bool operator==(const SourceTrace&, const SourceTrace&) = default;
};

/// The native lattice of one fill layer (Q-TAPEOUT-52): a square cell, the
/// pitch (cell plus fill-to-fill spacing) and the fill-to-drawn spacing.
struct Lattice {
  Nm cell = 0;
  Nm pitch = 0;
  Nm drawn_spacing = 0;
  SourceTrace source;
  friend bool operator==(const Lattice&, const Lattice&) = default;
};

/// Another layer a native fill layer keeps clear of (the PDK's `*.filler`
/// spacing rules to gates, wells, markers): `area` keeps the fill `spacing`
/// away from the shapes, `edge` only from their boundary (a well: fill may
/// sit inside or outside it, never across or near its edge).
enum class KeepoutMode : std::uint8_t { area, edge };

struct Keepout {
  GdsPair gds;
  Nm spacing = 0;
  KeepoutMode mode = KeepoutMode::area;
  std::string rule;                  // the deck rule the spacing comes from
  friend bool operator==(const Keepout&, const Keepout&) = default;
};

/// One fill layer of a recipe.
struct FillLayer {
  std::string name;                  // fill layer or type name (met1fill, Metal1, ...)
  std::string paint_type;            // the layout type painted (fillm1); not for magic-tiled-style
  GdsPair gds;                       // output layer/datatype
  std::optional<GdsPair> drawn;      // the drawn layer it fills around (native)
  std::optional<double> target;      // native: stop placing at this window density
  std::optional<Lattice> lattice;    // native only
  std::vector<Keepout> keepouts;     // native only
  std::string on;                    // native: only on sites where this earlier layer placed fill
  bool on_request = false;           // generated only when options.layers names it (Q-TAPEOUT-6)
  SourceTrace source;
  friend bool operator==(const FillLayer&, const FillLayer&) = default;
};

/// One row of the x/28 mapping table of sky130 (Q-TAPEOUT-9).
struct GdsRemap {
  GdsPair from;
  GdsPair to;
  friend bool operator==(const GdsRemap&, const GdsRemap&) = default;
};

struct RecipeOptions {
  Clamp clamp = Clamp::reference;
  GdsLayers gds_layers = GdsLayers::x99;
  std::vector<std::string> layers;   // enabled on-request layers (difffill, polyfill)
  bool keep_tiles = false;           // -keep: write the tile files (Q-TAPEOUT-47)
  friend bool operator==(const RecipeOptions&, const RecipeOptions&) = default;
};

struct Recipe {
  std::string id;
  std::vector<std::string> pdks;     // PDK variants it serves (sky130A, gf180mcuD, ...)
  bool is_default = false;           // the default recipe of those PDKs
  RecipeKind kind = RecipeKind::native;
  std::string tech;                  // tech file to load; "<variant>" is substituted; empty = project tech
  std::string style;                 // cifoutput style (magic-* kinds)
  std::string variant;               // style variant ("tiled"); empty = "()"
  Nm tile = 0;                       // magic-tiled-style tile size
  Nm halo = 0;                       // magic-tiled-style halo (at most tile/2)
  Nm window = 0;                     // native: density window
  Nm step = 0;                       // native: window step
  std::vector<FillLayer> layers;
  std::vector<std::string> blockages;  // blockage layers or types (fillblock, obsm1, *.nofill)
  std::vector<GdsRemap> x28_map;
  SourceTrace x28_source;
  RecipeOptions options;
  std::string rule_set;              // rule set checked after fill (empty = the PDK default)
  bool provisional = false;          // values not yet from the PDK deck (gf180mcu, Q-TAPEOUT-7)
  SourceTrace source;
  std::string origin;                // the file it was read from (lookup, Q-TAPEOUT-45)
  friend bool operator==(const Recipe&, const Recipe&) = default;
};

/// `region`: a deck rule that is not a density bound (gf180mcu DCF.1a, "fill
/// every gap wider than 20 µm"); listed with its trace and reported as not
/// measured natively (Q-TAPEOUT-135).
enum class RuleScope : std::uint8_t { global, window, region };

/// How a rule set is evaluated: the sky130 check_density stepped check
/// (exact, Q-TAPEOUT-5) or Hefesto's native windows of a KLayout deck
/// (labelled "native (not sign-off)", Q-TAPEOUT-51).
enum class RuleSetKind : std::uint8_t { check_density, native };

/// One density rule ("Density rule sets"). Bounds are inclusive; a rule with
/// neither bound is informational (sky130 POLY, Q-TAPEOUT-16).
struct DensityRule {
  std::string id;
  std::string layer;                 // layer expression (density style layer or GDS layers)
  RuleScope scope = RuleScope::global;
  Nm window = 0;                     // window scope only
  Nm step = 0;                       // window scope only
  std::optional<double> min;
  std::optional<double> max;
  bool blocking = true;
  /// A value equal to a bound fails too, as the rule's deck reports it
  /// (Q-TAPEOUT-341); false: only a value strictly outside fails.
  bool exclusive = false;
  SourceTrace source;
  friend bool operator==(const DensityRule&, const DensityRule&) = default;
};

/// One boundary layer, in the order "Density boundary selection" tries them.
struct BoundaryLayer {
  std::string name;
  GdsPair gds;
  friend bool operator==(const BoundaryLayer&, const BoundaryLayer&) = default;
};

struct RuleSet {
  std::string id;
  std::vector<std::string> pdks;
  bool is_default = false;
  RuleSetKind kind = RuleSetKind::native;
  std::vector<BoundaryLayer> boundary;
  std::vector<DensityRule> rules;
  std::string origin;                // the file it was read from
  friend bool operator==(const RuleSet&, const RuleSet&) = default;
};

/// One parsed data file.
struct CatalogFile {
  std::string family;
  std::vector<Recipe> recipes;
  std::vector<RuleSet> rule_sets;
  std::string origin;
};

}  // namespace hefesto::tapeout::fill
