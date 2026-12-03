// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Seal ring recipes, request validation, input limits, the program-profile
// seam and the preview geometry (capability tapeout-seal-ring "Seal ring
// recipe registry", "Seal ring input validation", "Seal ring input limits";
// openspec/changes/m13-tapeout-sealring design.md D4, D11, D13, "Area
// contracts" RECIPE).
//
// Units: a Decimal is the user's number in µm as an integer count of
// 10^-6 µm (Q-TAPEOUT-41: at most 6 fractional digits); geometry is in nm.
//
// Owner: RECIPE.

#pragma once

#include <atomic>
#include <compare>
#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "hefesto/db/geometry.hpp"
#include "hefesto/diag/outcome.hpp"

namespace hefesto::editor {
struct EditorState;
}

namespace hefesto::tech {
class Technology;
}

namespace hefesto::tapeout::sealring {

/// A size in µm, kept exactly as a count of 10^-6 µm.
struct Decimal {
  std::int64_t micro = 0;

  static constexpr std::int64_t kPerMicron = 1'000'000;

  [[nodiscard]] static constexpr Decimal microns(std::int64_t um) noexcept { return Decimal{um * kPerMicron}; }
  [[nodiscard]] static constexpr Decimal nanometers(std::int64_t nm) noexcept { return Decimal{nm * 1000}; }
  /// The value as Python's float() of its decimal text: n / 10^6 is one
  /// correctly rounded IEEE division of two exact doubles.
  [[nodiscard]] double to_double() const noexcept;
  /// Shortest decimal text ("1000", "1000.0049", "-12.5").
  [[nodiscard]] std::string to_string() const;

  friend constexpr auto operator<=>(const Decimal&, const Decimal&) = default;
};

/// What a parsed number is, for the message of one too large to hold.
enum class Quantity : std::uint8_t { side, separation };

/// Parses a size: a finite decimal number (optional sign, digits, optional
/// '.' and at most 6 fractional digits), at most 32 characters. Non-finite
/// values, exponent forms and anything else give TAPEOUT-SEALRING-003. A
/// number with more than 9 integer digits is over every input limit, so it
/// fails as validate() would with TAPEOUT-SEALRING-040: the die side limit
/// for a side (003 "must be positive" when negative), the separation range
/// for a separation (Q-TAPEOUT-41).
[[nodiscard]] diag::Outcome<Decimal> parse_decimal(std::string_view text, Quantity quantity = Quantity::side);

enum class Kind : std::uint8_t { sky130_quadrant, ihp_side_corner, native_gf180 };

/// The spec's spelling of `kind` (`sky130-quadrant`, `ihp-side-corner`, `native`).
[[nodiscard]] std::string_view kind_name(Kind kind) noexcept;

struct Recipe {
  std::string name;                // the technology name: sky130A, ihp-sg13g2, gf180mcuD, ...
  Kind kind = Kind::sky130_quadrant;
  db::Coord ring_per_side_nm = 0;  // ring band added on each side of the chip area
  std::string marker_layer;        // layer that identifies the ring; empty = none (sky130, IHP)
  db::Coord grid_nm = 5;           // manufacturing grid the size is snapped to
  std::string top_cell;            // the ring's top cell name
};

/// Whether the current program profile supplies its own ring (design D11).
struct ProgramSealPolicy {
  bool supplied_by_program = false;
  std::string program;                     // the profile's title when supplied
  std::optional<db::Coord> ring_width_nm;  // the slot's ring width, when named
};

struct RingRequest {
  std::string recipe;
  Decimal width, height;
  bool outer = false;      // sky130: the size is the ring's outer edge
  Decimal separation{};    // ihp-sg13g2: extra separation E in µm
  bool exact = false;      // keep an off-grid size (Q-TAPEOUT-12)
  bool force = false;      // replace existing outputs (Q-TAPEOUT-39)
  bool magic_assembly = false;  // ihp-sg13g2 `-magic` (Q-TAPEOUT-13)
  std::filesystem::path dir;    // output folder
};

/// The ring's outline for the preview and recognition, in nm.
struct RingGeometry {
  db::Rect outer, inner;
  std::vector<db::Rect> preview_outline;  // the corner cells' outlines
  db::Coord slot_pitch_nm = 0;            // 0 = the recipe has no slot array
};

/// What a generator wrote.
struct GeneratedRing {
  std::string top_cell;
  std::vector<std::filesystem::path> files;
  RingGeometry geometry;
};

/// How a long computation is stopped: the preview's own flag (a newer edit)
/// or the session's interrupt, and the progress host's Cancel (`job`).
/// nullptr = not cancellable through that flag.
struct CancelToken {
  const std::atomic<bool>* flag = nullptr;
  const std::atomic<bool>* job = nullptr;

  [[nodiscard]] bool requested() const noexcept { return set(flag) || set(job); }

 private:
  [[nodiscard]] static bool set(const std::atomic<bool>* f) noexcept {
    return f != nullptr && f->load(std::memory_order_relaxed);
  }
};

/// The diagnostic of a cancelled computation (UI-INTERRUPT-001).
[[nodiscard]] diag::Diagnostic cancelled();

/// The built-in recipes of a technology, chosen by its name: sky130A,
/// sky130B, ihp-sg13g2 and gf180mcuA..D have one each; others none.
[[nodiscard]] std::vector<Recipe> recipes_for(const tech::Technology& technology);
[[nodiscard]] std::vector<Recipe> recipes_for_name(std::string_view technology_name);

/// The recipe named `name` among `recipes`; TAPEOUT-SEALRING-002 otherwise.
[[nodiscard]] diag::Outcome<Recipe> find_recipe(const std::vector<Recipe>& recipes, std::string_view name,
                                                std::string_view technology_name);

/// Checks and normalises a request (both magic-compat modes): positive
/// sizes, the separation range, the die-side limit, grid snapping to the
/// nearest larger on-grid size (kept off-grid with `exact`) and the
/// recipe's minimum. Errors: TAPEOUT-SEALRING-003, -040.
[[nodiscard]] diag::Outcome<RingRequest> validate(const Recipe& recipe, const RingRequest& request);

/// Warnings of a validated request: TAPEOUT-SEALRING-004 for a sky130
/// `-exact` size whose half and full sizes disagree (Q-TAPEOUT-12).
[[nodiscard]] std::vector<diag::Diagnostic> request_warnings(const Recipe& recipe, const RingRequest& request);

/// The ring outline of a validated request from the recipe's formulas
/// (design D5-D7); nothing is read or written. A cancelled token gives
/// cancelled().
[[nodiscard]] diag::Outcome<RingGeometry> preview(const Recipe& recipe, const RingRequest& request,
                                                  const CancelToken& cancel);

/// The program seam (design D11): until the shuttle's program profile is on
/// main, no profile supplies a ring.
[[nodiscard]] ProgramSealPolicy program_seal_policy(const editor::EditorState& editor);

/// TAPEOUT-SEALRING-030 naming the program when it supplies its own ring.
[[nodiscard]] diag::Status check_program_policy(const ProgramSealPolicy& policy);

}  // namespace hefesto::tapeout::sealring
