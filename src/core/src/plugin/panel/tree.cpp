// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// panel::Tree: reading and validating a plugin's panel tree (see
// hefesto/plugin/panel/tree.hpp for the layout and the caps).
// Owner: PANEL (openspec/changes/m13-plugins design D20).

#include "hefesto/plugin/panel/tree.hpp"

#include <algorithm>
#include <array>
#include <set>
#include <utility>

#include "hefesto/cmd/value.hpp"
#include "hefesto/mcp/tools/image/png.hpp"
#include "hefesto/plugin/abi/strings.hpp"
#include "hefesto/plugin/panel/codes.hpp"
#include "plugin/panel/value_reader.hpp"

namespace hefesto::plugin::panel {

namespace {

using detail::ListView;
using detail::number_of;
using detail::PropertyList;
using detail::read_value;
using detail::refuse_limit;
using detail::refuse_malformed;
using detail::text_of;

constexpr detail::RefusalCodes kCodes{codes::kMalformed, codes::kLimit};
constexpr std::size_t kText = abi::kMaxDescriptorString;     // ids, titles, names, cells
constexpr std::size_t kLongText = abi::kMaxHelpText;         // label text
constexpr std::size_t kCommand = abi::kMaxStringArgument;    // a button's command line
constexpr std::size_t kMaxStringValue = abi::kMaxStringArgument;  // a string variable
constexpr std::size_t kMaxVariableName = 48;
constexpr std::uint64_t kMaxHeadItems = 13;                  // head plus six pairs
constexpr std::size_t kMaxRgbaBytes = static_cast<std::size_t>(kMaxImageSide * kMaxImageSide * 4);

constexpr std::array<std::string_view, kNodeKindCount> kKindIds{
    "column", "row", "label", "button", "text-field", "number-field", "toggle", "choice", "table", "image", "plot"};

constexpr std::array<std::string_view, 4> kPanelKeys{"id", "title", "variables", "root"};
constexpr std::array<std::string_view, 3> kContainerKeys{"id", "spacing", "children"};
constexpr std::array<std::string_view, 2> kLabelKeys{"id", "text"};
constexpr std::array<std::string_view, 3> kButtonKeys{"id", "title", "command"};
constexpr std::array<std::string_view, 3> kFieldKeys{"id", "label", "var"};
constexpr std::array<std::string_view, 4> kChoiceKeys{"id", "label", "var", "values"};
constexpr std::array<std::string_view, 4> kTableKeys{"id", "columns", "rows", "probes"};
constexpr std::array<std::string_view, 5> kImageKeys{"id", "width", "height", "rgba", "png"};
constexpr std::array<std::string_view, 6> kPlotKeys{"id", "x-label", "x-unit", "y-label", "y-unit", "series"};
constexpr std::array<std::string_view, 3> kSeriesKeys{"name", "x", "y"};

std::span<const std::string_view> keys_of(NodeKind kind) noexcept {
  switch (kind) {
    case NodeKind::column:
    case NodeKind::row:
      return kContainerKeys;
    case NodeKind::label:
      return kLabelKeys;
    case NodeKind::button:
      return kButtonKeys;
    case NodeKind::text_field:
    case NodeKind::number_field:
    case NodeKind::toggle:
      return kFieldKeys;
    case NodeKind::choice:
      return kChoiceKeys;
    case NodeKind::table:
      return kTableKeys;
    case NodeKind::image:
      return kImageKeys;
    case NodeKind::plot:
      return kPlotKeys;
  }
  return {};
}

bool name_start(char c) noexcept {
  return c >= 'a' && c <= 'z';
}

bool name_char(char c) noexcept {
  return name_start(c) || (c >= '0' && c <= '9') || c == '_';
}

bool valid_variable_name(std::string_view name) noexcept {
  return !name.empty() && name.size() <= kMaxVariableName && name_start(name.front()) &&
         std::all_of(name.begin(), name.end(), name_char);
}

/// Calls `fn(begin, end)` for every `$name` reference in `command`, where
/// [begin, end) spans the `$` and the name.
template <class Fn>
void for_each_reference(std::string_view command, Fn&& fn) {
  for (std::size_t k = 0; k < command.size(); ++k) {
    if (command[k] != '$' || k + 1 >= command.size() || !name_start(command[k + 1])) {
      continue;
    }
    std::size_t end = k + 1;
    while (end < command.size() && name_char(command[end])) {
      ++end;
    }
    fn(k, end);
    k = end - 1;
  }
}

std::string optional_text(const PropertyList& props, std::string_view key, std::size_t cap) {
  const hf_value* v = props.find(key);
  return v == nullptr ? std::string{} : text_of(*v, props.key_name(key), cap);
}

Scalar scalar_of(const hf_value& value, std::string_view what, std::size_t cap) {
  switch (value.kind) {
    case HF_VALUE_INT:
      return Scalar{value.i};
    case HF_VALUE_DOUBLE:
      return Scalar{value.d};
    case HF_VALUE_BOOL:
      return Scalar{detail::bool_of(value, what)};
    case HF_VALUE_STRING:
      return Scalar{text_of(value, what, cap)};
    default:
      refuse_malformed(std::string{what} + " must be an int, double, string or bool");
  }
}

/// The node kind named by the head of `value` (before its keys are read).
NodeKind kind_of(const hf_value& value, std::string_view what) {
  const ListView items{value, what, UINT64_MAX};
  if (items.size() == 0 || items.size() > kMaxHeadItems) {
    refuse_malformed(std::string{what} + " must be [type key value ...] with known keys");
  }
  const std::string head = text_of(items[0], std::string{what} + " head", kText);
  const auto kind = parse_node_kind(head);
  if (!kind) {
    refuse_malformed(std::string{what} + " has the unknown node type `" + head + "` (Q-PLUGIN-6: fixed node set)");
  }
  return *kind;
}

Probe read_probe(const hf_value& raw, const std::string& what) {
  const ListView items{raw, what, 6};
  if (items.size() == 0) {
    return Probe{};
  }
  const std::string head = text_of(items[0], what + " head", kText);
  Probe probe;
  if (head == "net" && items.size() == 2) {
    probe.kind = Probe::Kind::net;
    probe.name = text_of(items[1], what + " net", kText);
    return probe;
  }
  if (head != "area" || items.size() != 6) {
    refuse_malformed(what + " must be [], [\"net\" NAME] or [\"area\" CELL X0 Y0 X1 Y1]");
  }
  probe.kind = Probe::Kind::area;
  probe.name = text_of(items[1], what + " cell", kText);
  probe.x0 = detail::int_of(items[2], what + " x0");
  probe.y0 = detail::int_of(items[3], what + " y0");
  probe.x1 = detail::int_of(items[4], what + " x1");
  probe.y1 = detail::int_of(items[5], what + " y1");
  if (probe.x0 > probe.x1 || probe.y0 > probe.y1) {
    refuse_malformed(what + " area has its corners swapped");
  }
  return probe;
}

std::vector<double> read_numbers(const hf_value& raw, const std::string& what, std::size_t cap) {
  const ListView items{raw, what, cap};
  std::vector<double> out;
  out.reserve(items.size());
  for (std::uint64_t k = 0; k < items.size(); ++k) {
    out.push_back(number_of(items[k], what));
  }
  return out;
}

}  // namespace

std::string_view node_kind_id(NodeKind kind) noexcept {
  return kKindIds.at(static_cast<std::size_t>(kind));
}

std::optional<NodeKind> parse_node_kind(std::string_view id) noexcept {
  const auto* it = std::find(kKindIds.begin(), kKindIds.end(), id);
  if (it == kKindIds.end()) {
    return std::nullopt;
  }
  return static_cast<NodeKind>(it - kKindIds.begin());
}

namespace {

// A string as one Tcl word (Q-PLUGIN-63). cmd::Value's list quoting does
// not treat vertical tab and form feed as separators, but Tcl's parser
// does: a word holding one is brace-quoted when it was left bare, and the
// characters are written as \v and \f when it was backslash-escaped.
std::string string_word(const std::string& text) {
  std::string word = hefesto::cmd::Value{hefesto::cmd::Value::List{hefesto::cmd::Value{text}}}.to_string();
  constexpr std::string_view kMissedSpaces = "\v\f";
  if (word.find_first_of(kMissedSpaces) == std::string::npos) {
    return word;
  }
  if (word == text) {
    return "{" + word + "}";  // bare: it holds no brace and no backslash
  }
  if (word.front() == '{' && word.size() == text.size() + 2) {
    return word;  // braced: the characters are literal inside
  }
  std::string escaped;
  for (const char c : word) {
    escaped += c == '\v' ? std::string{"\\v"} : (c == '\f' ? std::string{"\\f"} : std::string{c});
  }
  return escaped;
}

}  // namespace

std::string scalar_word(const Scalar& value) {
  return std::visit(
      [](const auto& v) -> std::string {
        using T = std::decay_t<decltype(v)>;
        if constexpr (std::is_same_v<T, bool>) {
          return v ? "1" : "0";
        } else if constexpr (std::is_same_v<T, std::string>) {
          return string_word(v);
        } else {
          return hefesto::cmd::Value{v}.to_string();
        }
      },
      value);
}

std::optional<Scalar> coerce(const Scalar& initial, const Scalar& value) {
  if (initial.index() == value.index()) {
    return value;
  }
  if (std::holds_alternative<double>(initial) && std::holds_alternative<std::int64_t>(value)) {
    return Scalar{static_cast<double>(std::get<std::int64_t>(value))};
  }
  return std::nullopt;
}

const Node* Tree::find_node(std::string_view id) const noexcept {
  if (id.empty()) {
    return nullptr;
  }
  const auto it = std::find_if(nodes_.begin(), nodes_.end(), [id](const Node& n) { return n.id == id; });
  return it == nodes_.end() ? nullptr : &*it;
}

std::optional<std::size_t> Tree::find_variable(std::string_view name) const noexcept {
  const auto it = std::find_if(variables_.begin(), variables_.end(), [name](const Variable& v) { return v.name == name; });
  if (it == variables_.end()) {
    return std::nullopt;
  }
  return static_cast<std::size_t>(it - variables_.begin());
}

bool Tree::accepts(std::size_t index, const Scalar& value) const {
  const auto* text = std::get_if<std::string>(&value);
  return std::all_of(nodes_.begin(), nodes_.end(), [&](const Node& n) {
    return n.kind != NodeKind::choice || n.variable != variables_.at(index).name ||
           (text != nullptr && std::find(n.values.begin(), n.values.end(), *text) != n.values.end());
  });
}

std::string Tree::expand_command(const Node& button, std::span<const Scalar> values) const {
  std::string out;
  std::size_t copied = 0;
  const std::string_view command = button.command;
  for_each_reference(command, [&](std::size_t begin, std::size_t end) {
    const auto index = find_variable(command.substr(begin + 1, end - begin - 1));
    out.append(command.substr(copied, begin - copied));
    out += index && *index < values.size() ? scalar_word(values[*index]) : std::string{command.substr(begin, end - begin)};
    copied = end;
  });
  out.append(command.substr(copied));
  return out;
}

/// Builds one Tree from the plugin's value; every refusal is thrown.
class TreeBuilder {
 public:
  Tree build(const hf_value& value) {
    const PropertyList panel{value, "panel", kPanelKeys};
    if (panel.head() != "panel") {
      refuse_malformed("panel head must be `panel`, not `" + panel.head() + "`");
    }
    tree_.id_ = text_of(panel.require("id"), panel.key_name("id"), kText);
    if (tree_.id_.empty()) {
      refuse_malformed("panel key `id` is empty");
    }
    tree_.title_ = optional_text(panel, "title", kText);
    if (const hf_value* vars = panel.find("variables")) {
      read_variables(*vars);
    }
    (void)read_node(panel.require("root"), 1);
    return std::move(tree_);
  }

 private:
  void read_variables(const hf_value& raw) {
    const ListView vars{raw, "panel key `variables`", kMaxVariables};
    for (std::uint64_t k = 0; k < vars.size(); ++k) {
      const ListView pair{vars[k], "panel variable", 2};
      if (pair.size() != 2) {
        refuse_malformed("panel variable must be [NAME VALUE]");
      }
      std::string name = text_of(pair[0], "panel variable name", kText);
      if (!valid_variable_name(name)) {
        refuse_malformed("panel variable name `" + name + "` is not [a-z][a-z0-9_]{0,47}");
      }
      if (tree_.find_variable(name)) {
        refuse_malformed("panel variable `" + name + "` is declared twice");
      }
      Scalar initial = scalar_of(pair[1], "panel variable `" + name + "`", kMaxStringValue);
      tree_.variables_.push_back(Variable{std::move(name), std::move(initial)});
    }
  }

  std::size_t read_node(const hf_value& raw, std::size_t depth) {
    if (depth > kMaxDepth) {
      refuse_limit("panel tree is deeper than " + std::to_string(kMaxDepth) + " nodes");
    }
    if (tree_.nodes_.size() >= kMaxNodes) {
      refuse_limit("panel tree has more than " + std::to_string(kMaxNodes) + " nodes");
    }
    const NodeKind kind = kind_of(raw, "panel node");
    const PropertyList props{raw, std::string{"panel node `"} + std::string{node_kind_id(kind)} + "`", keys_of(kind)};
    const std::size_t index = tree_.nodes_.size();
    tree_.nodes_.emplace_back();
    Node node;
    node.kind = kind;
    node.id = read_id(props);
    read_body(props, node, depth);
    tree_.nodes_[index] = std::move(node);
    return index;
  }

  std::string read_id(const PropertyList& props) {
    std::string id = optional_text(props, "id", kText);
    if (!id.empty() && !ids_.insert(id).second) {
      refuse_malformed(props.what() + " id `" + id + "` is used twice");
    }
    return id;
  }

  void read_body(const PropertyList& props, Node& node, std::size_t depth) {
    switch (node.kind) {
      case NodeKind::column:
      case NodeKind::row:
        return read_container(props, node, depth);
      case NodeKind::label:
        node.text = optional_text(props, "text", kLongText);
        return;
      case NodeKind::button:
        return read_button(props, node);
      case NodeKind::text_field:
      case NodeKind::number_field:
      case NodeKind::toggle:
      case NodeKind::choice:
        return read_field(props, node);
      case NodeKind::table:
        return read_table(props, node);
      case NodeKind::image:
        return read_image(props, node);
      case NodeKind::plot:
        return read_plot(props, node);
    }
  }

  void read_container(const PropertyList& props, Node& node, std::size_t depth) {
    if (const hf_value* spacing = props.find("spacing")) {
      node.spacing = detail::int_of(*spacing, props.key_name("spacing"));
      if (node.spacing < 0 || node.spacing > kMaxSpacing) {
        refuse_malformed(props.key_name("spacing") + " must be 0 to " + std::to_string(kMaxSpacing));
      }
    }
    const hf_value* children = props.find("children");
    if (children == nullptr) {
      return;
    }
    const ListView items{*children, props.key_name("children"), kMaxNodes};
    for (std::uint64_t k = 0; k < items.size(); ++k) {
      node.children.push_back(read_node(items[k], depth + 1));
    }
  }

  void read_button(const PropertyList& props, Node& node) {
    if (node.id.empty()) {
      refuse_malformed(props.what() + " needs an `id` (callbacks address it)");
    }
    node.text = text_of(props.require("title"), props.key_name("title"), kText);
    node.command = text_of(props.require("command"), props.key_name("command"), kCommand);
    for_each_reference(node.command, [&](std::size_t begin, std::size_t end) {
      const std::string name = node.command.substr(begin + 1, end - begin - 1);
      if (!tree_.find_variable(name)) {
        refuse_malformed(props.key_name("command") + " uses the undeclared variable `$" + name + "`");
      }
    });
  }

  void read_field(const PropertyList& props, Node& node) {
    node.text = optional_text(props, "label", kText);
    node.variable = text_of(props.require("var"), props.key_name("var"), kText);
    const auto index = tree_.find_variable(node.variable);
    if (!index) {
      refuse_malformed(props.key_name("var") + " names the undeclared variable `" + node.variable + "`");
    }
    const Scalar& initial = tree_.variables_[*index].initial;
    if (!binds(node.kind, initial)) {
      refuse_malformed(props.what() + " cannot be bound to variable `" + node.variable + "` of that type");
    }
    if (node.kind == NodeKind::choice) {
      read_choice_values(props, node, std::get<std::string>(initial));
    }
  }

  static bool binds(NodeKind kind, const Scalar& initial) noexcept {
    switch (kind) {
      case NodeKind::number_field:
        return std::holds_alternative<std::int64_t>(initial) || std::holds_alternative<double>(initial);
      case NodeKind::toggle:
        return std::holds_alternative<bool>(initial);
      default:
        return std::holds_alternative<std::string>(initial);
    }
  }

  static void read_choice_values(const PropertyList& props, Node& node, const std::string& initial) {
    const ListView values{props.require("values"), props.key_name("values"), kMaxChoiceValues};
    for (std::uint64_t k = 0; k < values.size(); ++k) {
      std::string v = text_of(values[k], props.key_name("values"), kMaxChoiceValueBytes);
      if (std::find(node.values.begin(), node.values.end(), v) != node.values.end()) {
        refuse_malformed(props.key_name("values") + " lists `" + v + "` twice");
      }
      node.values.push_back(std::move(v));
    }
    if (std::find(node.values.begin(), node.values.end(), initial) == node.values.end()) {
      refuse_malformed(props.what() + ": the value of `" + node.variable + "` is not one of its values");
    }
  }

  void read_table(const PropertyList& props, Node& node) {
    auto table = std::make_shared<Table>();
    const ListView columns{props.require("columns"), props.key_name("columns"), kMaxTableColumns};
    if (columns.size() == 0) {
      refuse_malformed(props.key_name("columns") + " is empty");
    }
    for (std::uint64_t k = 0; k < columns.size(); ++k) {
      table->columns.push_back(text_of(columns[k], props.key_name("columns"), kText));
    }
    const ListView rows{props.require("rows"), props.key_name("rows"), kMaxTableCells};
    const std::size_t width = table->columns.size();
    if (rows.size() * width > kMaxTableCells - cells_) {
      refuse_limit("panel tables have more than " + std::to_string(kMaxTableCells) + " cells");
    }
    cells_ += rows.size() * width;
    for (std::uint64_t r = 0; r < rows.size(); ++r) {
      table->rows.push_back(read_row(rows[r], width, props.key_name("rows")));
    }
    if (const hf_value* probes = props.find("probes")) {
      read_probes(*probes, props.key_name("probes"), *table);
    }
    node.table = std::move(table);
  }

  static std::vector<Scalar> read_row(const hf_value& raw, std::size_t width, const std::string& what) {
    const ListView cells{raw, what, width};
    if (cells.size() != width) {
      refuse_malformed(what + ": a row has " + std::to_string(cells.size()) + " cells, not " + std::to_string(width));
    }
    std::vector<Scalar> row;
    row.reserve(width);
    for (std::uint64_t c = 0; c < cells.size(); ++c) {
      row.push_back(scalar_of(cells[c], what, kText));
    }
    return row;
  }

  static void read_probes(const hf_value& raw, const std::string& what, Table& table) {
    const ListView probes{raw, what, table.rows.size()};
    if (probes.size() != table.rows.size()) {
      refuse_malformed(what + " must have one entry per row");
    }
    for (std::uint64_t k = 0; k < probes.size(); ++k) {
      table.probes.push_back(read_probe(probes[k], what));
    }
  }

  void read_image(const PropertyList& props, Node& node) {
    auto image = std::make_shared<Image>();
    if (const hf_value* png = props.find("png")) {
      if (props.find("rgba") || props.find("width") || props.find("height")) {
        refuse_malformed(props.what() + " has `png` together with `rgba`, `width` or `height`");
      }
      read_png(*png, props.key_name("png"), *image);
    } else {
      read_rgba(props, *image);
    }
    if (image->data.size() > kMaxTreeImageBytes - image_bytes_) {
      refuse_limit("panel images hold more than " + std::to_string(kMaxTreeImageBytes) + " bytes");
    }
    image_bytes_ += image->data.size();
    node.image = std::move(image);
  }

  static void check_side(std::int64_t side, const std::string& what) {
    if (side <= 0) {
      refuse_malformed(what + " must be positive");
    }
    if (side > kMaxImageSide) {
      refuse_limit(what + " is larger than " + std::to_string(kMaxImageSide) + " pixels");
    }
  }

  static void read_png(const hf_value& raw, const std::string& what, Image& image) {
    image.format = Image::Format::png;
    image.data = detail::bytes_of(raw, what, kMaxPngBytes);
    const auto size = hefesto::mcp::image::png_size(image.data);
    if (!size) {
      refuse_malformed(what + " is not a PNG file (no signature or IHDR header)");
    }
    image.width = size->width;
    image.height = size->height;
    check_side(image.width, what + " width");
    check_side(image.height, what + " height");
  }

  static void read_rgba(const PropertyList& props, Image& image) {
    image.width = detail::int_of(props.require("width"), props.key_name("width"));
    image.height = detail::int_of(props.require("height"), props.key_name("height"));
    check_side(image.width, props.key_name("width"));
    check_side(image.height, props.key_name("height"));
    image.data = detail::bytes_of(props.require("rgba"), props.key_name("rgba"), kMaxRgbaBytes);
    const auto expected = static_cast<std::size_t>(image.width * image.height * 4);
    if (image.data.size() != expected) {
      refuse_malformed(props.key_name("rgba") + " has " + std::to_string(image.data.size()) + " bytes, not " +
                       std::to_string(expected) + " (width * height * 4)");
    }
  }

  void read_plot(const PropertyList& props, Node& node) {
    auto plot = std::make_shared<Plot>();
    plot->x_label = optional_text(props, "x-label", kText);
    plot->x_unit = optional_text(props, "x-unit", kText);
    plot->y_label = optional_text(props, "y-label", kText);
    plot->y_unit = optional_text(props, "y-unit", kText);
    if (const hf_value* series = props.find("series")) {
      const ListView items{*series, props.key_name("series"), kMaxPlotSeries};
      for (std::uint64_t k = 0; k < items.size(); ++k) {
        plot->series.push_back(read_series(items[k]));
      }
    }
    node.plot = std::move(plot);
  }

  Series read_series(const hf_value& raw) {
    const PropertyList props{raw, "plot series", kSeriesKeys};
    if (props.head() != "series") {
      refuse_malformed("plot series head must be `series`");
    }
    Series series;
    series.name = optional_text(props, "name", kText);
    series.x = read_numbers(props.require("x"), props.key_name("x"), kMaxPlotPoints);
    if (series.x.size() > kMaxTreePlotPoints - points_) {
      refuse_limit("panel plots have more than " + std::to_string(kMaxTreePlotPoints) + " points");
    }
    series.y = read_numbers(props.require("y"), props.key_name("y"), kMaxPlotPoints);
    if (series.y.size() != series.x.size()) {
      refuse_malformed(props.what() + " has " + std::to_string(series.x.size()) + " x and " +
                       std::to_string(series.y.size()) + " y values");
    }
    points_ += series.x.size();
    return series;
  }

  Tree tree_;
  std::set<std::string, std::less<>> ids_;
  std::size_t cells_ = 0;
  std::size_t points_ = 0;
  std::size_t image_bytes_ = 0;
};

hefesto::diag::Outcome<Tree> read_tree(const hf_value* value) {
  return detail::catch_refusal<Tree>(kCodes, [value] { return TreeBuilder{}.build(read_value(value, "panel")); });
}

hefesto::diag::Outcome<Scalar> read_scalar(const hf_value* value, std::size_t cap) {
  return detail::catch_refusal<Scalar>(kCodes, [value, cap] { return scalar_of(read_value(value, "value"), "value", cap); });
}

}  // namespace hefesto::plugin::panel
