// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// plow::PlowRuleTables: the plowing width and spacing bins, their reduction
// (PlowDRCFinal, plowTechOptimizeRule), the grid rescale (DRCPlowScale,
// plowScaleUp, plowScaleDown) and the `*plow techshow` text (plowTechShow,
// plowTechShowTable, plowTechPrintRule). Capability plow, "Plowing rules
// derived from DRC" and "Plow diagnostics".
//
// Ported from Magic VLSI 8.3.694 plow/PlowTech.c, Copyright (C) 1985, 1990
// Regents of the University of California (see THIRD_PARTY_NOTICES.md).
//
// Owner: PTECH (openspec/changes/m12-plowing design D3, D5).

#include "hefesto/plow/tech/rules.hpp"

#include <algorithm>
#include <array>
#include <cstddef>
#include <limits>
#include <string_view>

#include "hefesto/drc/rules/query.hpp"
#include "hefesto/tech/technology.hpp"

namespace hefesto::plow {

namespace {

const std::vector<PlowRule>& empty_bin() {
  static const std::vector<PlowRule> kEmpty;
  return kEmpty;
}

std::int32_t clamp32(std::int64_t v) noexcept {
  return static_cast<std::int32_t>(std::clamp<std::int64_t>(v, std::numeric_limits<std::int32_t>::min(),
                                                            std::numeric_limits<std::int32_t>::max()));
}

/// Whether `other` covers `cand` (the test of plowTechOptimizeRule).
bool covers(const PlowRule& other, const PlowRule& cand) noexcept {
  return other.dist >= cand.dist && other.flags == cand.flags && other.plane == cand.plane &&
         other.ltypes == cand.ltypes && cand.oktypes.contains(other.oktypes);
}

std::int32_t bin_max(const std::vector<PlowRule>& bin, std::int32_t current) noexcept {
  for (const PlowRule& rule : bin) {
    current = std::max(current, rule.dist);
  }
  return current;
}

}  // namespace

PlowRuleTables::PlowRuleTables(std::size_t type_count)
    : n_(std::min(type_count, tech::kMaxTileTypes)), width_(n_ * n_), spacing_(n_ * n_), max_dist_(n_, 0) {}

std::size_t PlowRuleTables::index(tech::TileType l, tech::TileType r) const noexcept {
  return std::size_t{l} * n_ + r;
}

const std::vector<PlowRule>& PlowRuleTables::width(tech::TileType l, tech::TileType r) const noexcept {
  return l < n_ && r < n_ ? width_[index(l, r)] : empty_bin();
}

const std::vector<PlowRule>& PlowRuleTables::spacing(tech::TileType l, tech::TileType r) const noexcept {
  return l < n_ && r < n_ ? spacing_[index(l, r)] : empty_bin();
}

void PlowRuleTables::prepend_width(tech::TileType l, tech::TileType r, const PlowRule& rule) {
  if (l < n_ && r < n_) {
    auto& bin = width_[index(l, r)];
    bin.insert(bin.begin(), rule);
  }
}

void PlowRuleTables::prepend_spacing(tech::TileType l, tech::TileType r, const PlowRule& rule) {
  if (l < n_ && r < n_) {
    auto& bin = spacing_[index(l, r)];
    bin.insert(bin.begin(), rule);
  }
}

std::int32_t PlowRuleTables::max_dist(tech::TileType t) const noexcept {
  return t < n_ ? max_dist_[t] : 0;
}

void PlowRuleTables::finish() {
  for (std::size_t i = 0; i < n_; ++i) {
    std::int32_t m = 0;
    for (std::size_t j = 0; j < n_; ++j) {
      reduce_bin(width_[i * n_ + j]);
      m = bin_max(width_[i * n_ + j], m);
      reduce_bin(spacing_[i * n_ + j]);
      m = bin_max(spacing_[i * n_ + j], m);
    }
    max_dist_[i] = m;
  }
}

void PlowRuleTables::rescale(std::int32_t scaled, std::int32_t scalen, bool adjust_max) {
  if (scaled <= 0 || scalen <= 0) {
    return;
  }
  for (auto* table : {&width_, &spacing_}) {
    for (std::vector<PlowRule>& bin : *table) {
      for (PlowRule& rule : bin) {
        scale_up(rule, scaled);
        scale_down(rule, scalen);
      }
    }
  }
  if (adjust_max) {
    for (std::int32_t& m : max_dist_) {
      m = clamp32(std::int64_t{m} * scaled / scalen);
    }
  }
}

void PlowRuleTables::recompute_max_dist() {
  for (std::size_t i = 0; i < n_; ++i) {
    std::int32_t m = 0;
    for (std::size_t j = 0; j < n_; ++j) {
      m = bin_max(spacing_[i * n_ + j], bin_max(width_[i * n_ + j], m));
    }
    max_dist_[i] = m;
  }
}

void reduce_bin(std::vector<PlowRule>& bin) {
  // The candidate scan of plowTechOptimizeRule: a candidate is deleted when
  // another rule still in the bin covers it; of two identical rules the
  // earlier one is deleted (the scan meets it first).
  std::size_t cand = 0;
  while (cand < bin.size()) {
    bool deleted = false;
    for (std::size_t other = 0; other < bin.size(); ++other) {
      if (other != cand && covers(bin[other], bin[cand])) {
        bin.erase(bin.begin() + static_cast<std::ptrdiff_t>(cand));
        deleted = true;
        break;
      }
    }
    if (!deleted) {
      ++cand;
    }
  }
}

tech::TypeMask touching_illegal_outline(const tech::TypeMask& plane_types, const tech::TypeMask& set_a,
                                        const tech::TypeMask& set_b, bool magic_compat) noexcept {
  return plane_types & (magic_compat ? set_b : set_a);
}

void scale_up(PlowRule& rule, std::int32_t factor) noexcept {
  if (rule.dist <= 0) {
    return;
  }
  if (rule.mod != 0) {
    --rule.dist;
  }
  // pr_dist *= scalefactor; pr_dist += (short) pr_mod. The product is
  // clamped to the int range (always-fixed class: no signed overflow).
  rule.dist = clamp32(std::int64_t{rule.dist} * factor + rule.mod);
  rule.mod = 0;
}

void scale_down(PlowRule& rule, std::int32_t factor) noexcept {
  if (rule.dist <= 0 || factor <= 0) {
    return;
  }
  const std::int32_t dist = rule.dist;
  rule.dist /= factor;
  // pr_mod is an unsigned char: a remainder that wraps to 0 loses the
  // ceiling, as in Magic.
  rule.mod = static_cast<std::uint8_t>(dist % factor);
  if (rule.mod != 0) {
    ++rule.dist;
  }
}

// --- *plow techshow -----------------------------------------------------------

namespace {

struct FlagWord {
  std::uint8_t flag;
  std::string_view word;
};

constexpr std::array<FlagWord, 5> kFlagWords = {{
    {rule_flags::kWidth, " Width"},
    {rule_flags::kPenumbraOnly, " PenumbraOnly"},
    {rule_flags::kEdge, " Edge"},
    {rule_flags::kEdge4way, " Edge4way"},
    {rule_flags::kEdgeBack, " EdgeBack"},
}};

std::string plane_long_name(const tech::Technology& technology, tech::PlaneId plane) {
  return plane < technology.plane_count() ? std::string{technology.plane_name(plane)} : std::string{"(null)"};
}

void print_rule(const PlowRule& rule, const tech::Technology& technology, std::string& out) {
  out += "\tDISTANCE=" + std::to_string(rule.dist) + ", PLANE=" + plane_long_name(technology, rule.plane) + ", FLAGS=";
  for (const FlagWord& f : kFlagWords) {
    if (rule.has(f.flag)) {
      out += f.word;
    }
  }
  out += "\n\tLTYPES = " + drc::mask_to_print(technology, rule.ltypes) + "\n";
  out += "\tOKTYPES = " + drc::mask_to_print(technology, rule.oktypes) + "\n";
  out += "\t-------------------------------\n";
}

template <typename Bin>
void print_table(const PlowRuleTables& tables, const tech::Technology& technology, std::string_view header, Bin bin,
                 std::string& out) {
  out += "\n\n------------ " + std::string{header} + " ------------\n";
  const std::size_t n = std::min(tables.type_count(), technology.type_count());
  for (std::size_t i = 0; i < n; ++i) {
    for (std::size_t j = 0; j < n; ++j) {
      const std::vector<PlowRule>& rules = bin(static_cast<tech::TileType>(i), static_cast<tech::TileType>(j));
      if (rules.empty()) {
        continue;
      }
      out += "\n" + std::string{technology.type_name(static_cast<tech::TileType>(i))} + " -- " +
             std::string{technology.type_name(static_cast<tech::TileType>(j))} + ":\n";
      for (const PlowRule& rule : rules) {
        print_rule(rule, technology, out);
      }
    }
  }
}

}  // namespace

std::string techshow_text(const PlowRuleTables& tables, const tech::Technology& technology) {
  std::string out;
  print_table(
      tables, technology, "Width Rules",
      [&](tech::TileType l, tech::TileType r) -> const std::vector<PlowRule>& { return tables.width(l, r); }, out);
  print_table(
      tables, technology, "Spacing Rules",
      [&](tech::TileType l, tech::TileType r) -> const std::vector<PlowRule>& { return tables.spacing(l, r); }, out);
  return out;
}

}  // namespace hefesto::plow
