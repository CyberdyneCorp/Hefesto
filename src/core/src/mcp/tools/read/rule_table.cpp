// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The compiled rule table of Q-AGENT-2 (see rule_table.hpp). The width,
// spacing and enclosure rows use the selection of Magic's
// DRCGetDefaultLayerWidth, DRCGetDefaultLayerSpacing and
// DRCGetDefaultLayerSurround (drc/DRCtech.c; Hefesto's drc/rules/query.cpp),
// keeping the why index of the rule they select.
//
// Owner: TOOLS round 1 (openspec/changes/m11-agent-mcp-server design D9).

#include "hefesto/mcp/tools/read/rule_table.hpp"

#include <algorithm>
#include <array>
#include <set>
#include <tuple>

#include "hefesto/drc/types.hpp"
#include "hefesto/tech/technology.hpp"

namespace hefesto::mcp::read {

namespace {

__extension__ typedef __int128 Wide;  // NOLINT(modernize-use-using): __extension__ needs the typedef form

namespace flags = drc::flags;
using tech::TileType;

/// Names of the user types of `mask` whose home plane is `plane`, joined by
/// commas in type order.
std::string names_on_plane(const tech::Technology& technology, const tech::TypeMask& mask, tech::PlaneId plane) {
  std::string out;
  const auto end = static_cast<TileType>(technology.user_type_end());
  for (TileType t = tech::kFirstUserType; t < end; ++t) {
    if (!mask.test(t) || technology.home_plane(t) != plane) {
      continue;
    }
    if (!out.empty()) {
      out += ',';
    }
    out += technology.type_name(t);
  }
  return out;
}

class Collector {
 public:
  Collector(const drc::RuleSet& rules, const tech::Technology& technology) : rules_(rules), technology_(technology) {}

  void layer(TileType t) {
    width(t);
    spacing(t);
    enclosure(t);
    area(t);
  }

  void others(TileType a, TileType b) {
    const auto list = rules_.rules(a, b);
    for (std::size_t k = 0; k < list.size(); ++k) {
      const drc::Rule& rule = list[k];
      if (rule.has(flags::kTrigger) && k + 1 < list.size()) {
        add("conditional", a != tech::kSpace ? a : b, list[k + 1], other_of(list[k + 1]));
        ++k;
        continue;
      }
      const std::string_view kind = special_kind(rule);
      if (!kind.empty()) {
        add(kind, a != tech::kSpace ? a : b, rule, {});
      }
    }
  }

  std::vector<RuleRow> take() {
    std::vector<RuleRow> out(rows_.begin(), rows_.end());
    return out;
  }

 private:
  struct Less {
    bool operator()(const RuleRow& x, const RuleRow& y) const {
      return std::tie(x.layer, x.kind, x.other, x.value_iu, x.why) <
             std::tie(y.layer, y.kind, y.other, y.value_iu, y.why);
    }
  };

  static std::string_view special_kind(const drc::Rule& rule) {
    if (rule.has(flags::kMaxWidth)) {
      return "maxwidth";
    }
    if (rule.has(flags::kRectSize)) {
      return "rect_only";
    }
    if (rule.has(flags::kAngles90) || rule.has(flags::kAngles45)) {
      return "angles";
    }
    if (rule.has(flags::kOffGrid)) {
      return "offgrid";
    }
    return {};
  }

  [[nodiscard]] std::string other_of(const drc::Rule& rule) const {
    return names_on_plane(technology_, ~rule.ok, rule.check_plane);
  }

  void add(std::string_view kind, TileType layer, const drc::Rule& rule, std::string other) {
    RuleRow row;
    row.kind = std::string{kind};
    row.layer = std::string{technology_.type_name(layer)};
    row.other = std::move(other);
    row.value_iu = rule.has(flags::kArea) ? rule.cdist : rule.dist;
    row.why = std::string{rules_.why().text(rule.why)};
    rows_.insert(std::move(row));
  }

  void width(TileType t) {
    const auto list = rules_.rules(tech::kSpace, t);
    const drc::Rule* found = nullptr;
    for (std::size_t k = 0; k < list.size(); ++k) {
      const drc::Rule& rule = list[k];
      if (rule.has(flags::kTrigger)) {
        ++k;
        continue;
      }
      if (rule.has(flags::kArea) || (rule.flags & (flags::kReverse | flags::kMaxWidth | flags::kSplitTile)) != 0) {
        continue;
      }
      if (rule.ok.test(t) && rule.ok == rule.corner && technology_.home_plane(t) == rule.check_plane &&
          rule.dist == rule.cdist) {
        found = &rule;
      }
    }
    if (found != nullptr) {
      add("width", t, *found, {});
    }
  }

  // Spacing (ok holds space: the excluded types are the other layers) and
  // enclosure (ok lacks space: the types of ok surround the layer) rules of
  // the edges from `t` to space.
  void spacing(TileType t) {
    const auto list = rules_.rules(t, tech::kSpace);
    for (std::size_t k = 0; k < list.size(); ++k) {
      const drc::Rule& rule = list[k];
      if (rule.has(flags::kTrigger)) {
        ++k;
        continue;
      }
      if (rule.has(flags::kArea) || rule.reverse() || rule.nonstandard() || rule.dist != rule.cdist ||
          !rule.ok.test(tech::kSpace)) {
        continue;
      }
      std::string other = other_of(rule);
      if (!other.empty()) {
        add("spacing", t, rule, std::move(other));
      }
    }
  }

  void enclosure(TileType t) {
    for (const drc::Rule& rule : rules_.rules(t, tech::kSpace)) {
      if (rule.reverse() || rule.nonstandard() || rule.has(flags::kTrigger) || rule.ok.test(tech::kSpace) ||
          rule.dist != rule.cdist) {
        continue;
      }
      std::string other = names_on_plane(technology_, rule.ok, rule.check_plane);
      if (!other.empty()) {
        add("enclosure", t, rule, std::move(other));
      }
    }
  }

  void area(TileType t) {
    for (const auto list : {rules_.rules(tech::kSpace, t), rules_.rules(t, tech::kSpace)}) {
      for (const drc::Rule& rule : list) {
        if (rule.has(flags::kArea)) {
          add("area", t, rule, {});
        }
      }
    }
  }

  const drc::RuleSet& rules_;
  const tech::Technology& technology_;
  std::set<RuleRow, Less> rows_;
};

int kind_rank(std::string_view kind) {
  static constexpr std::array<std::string_view, 4> kMain = {"width", "spacing", "enclosure", "area"};
  const auto* it = std::find(kMain.begin(), kMain.end(), kind);
  return static_cast<int>(it - kMain.begin());
}

/// The decimal text of n / 10^digits (n may be negative).
std::string decimal_text(Wide n, int digits) {
  const bool negative = n < 0;
  if (negative) {
    n = -n;
  }
  std::string text;
  while (n > 0 || static_cast<int>(text.size()) <= digits) {
    text.insert(text.begin(), static_cast<char>('0' + static_cast<int>(n % 10)));
    n /= 10;
  }
  if (digits > 0) {
    text.insert(text.end() - digits, '.');
    while (text.back() == '0') {
      text.pop_back();
    }
    if (text.back() == '.') {
      text.pop_back();
    }
  }
  return negative ? "-" + text : text;
}

Wide wide_gcd(Wide a, Wide b) {
  while (b != 0) {
    const Wide r = a % b;
    a = b;
    b = r;
  }
  return a == 0 ? 1 : a;
}

/// The number of decimal digits of 1/d when d has no prime factor but 2
/// and 5, else nullopt.
std::optional<int> terminating_digits(Wide d) {
  int twos = 0;
  int fives = 0;
  while (d % 2 == 0) {
    d /= 2;
    ++twos;
  }
  while (d % 5 == 0) {
    d /= 5;
    ++fives;
  }
  if (d != 1) {
    return std::nullopt;
  }
  return std::max(twos, fives);
}

}  // namespace

RuleTable compile_rule_table(const drc::RuleSet& rules, const tech::Technology& technology,
                             std::span<const tech::TileType> layers) {
  Collector collector{rules, technology};
  const auto end = static_cast<TileType>(std::min(technology.user_type_end(), rules.type_count()));
  const auto wanted = [&](TileType t) { return layers.empty() || std::ranges::find(layers, t) != layers.end(); };
  for (TileType t = tech::kFirstUserType; t < end; ++t) {
    if (!wanted(t)) {
      continue;
    }
    collector.layer(t);
    collector.others(tech::kSpace, t);
    collector.others(t, tech::kSpace);
  }
  RuleTable table;
  table.style = rules.style_name();
  table.rows = collector.take();
  std::stable_sort(table.rows.begin(), table.rows.end(), [](const RuleRow& x, const RuleRow& y) {
    return kind_rank(x.kind) < kind_rank(y.kind);
  });
  return table;
}

std::optional<std::string> exact_microns(std::int64_t value, const cmd::CoordinateUnits& units, bool area) {
  if (!units.cif_scale) {
    return std::nullopt;
  }
  const auto [s, e] = *units.cif_scale;
  if (s <= 0 || e <= 0) {
    return std::nullopt;
  }
  // µm per internal unit = 10 s / (1000 e) = s / (100 e).
  Wide num = static_cast<Wide>(value) * s;
  Wide den = static_cast<Wide>(100) * e;
  if (area) {
    num *= s;
    den *= static_cast<Wide>(100) * e;
  }
  const Wide g = wide_gcd(num < 0 ? -num : num, den);
  const Wide reduced_num = num / g;
  const Wide reduced_den = den / g;
  const auto digits = terminating_digits(reduced_den);
  if (!digits) {
    return std::nullopt;
  }
  Wide scale = 1;
  for (int i = 0; i < *digits; ++i) {
    scale *= 10;
  }
  return decimal_text(reduced_num * (scale / reduced_den), *digits);
}

std::string rule_table_tsv(const RuleTable& table, const cmd::CoordinateUnits& units) {
  std::string out = "kind\tlayer\tother\tvalue_um\twhy\n";
  for (const RuleRow& row : table.rows) {
    const bool area = row.kind == "area";
    const auto um = exact_microns(row.value_iu, units, area);
    out += row.kind + '\t' + row.layer + '\t' + row.other + '\t' +
           (um ? *um : std::to_string(row.value_iu) + (area ? "i^2" : "i")) + '\t' + row.why + '\n';
  }
  return out;
}

}  // namespace hefesto::mcp::read
