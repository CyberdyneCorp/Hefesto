// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// panel::Tree: a plugin panel as a validated, immutable declarative tree
// (capability plugin-api, Requirements "Panels and views", "Plugin input
// limits"; openspec/changes/m13-plugins design D18, D20; Q-PLUGIN-6: the
// fixed node set, no canvas node). The plugin writes it as an hf_value
// property-list tree, [head key value ...]:
//
//   panel        ["panel" "id" S "title" S "variables" [[NAME VALUE] ...] "root" NODE]
//   column, row  [KIND "id" S "spacing" INT "children" [NODE ...]]
//   label        ["label" "id" S "text" S]
//   button       ["button" "id" S "title" S "command" S]      (id required)
//   text-field   ["text-field" "id" S "label" S "var" NAME]   (a string variable)
//   number-field ["number-field" "id" S "label" S "var" NAME] (an int or double variable)
//   toggle       ["toggle" "id" S "label" S "var" NAME]       (a bool variable)
//   choice       ["choice" "id" S "label" S "var" NAME "values" [S ...]]
//   table        ["table" "id" S "columns" [S ...] "rows" [[CELL ...] ...]
//                 "probes" [[] | ["net" S] | ["area" CELLNAME X0 Y0 X1 Y1] ...]]
//   image        ["image" "id" S "width" INT "height" INT "rgba" BYTES]
//                | ["image" "id" S "png" BYTES]
//   plot         ["plot" "id" S "x-label" S "x-unit" S "y-label" S "y-unit" S
//                 "series" [["series" "name" S "x" [NUM ...] "y" [NUM ...]] ...]]
//
// Keys other than those listed, a key given twice, or a missing required key
// are refused. A variable's type is the kind of its initial VALUE (INT,
// DOUBLE, STRING, BOOL); names are [a-z][a-z0-9_]{0,47}. A button's command
// may use `$name` for a declared variable; the host substitutes the current
// value as one Tcl word when the button is pressed. Node ids are unique in
// a tree. Table CELLs are INT, DOUBLE, STRING or BOOL; `probes`, when
// given, has one entry per row (the cross-probe target of the row: none, a
// net, or a cell plus an area in internal units). BYTES is a STRING read as
// raw bytes (Q-PLUGIN-61). PNG images are checked by their IHDR header and
// kept as bytes: the core has no PNG decoder (the display export code only
// encodes), so the desktop host decodes them.
//
// Every cap is identical with magic-compat ON and OFF. Malformed trees are
// PLUGIN-PANEL-001 (HF_E_INVALID_ARG), trees past a cap PLUGIN-PANEL-002
// (HF_E_LIMIT).
//
// Owner: PANEL (openspec/changes/m13-plugins design D3).

#pragma once

#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <variant>
#include <vector>

#include "hefesto/diag/outcome.hpp"
#include "hefesto/plugin.h"

namespace hefesto::plugin::panel {

// Design D20 (Q-PLUGIN-16): per tree.
inline constexpr std::size_t kMaxNodes = 10'000;
inline constexpr std::size_t kMaxDepth = 32;
inline constexpr std::size_t kMaxTableCells = 100'000;
inline constexpr std::int64_t kMaxImageSide = 4096;
inline constexpr std::size_t kMaxPngBytes = std::size_t{16} * 1024 * 1024;
inline constexpr std::size_t kMaxPlotSeries = 16;
inline constexpr std::size_t kMaxPlotPoints = 1'000'000;  // per series
// "Plugin input limits": panels per plugin.
inline constexpr std::uint32_t kMaxPanelsPerPlugin = 64;
// Q-PLUGIN-60 (input caps, pre-approved with the recommended value).
inline constexpr std::size_t kMaxVariables = 1024;
inline constexpr std::size_t kMaxTableColumns = 256;
inline constexpr std::size_t kMaxChoiceValues = 256;
inline constexpr std::size_t kMaxChoiceValueBytes = 64;
inline constexpr std::size_t kMaxTreePlotPoints = std::size_t{16} * kMaxPlotPoints;
inline constexpr std::size_t kMaxTreeImageBytes = std::size_t{64} * 1024 * 1024;
inline constexpr std::int64_t kMaxSpacing = 4096;

/// The node set of "Panels and views" (Q-PLUGIN-6 (a)).
enum class NodeKind : std::uint8_t {
  column,
  row,
  label,
  button,
  text_field,
  number_field,
  toggle,
  choice,
  table,
  image,
  plot,
};
inline constexpr std::size_t kNodeKindCount = 11;

/// The head a plugin writes ("text-field").
[[nodiscard]] std::string_view node_kind_id(NodeKind kind) noexcept;
[[nodiscard]] std::optional<NodeKind> parse_node_kind(std::string_view id) noexcept;

/// A variable value or a table cell: INT, DOUBLE, STRING or BOOL.
using Scalar = std::variant<std::int64_t, double, std::string, bool>;

/// The value as one Tcl word (the form substituted into a button command).
[[nodiscard]] std::string scalar_word(const Scalar& value);

struct Variable {
  std::string name;
  Scalar initial;
};

/// A table row's cross-probe target.
struct Probe {
  enum class Kind : std::uint8_t { none, net, area };
  Kind kind = Kind::none;
  std::string name;  // the net, or the cell of an area
  std::int64_t x0 = 0;
  std::int64_t y0 = 0;
  std::int64_t x1 = 0;
  std::int64_t y1 = 0;
};

struct Table {
  std::vector<std::string> columns;
  std::vector<std::vector<Scalar>> rows;
  std::vector<Probe> probes;  // empty, or one per row
};

struct Image {
  enum class Format : std::uint8_t { rgba, png };
  Format format = Format::rgba;
  std::int64_t width = 0;
  std::int64_t height = 0;
  std::string data;  // width * height * 4 bytes, top row first; or the PNG file
};

struct Series {
  std::string name;
  std::vector<double> x;
  std::vector<double> y;
};

struct Plot {
  std::string x_label;
  std::string x_unit;
  std::string y_label;
  std::string y_unit;
  std::vector<Series> series;
};

struct Node {
  NodeKind kind = NodeKind::label;
  std::string id;                      // empty when not given (required for button)
  std::string text;                    // label text, button title, field label
  std::string command;                 // button
  std::string variable;                // text-field, number-field, toggle, choice
  std::int64_t spacing = 0;            // column, row
  std::vector<std::string> values;     // choice
  std::vector<std::size_t> children;   // column, row: indexes into Tree::nodes()
  std::shared_ptr<const Table> table;  // table
  std::shared_ptr<const Image> image;  // image
  std::shared_ptr<const Plot> plot;    // plot
};

/// A validated panel. Nodes are stored in pre-order; nodes()[0] is the root.
class Tree {
 public:
  [[nodiscard]] const std::string& id() const noexcept { return id_; }
  [[nodiscard]] const std::string& title() const noexcept { return title_; }
  [[nodiscard]] std::span<const Node> nodes() const noexcept { return nodes_; }
  [[nodiscard]] const Node& root() const noexcept { return nodes_.front(); }
  [[nodiscard]] std::span<const Variable> variables() const noexcept { return variables_; }
  /// The node with `id`, nullptr when there is none (an empty id never matches).
  [[nodiscard]] const Node* find_node(std::string_view id) const noexcept;
  /// The index of variable `name` in variables(), nullopt when undeclared.
  [[nodiscard]] std::optional<std::size_t> find_variable(std::string_view name) const noexcept;
  /// Whether variable `index` may hold `value` (already coerced): every
  /// choice bound to it lists the value.
  [[nodiscard]] bool accepts(std::size_t index, const Scalar& value) const;
  /// `button`'s command with every `$name` replaced by scalar_word of
  /// `values[name's index]`; `values` has one entry per variable.
  [[nodiscard]] std::string expand_command(const Node& button, std::span<const Scalar> values) const;

 private:
  friend class TreeBuilder;
  std::string id_;
  std::string title_;
  std::vector<Node> nodes_;
  std::vector<Variable> variables_;
};

/// Whether `value` may be stored in a variable declared with `initial`: the
/// same kind, or an INT for a DOUBLE variable (converted).
[[nodiscard]] std::optional<Scalar> coerce(const Scalar& initial, const Scalar& value);

/// Reads and validates a panel tree written by a plugin (`value` borrows
/// the plugin's memory). PLUGIN-PANEL-001 or -002 on refusal.
[[nodiscard]] hefesto::diag::Outcome<Tree> read_tree(const hf_value* value);

/// Reads one scalar (variable value, table cell) from plugin memory: INT,
/// DOUBLE, STRING (at most `cap` bytes) or BOOL. PLUGIN-PANEL-001/-002.
[[nodiscard]] hefesto::diag::Outcome<Scalar> read_scalar(const hf_value* value, std::size_t cap);

}  // namespace hefesto::plugin::panel
