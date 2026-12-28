// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The plowing rule tables derived from the DRC section (capability plow,
// "Plowing rules derived from DRC"; openspec/changes/m12-plowing design D5,
// J3). The DRC style compiler (drc/rules/keywords_plow.cpp) fills a
// PlowRuleTables from the `width`, `spacing`, `edge` and `edge4way` lines
// it reads; finish() runs Magic's PlowDRCFinal (bin reduction and maxDist),
// and the tables are frozen with the DRC style (drc::RuleSet::plow_rules).
// A grid rescale goes through rescale() (DRCPlowScale).
//
// Magic ref: plow/PlowTech.c:180-640 (rule builders), 643-766
// (PlowDRCFinal, plowTechOptimizeRule), 898-998 (scaling); plowInt.h:197-202
// (PR_* flags).
//
// Owner: PTECH (openspec/changes/m12-plowing design D3).

#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "hefesto/tech/types.hpp"

namespace hefesto::tech {
class Technology;
}

namespace hefesto::plow {

/// The five rule flags of plowInt.h (PR_WIDTH .. PR_EDGEBACK). The origin
/// flags (edge, edge4way, edge-back) do not change how a rule is applied;
/// they take part in the reduction's equality test and in the techshow dump
/// (Q-LEGACY-61).
namespace rule_flags {
inline constexpr std::uint8_t kWidth = 0x01;          // PR_WIDTH
inline constexpr std::uint8_t kPenumbraOnly = 0x02;   // PR_PENUMBRAONLY
inline constexpr std::uint8_t kEdge = 0x04;           // PR_EDGE
inline constexpr std::uint8_t kEdge4way = 0x08;       // PR_EDGE4WAY
inline constexpr std::uint8_t kEdgeBack = 0x10;       // PR_EDGEBACK
}  // namespace rule_flags

/// One plowing rule (Magic's PlowRule): distance, outline types (LT, the
/// pr_ltypes), ok-types (OK), check plane and flags. `mod` is the one-byte
/// remainder of the last scale-down (pr_mod), so a rescale is reversible.
struct PlowRule {
  std::int32_t dist = 0;
  std::uint8_t mod = 0;
  tech::TypeMask ltypes;
  tech::TypeMask oktypes;
  tech::PlaneId plane = 0;
  std::uint8_t flags = 0;

  [[nodiscard]] bool has(std::uint8_t flag) const noexcept { return (flags & flag) != 0; }
  friend bool operator==(const PlowRule&, const PlowRule&) = default;
};

/// The width and spacing tables, one bin per (LHS type, RHS type), each bin
/// in Magic's list order (new rules are prepended, so a bin lists rules in
/// reverse order of creation), and maxDist per LHS type.
class PlowRuleTables {
 public:
  explicit PlowRuleTables(std::size_t type_count = tech::kMaxTileTypes);

  [[nodiscard]] std::size_t type_count() const noexcept { return n_; }

  /// W[l][r] and S[l][r]; empty for types out of range.
  [[nodiscard]] const std::vector<PlowRule>& width(tech::TileType l, tech::TileType r) const noexcept;
  [[nodiscard]] const std::vector<PlowRule>& spacing(tech::TileType l, tech::TileType r) const noexcept;

  /// Prepends `rule` to W[l][r] / S[l][r] (pr_next = table[l][r]; table[l][r] = pr).
  void prepend_width(tech::TileType l, tech::TileType r, const PlowRule& rule);
  void prepend_spacing(tech::TileType l, tech::TileType r, const PlowRule& rule);

  /// plowMaxDist[t]: the largest distance of any rule in W[t][*] or S[t][*]
  /// when finish() ran, then scaled by rescale() as Magic scales it.
  [[nodiscard]] std::int32_t max_dist(tech::TileType t) const noexcept;

  /// PlowDRCFinal: reduces every bin (plowTechOptimizeRule) and computes
  /// maxDist.
  void finish();

  /// DRCPlowScale(scaled, scalen, adjust_max): every rule distance scaled up
  /// by `scaled` (restoring the remainder of the last scale-down) and down
  /// by `scalen` (keeping the new remainder, rounded up when not exact);
  /// maxDist times scaled / scalen when `adjust_max`.
  void rescale(std::int32_t scaled, std::int32_t scalen, bool adjust_max);

  /// Branch point of Q-LEGACY-153 with magic-compat OFF: maxDist[t] set to
  /// the largest current distance of W[t][*] and S[t][*] (finish() without
  /// the reduction). With it ON Magic's maxDist is kept, which rescale()
  /// multiplies by the new absolute factor each time, so it drifts from the
  /// rule distances after a rescale or with a style `scalefactor`.
  void recompute_max_dist();

  friend bool operator==(const PlowRuleTables&, const PlowRuleTables&) = default;

 private:
  [[nodiscard]] std::size_t index(tech::TileType l, tech::TileType r) const noexcept;

  std::size_t n_;
  std::vector<std::vector<PlowRule>> width_;
  std::vector<std::vector<PlowRule>> spacing_;
  std::vector<std::int32_t> max_dist_;
};

/// plowTechOptimizeRule: removes every rule covered by another rule of the
/// bin (distance >= its distance, equal flags, plane and outline types, and
/// ok-types a subset of its ok-types), scanning candidates from the head.
void reduce_bin(std::vector<PlowRule>& bin);

/// Branch point of Q-LEGACY-101 (design D6): the outline types of a forward
/// rule of `spacing A B d touching_illegal` on check plane q, given
/// plane_types = T(q): T(q) & B with magic-compat ON (Magic), T(q) & A with
/// it OFF.
[[nodiscard]] tech::TypeMask touching_illegal_outline(const tech::TypeMask& plane_types, const tech::TypeMask& set_a,
                                                      const tech::TypeMask& set_b, bool magic_compat) noexcept;

/// plowScaleUp / plowScaleDown of one rule.
void scale_up(PlowRule& rule, std::int32_t factor) noexcept;
void scale_down(PlowRule& rule, std::int32_t factor) noexcept;

/// The text of `*plow techshow` (plowTechShow): the width table, then the
/// spacing table, as Magic prints them.
[[nodiscard]] std::string techshow_text(const PlowRuleTables& tables, const tech::Technology& technology);

}  // namespace hefesto::plow
