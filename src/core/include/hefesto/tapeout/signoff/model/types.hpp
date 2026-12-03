// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The sign-off run model (capability tapeout-signoff-checklist "Checklist
// model", "Sign-off input identity and freshness"; openspec/changes/
// m13-tapeout-signoff/design.md D4 and "Area contracts" MODEL): item
// results, severities, categories, messages, markers, fingerprints, the run
// key and the run result. Plain data, no behaviour beyond the name tables.
//
// Contract: published in round 1 for the other sign-off workstreams
// (STRUCT, LAYERS, ENGINE, KLAYOUT, PROVIDERS, PINS, WAIVE, CMD, SHELL)
// and the shuttle change's SignoffPort adapter. After the round-1 push it
// changes only additively.
//
// Owner: MODEL.

#pragma once

#include <chrono>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace hefesto::tapeout::signoff {

/// An item's result. JSON and report names: pass, fail, warning, waived,
/// not-applicable, not-run, external (to_string / parse_result).
enum class Result : std::uint8_t { pass, fail, warning, waived, not_applicable, not_run, external };

/// The severity of an item on failure.
enum class Severity : std::uint8_t { blocking, warning };

/// The spec's item categories.
enum class Category : std::uint8_t { structure, geometry, drc, electrical, manufacturing, package };

[[nodiscard]] std::string_view to_string(Result result) noexcept;
[[nodiscard]] std::string_view to_string(Severity severity) noexcept;
[[nodiscard]] std::string_view to_string(Category category) noexcept;
[[nodiscard]] std::optional<Result> parse_result(std::string_view name) noexcept;
[[nodiscard]] std::optional<Severity> parse_severity(std::string_view name) noexcept;
[[nodiscard]] std::optional<Category> parse_category(std::string_view name) noexcept;

/// A point in integer database units of the checked file's top cell.
struct Point {
  std::int64_t x = 0;
  std::int64_t y = 0;
  friend bool operator==(const Point&, const Point&) = default;
  friend auto operator<=>(const Point&, const Point&) = default;
};

/// A GDS (layer, datatype) or (layer, texttype) pair.
struct LayerPair {
  std::int32_t layer = 0;
  std::int32_t datatype = 0;
  friend bool operator==(const LayerPair&, const LayerPair&) = default;
  friend auto operator<=>(const LayerPair&, const LayerPair&) = default;
};

/// The shape of a marker: `box` (two points, lower-left and upper-right),
/// `polygon` (closed, first point not repeated), `edge` (two points),
/// `edge_pair` (four points), `path` (points and `width`), `text` (one
/// point and `text`), `point` (one point, a structural offender's
/// coordinates).
enum class GeometryKind : std::uint8_t { box, polygon, edge, edge_pair, path, text, point };

struct Geometry {
  GeometryKind kind = GeometryKind::point;
  std::vector<Point> points;
  std::int64_t width = 0;  // path only
  std::string text;        // text only
  friend bool operator==(const Geometry&, const Geometry&) = default;
};

/// Where a message points: a cell and a position in database units.
struct MessageLocation {
  std::string cell;
  Point at;
  friend bool operator==(const MessageLocation&, const MessageLocation&) = default;
};

/// One message of an item: a TAPEOUT-SIGNOFF-NNN code (or another area's
/// code when an engine reports it) and the spec's text.
struct Message {
  std::string code;
  std::string text;
  std::optional<MessageLocation> location;
  friend bool operator==(const Message&, const Message&) = default;
};

/// One violation, offender or imported report item.
struct Marker {
  std::string rule;  // rule name, `.lyrdb` category path, or the item's offender kind
  std::string cell;
  std::optional<LayerPair> layer;
  Geometry geometry;
  friend bool operator==(const Marker&, const Marker&) = default;
};

/// An item's input fingerprint (Q-TAPEOUT-54): (name, value) pairs sorted by
/// name, unique names. Names in use: `file:<role>` (SHA-256 of an extra
/// file: `file:netlist`, `file:lef`, `file:verilog`, `file:pin_template`,
/// `file:deck`), `deck` (deck path), `rd:<name>` (a `-rd` variable),
/// `klayout` (the `klayout -v` text).
struct Fingerprint {
  std::vector<std::pair<std::string, std::string>> entries;

  /// Sets `name` to `value`, keeping the entries sorted and unique.
  void set(std::string name, std::string value);
  /// The value of `name`, or nullopt.
  [[nodiscard]] std::optional<std::string_view> get(std::string_view name) const noexcept;

  friend bool operator==(const Fingerprint&, const Fingerprint&) = default;
};

/// The non-deterministic part of an item (results.json `timing`).
struct ItemTiming {
  std::chrono::nanoseconds duration{0};
  friend bool operator==(const ItemTiming&, const ItemTiming&) = default;
};

/// The result of one item.
struct ItemResult {
  std::string id;            // stable id (`top-cell`, `klayout:<deck-id>`, ...)
  std::string title;
  Category category = Category::structure;
  Severity severity = Severity::blocking;
  std::string program_name;  // the program check it mirrors, empty if none
  bool waivable = true;
  Result result = Result::not_run;
  std::vector<Message> messages;
  std::vector<Marker> markers;        // at most the listed-offender cap
  std::uint64_t unlisted_markers = 0; // offenders past the cap, counted only
  std::vector<std::string> evidence;  // paths relative to the run folder
  Fingerprint fingerprint;
  ItemTiming timing;
  friend bool operator==(const ItemResult&, const ItemResult&) = default;
};

/// The PDK pin of a run.
struct PdkPin {
  std::string family;        // sky130, gf180mcu, ihp-sg13g2
  std::string variant;       // sky130A, gf180mcuD, ...
  std::string version_hash;  // the pinned open_pdks / PDK commit
  friend bool operator==(const PdkPin&, const PdkPin&) = default;
};

/// The profile identity of a run.
struct ProfileRef {
  std::string id;
  std::uint32_t version = 0;
  friend bool operator==(const ProfileRef&, const ProfileRef&) = default;
};

/// The run key (Q-TAPEOUT-53, -54): a change to any part stales every item.
struct RunKey {
  std::string input_sha256;                        // the file bytes as submitted
  std::optional<std::string> decompressed_sha256;  // `.gds.gz` only
  PdkPin pdk;
  ProfileRef profile;
  friend bool operator==(const RunKey&, const RunKey&) = default;
};

/// `running` while items are evaluated; `complete` when every item ran;
/// `incomplete` when cancelled or interrupted (never the current run).
enum class RunState : std::uint8_t { running, complete, incomplete };

[[nodiscard]] std::string_view to_string(RunState state) noexcept;
[[nodiscard]] std::optional<RunState> parse_run_state(std::string_view name) noexcept;

/// The non-deterministic part of a run (results.json `timing`).
struct RunTiming {
  std::string started_utc;   // yyyy-mm-ddThh:mm:ssZ
  std::string finished_utc;  // empty while running
  std::chrono::nanoseconds duration{0};
  std::string host;
  friend bool operator==(const RunTiming&, const RunTiming&) = default;
};

/// One run.
struct RunResult {
  std::string run_id;
  RunKey key;
  std::string input_name;  // file name of the checked input (no directory)
  std::uint64_t input_size = 0;
  std::string top;         // the top cell found, empty if none
  std::string hefesto_version;
  RunState state = RunState::running;
  std::string incomplete_reason;  // set when state == incomplete
  std::vector<ItemResult> items;  // in run order
  RunTiming timing;
  friend bool operator==(const RunResult&, const RunResult&) = default;
};

}  // namespace hefesto::tapeout::signoff
