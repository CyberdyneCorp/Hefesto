// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The sky130 seal ring generator (capability tapeout-seal-ring "sky130 seal
// ring dimensions", "sky130 seal ring assembly", "Reference generator host
// mechanics"; openspec/changes/m13-tapeout-sealring design.md D5, "Area
// contracts" SKY). Follows open_pdks c6df28c1
// sky130/custom/scripts/seal_ring_generator/sky130_gen_sealring.py
// (Apache-2.0); the templates are read from the project's pinned PDK
// (Q-TAPEOUT-35) and never shipped.
//
// Owner: SKY.

#pragma once

#include <array>
#include <cstdint>
#include <functional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "hefesto/diag/outcome.hpp"
#include "hefesto/platform/file_system.hpp"
#include "hefesto/platform/services.hpp"
#include "hefesto/tapeout/sealring/recipe/limits.hpp"
#include "hefesto/tapeout/sealring/recipe/recipe.hpp"

namespace hefesto::cmd {
class CommandRegistry;
}

namespace hefesto::tech {
class Technology;
}

namespace hefesto::tapeout::sealring::sky130 {

/// The values of "sky130 seal ring dimensions" (Magic units of
/// `magscale 1 2`: 1 unit = 0.005 µm).
struct Sky130Dims {
  double fwidth = 0, fheight = 0;
  std::int64_t swidth = 0, sheight = 0;  // round(f·100), half to even
  std::int64_t swidthx5 = 0;
  std::int64_t dwidth = 0, dheight = 0;  // trunc(f·200)
  std::int64_t qwidth = 0, qheight = 0;  // round(f·50), half to even
  std::int64_t nslots_x = 0, nslots_y = 0;

  /// dwidth == 2·swidth and dheight == 2·sheight (Q-TAPEOUT-12).
  [[nodiscard]] bool aligned() const noexcept { return dwidth == 2 * swidth && dheight == 2 * sheight; }
};

/// Python's round() of a double: the exact value rounded to the nearest
/// integer, ties to even (independent of the floating-point environment).
[[nodiscard]] double round_half_even(double x) noexcept;

/// The reference's arithmetic in IEEE double (Q-TAPEOUT-12, replicated in
/// both modes): with `outer`, 12 is first subtracted from w and h.
[[nodiscard]] Sky130Dims sky130_dims(double w, double h, bool outer);

/// Where the PDK's files are: `<variant>/libs.tech/magic` and the variant.
struct PdkPaths {
  platform::Path magic_dir;
  std::string variant;
};

/// The session technology's `libs.tech/magic` directory and variant
/// (the technology file the project's pinned PDK loaded).
[[nodiscard]] PdkPaths pdk_paths_for(const tech::Technology& technology);

/// The templates, in the reference's copy order.
inline constexpr std::array<std::string_view, 21> kPolygons = {
    "sr_polygon00007", "sr_polygon00027", "sr_polygon00011", "sr_polygon00028", "sr_polygon00001",
    "sr_polygon00015", "sr_polygon00031", "sr_polygon00002", "sr_polygon00016", "sr_polygon00032",
    "sr_polygon00003", "sr_polygon00019", "sr_polygon00035", "sr_polygon00004", "sr_polygon00020",
    "sr_polygon00036", "sr_polygon00005", "sr_polygon00023", "sr_polygon00039", "sr_polygon00006",
    "sr_polygon00024"};
inline constexpr std::string_view kNikon = "nikon_sealring_shape";
inline constexpr std::string_view kSlots = "sealring_slots";
inline constexpr std::string_view kSlotsArray = "seal_ring_slots_array";
inline constexpr std::string_view kCorner = "seal_ring_corner";
inline constexpr std::string_view kCornerAbstract = "seal_ring_corner_abstract";
inline constexpr std::string_view kTechFile = "sky130seal_ring.tech";
inline constexpr std::string_view kTop = "advSeal_6um_gen";

/// The template folder of a PDK.
[[nodiscard]] platform::Path template_dir(const PdkPaths& pdk);

/// The template files' texts, by cell name (and the technology text).
struct Templates {
  std::vector<std::pair<std::string, std::string>> cells;  // name -> .mag text, reference order
  std::string tech;                                        // sky130seal_ring.tech
  [[nodiscard]] const std::string* find(std::string_view name) const;
};

/// Reads every template through the caps of design D13: a missing file
/// gives TAPEOUT-SEALRING-010, a file over the caps TAPEOUT-SEALRING-040.
[[nodiscard]] diag::Outcome<Templates> read_templates(platform::FileSystem& fs, const PdkPaths& pdk);

/// One `re.sub(token, value, line)` per token, in order, on every line;
/// lines split as Python's str.splitlines() and each printed with "\n".
[[nodiscard]] std::string substitute_tokens(std::string_view text,
                                            const std::vector<std::pair<std::string, std::string>>& tokens);

/// The slot array rewrite: every `array 0` line becomes `array 0 <n> 5000 0
/// 0 430`, with n = nslots_x once a line containing `slots_X` was seen and
/// nslots_y before.
[[nodiscard]] std::string rewrite_slot_arrays(std::string_view text, std::int64_t nslots_x, std::int64_t nslots_y);

/// The stretched cells and the generated top cells, as the reference writes
/// them into its working folder.
struct StretchedCells {
  std::vector<std::pair<std::string, std::string>> cells;  // name -> .mag text (tech sky130seal_ring)
  std::string top;            // advSeal_6um_gen.mag for GDS generation
  std::string abstract_top;   // the abstract advSeal_6um_gen.mag (tech <variant>)
  std::string corner_abstract;  // seal_ring_corner_abstract.mag
};

/// `variant` is the technology both abstract views name (abstract_tech).
[[nodiscard]] StretchedCells stretch(const Templates& templates, const Sky130Dims& dims, std::string_view variant);

/// The technology the abstract views name. sky130_gen_sealring.py writes
/// `tech sky130A` for every variant, and so does its corner template:
/// magic-compat ON copies that, OFF names the project's variant.
[[nodiscard]] std::string_view abstract_tech(std::string_view variant, bool magic_compat);

/// The top cell the reference writes for GDS generation (six instances).
[[nodiscard]] std::string gds_top_text(const Sky130Dims& dims);
/// The abstract view (tech `variant`, four instances, four properties).
[[nodiscard]] std::string abstract_top_text(const Sky130Dims& dims, std::string_view variant);

/// What generation needs from the session: the command table and services
/// of a private session in which `sky130seal_ring.tech` is loaded (the
/// user's technology is never changed), and the compat mode.
struct GenerationHost {
  const cmd::CommandRegistry& registry;
  platform::PlatformServices services;  // `files` is where outputs go
  bool magic_compat = true;
  /// Called with the fraction done in [0, 1] after each step (templates
  /// read, cells stretched, each generate_gds.tcl step, files written): the
  /// session's progress display (the command passes its job host's report).
  /// May be empty.
  std::function<void(double fraction)> progress = {};
};

/// The three output files of a request's folder.
[[nodiscard]] std::array<platform::Path, 3> output_files(const RingRequest& request);

/// TAPEOUT-SEALRING-020 naming the first existing output, unless `force`.
[[nodiscard]] diag::Status check_outputs(platform::FileSystem& fs, const RingRequest& request);

/// The GDS of the stretched cells, written by the private session's
/// `gds write` as generate_gds.tcl does; nothing touches the user's files.
/// A failure inside the private session (its technology load or a step)
/// is TAPEOUT-SEALRING-050 carrying the inner code and text.
[[nodiscard]] diag::Outcome<std::string> generate_gds(const StretchedCells& cells, const Templates& templates,
                                                      GenerationHost& host, const CancelToken& cancel);

/// Generates the ring for a validated request: checks the outputs first
/// (TAPEOUT-SEALRING-020), reads the templates, stretches them, writes
/// advSeal_6um_gen.gds, advSeal_6um_gen.mag and seal_ring_corner_abstract.mag
/// atomically (TAPEOUT-SEALRING-050). A cancelled token writes nothing.
[[nodiscard]] diag::Outcome<GeneratedRing> generate_sky130(const RingRequest& request, const PdkPaths& pdk,
                                                           GenerationHost& host, const CancelToken& cancel);

}  // namespace hefesto::tapeout::sealring::sky130
