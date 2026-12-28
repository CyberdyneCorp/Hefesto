// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// EM rule files (capability reliability-em-rules; openspec/changes/
// m10-reliability design D4, D5): the file model, reading and validation
// ("Rule file validation"), type resolution against the technology,
// limit lookup ("Limit lookup"), temperature interpolation ("Temperature
// dependence"), the resistor-terminal parent rule ("Resistor-terminal and
// fill types", Q-RELIABILITY-4, Q-RELIABILITY-30) and source precedence
// ("Rule source precedence"). Pure: no session, no files beyond the text
// it is handed (design "Area contracts").
//
// Owner: RULES.

#pragma once

#include <cstddef>
#include <limits>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <vector>

#include "hefesto/diag/outcome.hpp"
#include "hefesto/diag/sink.hpp"
#include "hefesto/reliability/common.hpp"
#include "hefesto/tech/types.hpp"

namespace hefesto::tech {
class Technology;
}

namespace hefesto::reliability {

enum class Kind : std::uint8_t { wire, via, contact };
enum class Metric : std::uint8_t { avg, absavg, rms, peak, peakdir };
enum class Direction : std::uint8_t { uni, bi, any };
enum class LimitType : std::uint8_t { per_width, per_area, per_cut, absolute };
enum class RuleStatus : std::uint8_t { published, user, unavailable };

[[nodiscard]] std::string_view to_string(Kind kind) noexcept;
[[nodiscard]] std::string_view to_string(Metric metric) noexcept;
[[nodiscard]] std::string_view to_string(Direction direction) noexcept;
[[nodiscard]] std::string_view to_string(LimitType type) noexcept;
[[nodiscard]] std::string_view to_string(RuleStatus status) noexcept;

/// One tabulated point (°C, value in the unit of the limit type).
struct TempPoint {
  double t_c = 0.0;
  double value = 0.0;
};

/// A wire rule's width range in µm. A missing `minInclusive` is true; a
/// missing `maxInclusive` is true when `max` is given (Q-RELIABILITY-31).
struct WidthRange {
  double min = 0.0;
  bool min_inclusive = true;
  double max = std::numeric_limits<double>::infinity();
  bool max_inclusive = true;

  [[nodiscard]] bool contains(double w) const noexcept;
};

struct Rule {
  std::string id;
  std::vector<std::string> types;  // as written in the file
  Kind kind = Kind::wire;
  Metric metric = Metric::avg;
  Direction direction = Direction::any;
  LimitType limit_type = LimitType::absolute;
  std::vector<TempPoint> values;
  WidthRange width;
  double width_adjust = 0.0;
  std::optional<double> thickness;
  std::string note;
};

struct RuleSource {
  std::string document;
  std::string revision;
  std::string section;
  std::string url;
  std::string commit;
};

struct RuleBasis {
  std::optional<double> lifetime_hours;
  std::optional<double> failure_fraction;
  std::optional<double> temperature_c;
};

/// The content of an `em-rules.json` file.
struct RuleFile {
  int schema = 1;
  std::string pdk;
  RuleStatus status = RuleStatus::published;
  RuleSource source;
  RuleBasis basis;
  std::vector<Rule> rules;
};

/// Reads and validates the structure of a rule file: REL-LIMIT-001 (size,
/// rule count), REL-EMR-001 (JSON, schema), -002 (keys, types, enums;
/// unknown members are refused), -003 (values), -004 (tC order), -005
/// (perArea thickness), -007 (unavailable with rules). The checks that
/// need the technology are in resolve_rules(). `name` labels diagnostics.
[[nodiscard]] diag::Outcome<RuleFile> parse_rule_file(std::string_view text, std::string_view name,
                                                      const Limits& limits = {});

/// A rule after type resolution: its canonical types (tile types).
struct ResolvedRule {
  std::size_t index = 0;  // into RuleFile::rules
  std::vector<tech::TileType> types;
};

/// The query of "Limit lookup".
struct LimitQuery {
  tech::TileType type = 0;
  Kind kind = Kind::wire;
  std::optional<double> width_um;  // wires
  Metric metric = Metric::avg;
  Direction direction = Direction::uni;  // `any` is looked up as `uni`
  /// nullopt: the default analysis temperature (basis.temperatureC, else
  /// the rule's last tabulated point).
  std::optional<double> temp_c;
};

/// Why a lookup gave no limit (the item is `unchecked`).
enum class Unchecked : std::uint8_t { no_rules, no_rule, above_table, width_adjust };

/// The outcome of a lookup: a limit in mA (per cut for perCut rules), or
/// the reason the item is unchecked.
struct LimitResult {
  std::optional<double> limit_ma;
  std::string rule_id;
  LimitType type = LimitType::absolute;
  std::optional<Unchecked> unchecked;
};

/// Where the effective rule file came from ("Rule source precedence").
enum class RuleOrigin : std::uint8_t { project, selected_adapter, pdk_store, other_adapter, none };

/// A validated rule file resolved against one technology.
class RuleSet {
 public:
  RuleSet() = default;

  [[nodiscard]] const RuleFile& file() const noexcept { return file_; }
  [[nodiscard]] RuleOrigin origin() const noexcept { return origin_; }
  [[nodiscard]] const std::string& source_path() const noexcept { return source_path_; }
  [[nodiscard]] bool has_rules() const noexcept { return !resolved_.empty(); }
  [[nodiscard]] const std::vector<ResolvedRule>& resolved() const noexcept { return resolved_; }

  /// "Limit lookup" steps 1-6 with "Temperature dependence". Emits
  /// REL-EMR-010 once per rule for the life of the set and REL-EMR-011 per
  /// call. A resistor-terminal type with no rules of its own uses its
  /// parent metal's rules (Q-RELIABILITY-30).
  [[nodiscard]] LimitResult lookup(const LimitQuery& query, diag::DiagnosticSink& sink) const;

  /// The default analysis temperature: basis.temperatureC, or nullopt (each
  /// rule's last point then applies).
  [[nodiscard]] std::optional<double> default_temperature() const noexcept { return file_.basis.temperature_c; }

 private:
  friend diag::Outcome<RuleSet> resolve_rules(RuleFile file, const tech::Technology& technology,
                                              diag::DiagnosticSink& sink);
  friend RuleSet with_origin(RuleSet set, RuleOrigin origin, std::string path);

  [[nodiscard]] std::vector<const Rule*> candidates(tech::TileType type, const LimitQuery& query) const;
  [[nodiscard]] tech::TileType rule_type(tech::TileType type) const;

  RuleFile file_;
  std::vector<ResolvedRule> resolved_;
  std::map<tech::TileType, std::vector<std::size_t>> by_type_;  // canonical type -> rule indices, file order
  std::map<tech::TileType, tech::TileType> parents_;  // resistor-terminal type -> parent metal
  RuleOrigin origin_ = RuleOrigin::none;
  std::string source_path_;
  mutable std::set<std::size_t> warned_above_;
};

/// Resolves every rule's types against `technology`: an unknown name gives
/// warning REL-EMR-008 and only that entry is dropped; aliases expand to
/// their canonical types. Then REL-EMR-006 (overlapping width ranges, both
/// ids) and REL-EMR-009 (a type in a via and a contact rule) reject the
/// file. Computes the resistor-terminal parents (Q-RELIABILITY-30).
[[nodiscard]] diag::Outcome<RuleSet> resolve_rules(RuleFile file, const tech::Technology& technology,
                                                   diag::DiagnosticSink& sink);

/// The set with its origin and source path recorded (for reports).
[[nodiscard]] RuleSet with_origin(RuleSet set, RuleOrigin origin, std::string path);

/// L(T) of "Temperature dependence"; nullopt above the last point.
[[nodiscard]] std::optional<double> limit_at(const std::vector<TempPoint>& points, double temp_c) noexcept;

/// One candidate rule file of "Rule source precedence": its text, where it
/// came from, and (adapters) the plugin id.
struct RuleCandidate {
  RuleOrigin origin = RuleOrigin::none;
  std::string path;
  std::string text;
  std::string plugin_id;
};

/// The inputs of "Rule source precedence".
struct RuleSources {
  std::optional<RuleCandidate> project;
  std::optional<RuleCandidate> selected_adapter;
  std::optional<RuleCandidate> pdk_store;
  std::vector<RuleCandidate> other_adapters;
};

/// The effective rule set: the first source that applies, in the order of
/// "Rule source precedence" (a PDK-store file with status `unavailable`
/// does not apply; other adapters by plugin id in code-point order). A
/// candidate that fails validation is an error. With none, an empty set
/// with origin `none` and warning REL-EMR-020 naming `pdk`.
[[nodiscard]] diag::Outcome<RuleSet> select_rules(const RuleSources& sources, std::string_view pdk,
                                                  const tech::Technology& technology, diag::DiagnosticSink& sink,
                                                  const Limits& limits = {});

/// `emrules show`: one line per rule, in file order ("Rule file authoring
/// and inspection"), numbers in the shortest form that round-trips.
[[nodiscard]] std::vector<std::string> show_lines(const RuleFile& file);

/// The bundled rule file of a PDK variant (assets/reliability/<pdk>/
/// em-rules.json, embedded at build time), or nullopt.
[[nodiscard]] std::optional<std::string_view> bundled_rule_file(std::string_view pdk) noexcept;
/// The PDK variants with a bundled rule file, in code-point order.
[[nodiscard]] std::vector<std::string_view> bundled_rule_pdks();

}  // namespace hefesto::reliability
