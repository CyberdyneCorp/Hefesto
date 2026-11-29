// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// "Flat netlist" (capability schematic-netlisting; Q-SCHEM-15, behavioural,
// design D9/D10): the subcircuit bodies substituted into the post-processed
// hierarchical netlist. Written from SPICE semantics: a device's nodes are
// its first positional fields (2 for R C L D V I B F H, 3 for J, 3 or 4 for
// Q, 4 for M E G, every positional field but the last for X and the other
// kinds), the rest are its arguments; an X line whose last positional field
// names a subcircuit defined in the netlist is replaced by that subcircuit's
// body. Substitution stops at kMaxFlatDepth levels and after kMaxFlatBytes
// bytes of output (Q-SCHEM-42, both modes) with warning SCHEM-NET-017; the
// instances not substituted are kept as their X lines and every other line
// is still written, so the netlist keeps its `.ends`, `.GLOBAL` (OFF) and
// `.end`.
// In a substituted body, the expression fields (`value=`, `r=`, ...) take
// the parameter values token by token and rename the nodes of their
// `V(...)`, as `.save`/`.print`/`.probe` lines do ("Fields of a substituted
// device line"). With xschem-compat ON the spaces inside `'...'` and
// `{...}` spans are removed first, as xschem does (standing rule, M8 round 8),
// and only the root is written: a subcircuit named like the top cell
// replaces the top level's body, and the lines outside the top (header
// code, `.GLOBAL`, closing user code) are dropped (standing rule, SR9-1).
//
// Owner: NETLIST.

#include <algorithm>
#include <array>
#include <iterator>
#include <map>
#include <optional>
#include <set>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "hefesto/schem/net/codes.hpp"
#include "hefesto/schem/net/netlist.hpp"
#include "line_fields.hpp"

namespace hefesto::schem {

namespace {

using detail::ascii_lower;
using detail::iequals;
using detail::split_fields;

/// One `.subckt` definition of the hierarchical netlist.
struct Definition {
  std::vector<std::string> ports;                  // lower case
  std::map<std::string, std::string> defaults;     // header parameters, keys lower case
  std::vector<ProcessedLine> body;
};

using Definitions = std::map<std::string, Definition>;  // by lower-case name

bool is_parameter(std::string_view field) noexcept {
  return field.find('=') != std::string_view::npos;
}

std::string_view first_field(std::string_view line) {
  const auto fields = split_fields(line);
  return fields.empty() ? std::string_view{} : fields.front();
}

/// Nodes of a device line ("Flat netlist"; the same table as the canonical
/// comparator of design D10).
std::size_t node_count(char kind, std::size_t positional) noexcept {
  switch (detail::ascii_lower(kind)) {
    case 'r': case 'c': case 'l': case 'd': case 'v': case 'i': case 'b': case 'f': case 'h':
      return 2;
    case 'm': case 'e': case 'g': case 's':
      return 4;
    case 'j':
      return 3;
    case 'q':
      return positional >= 5 ? 4 : 3;
    default:
      return positional > 0 ? positional - 1 : 0;
  }
}

/// A device line split into its name, positional fields and `k=v` fields
/// (in their original order, kept in `fields`).
struct DeviceLine {
  std::vector<std::string> fields;
  std::size_t positional = 0;  // positional fields after the name
  std::size_t nodes = 0;

  /// The last positional field: the subcircuit of an X line.
  [[nodiscard]] std::optional<std::string> last_positional() const {
    for (auto it = fields.rbegin(); it + 1 != fields.rend(); ++it) {
      if (!is_parameter(*it)) {
        return *it;
      }
    }
    return std::nullopt;
  }
};

/// The quote open after `c`, given the quote `open` before it (0: none):
/// `'`, `{` and `}` open a quote when none is open and close it otherwise,
/// as the quote rule of "Line breaking" reads them; `"` opens a string that
/// only the next `"` closes, the other quote characters being plain inside.
char next_quote(char open, char c) {
  if (open == '"') {
    return c == '"' ? 0 : open;
  }
  if (c == '"') {
    return open == 0 ? '"' : open;
  }
  if (c == '\'' || c == '{' || c == '}') {
    return open == 0 ? c : 0;
  }
  return open;
}

/// The fields of a device line, a quoted value being one field, so the
/// blanks inside `ad='int((nf+1)/2) * W/nf * 0.18u'` or `x="a b"` do not
/// split it (SCHEM-NL-21, "Fields of a substituted device line").
std::vector<std::string> device_fields(std::string_view line) {
  std::vector<std::string> fields;
  std::size_t i = 0;
  while (i < line.size()) {
    while (i < line.size() && detail::is_blank(line[i])) {
      ++i;
    }
    const std::size_t start = i;
    char open = 0;
    while (i < line.size() && (open != 0 || !detail::is_blank(line[i]))) {
      open = next_quote(open, line[i]);
      ++i;
    }
    if (i > start) {
      fields.emplace_back(line.substr(start, i - start));
    }
  }
  return fields;
}

DeviceLine parse_device(std::string_view line) {
  DeviceLine device;
  device.fields = device_fields(line);
  device.positional = static_cast<std::size_t>(
      std::count_if(device.fields.begin() + 1, device.fields.end(), [](const std::string& f) { return !is_parameter(f); }));
  device.nodes = std::min(node_count(device.fields.front().front(), device.positional), device.positional);
  return device;
}

bool is_identifier_char(char c) noexcept {
  return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_';
}

/// The expression fields whose parameter names are replaced token by token.
bool is_expression_key(std::string_view key) {
  static constexpr std::array<std::string_view, 8> kKeys{"value", "vol", "cur", "r", "c", "l", "v", "i"};
  return std::any_of(kKeys.begin(), kKeys.end(), [&](std::string_view k) { return iequals(k, key); });
}

/// `text` with every space inside a `'...'` or `{...}` span removed.
std::string without_quoted_spaces(std::string_view text) {
  std::string out;
  out.reserve(text.size());
  char open = 0;
  for (const char c : text) {
    const bool in_span = open != 0 && open != '"';
    open = next_quote(open, c);
    if (c != ' ' || !in_span) {
      out += c;
    }
  }
  return out;
}

/// The definition an X line instantiates, or nullptr.
const Definition* instantiated(const DeviceLine& device, const Definitions& definitions) {
  if (detail::ascii_lower(device.fields.front().front()) != 'x') {
    return nullptr;
  }
  const auto cell = device.last_positional();
  if (!cell) {
    return nullptr;
  }
  const auto it = definitions.find(ascii_lower(*cell));
  return it == definitions.end() ? nullptr : &it->second;
}

/// Splits the hierarchical lines into the top part (up to and including the
/// top `.ends` line) and the definitions after it; the `* expanding` comment
/// and its `sym_path`/`sch_path` lines go with their definition.
class NetlistSplitter {
 public:
  explicit NetlistSplitter(std::span<const ProcessedLine> lines) {
    for (const ProcessedLine& line : lines) {
      feed(line);
    }
  }

  std::vector<ProcessedLine> top;
  Definitions definitions;
  std::set<std::string> globals{"0"};
  /// The top cell (lower case) and the positions in `top` of its header
  /// (`**.subckt <cell>`, or `.subckt <cell> ...` in LVS mode) and of the
  /// `.ends` closing it; `top_end` stays 0 when there is none.
  std::string top_cell;
  std::size_t top_header = 0;
  std::size_t top_end = 0;

 private:
  void feed(const ProcessedLine& line) {
    const std::string head = ascii_lower(first_field(line.text));
    if (head == ".global") {
      const auto names = split_fields(line.text);
      for (std::size_t i = 1; i < names.size(); ++i) {
        globals.insert(ascii_lower(names[i]));
      }
    }
    if (current_ != nullptr) {
      in_definition(line, head);
    } else if (!top_done_) {
      in_top(line, head);
    } else if (head == ".subckt") {
      open(line.text);
    } else if (!definition_comment(line, head)) {
      top.push_back(line);
    }
  }

  void in_top(const ProcessedLine& line, const std::string& head) {
    if (top_cell.empty() && (head == "**.subckt" || head == ".subckt")) {
      const auto fields = split_fields(line.text);
      top_cell = fields.size() > 1 ? ascii_lower(fields[1]) : std::string{};
      top_header = top.size();
    }
    top_done_ = head == ".ends" || head == "**.ends";
    if (top_done_) top_end = top.size();
    top.push_back(line);
  }

  void in_definition(const ProcessedLine& line, const std::string& head) {
    if (head == ".ends") {
      current_ = nullptr;
    } else {
      current_->body.push_back(line);
    }
  }

  bool definition_comment(const ProcessedLine& line, const std::string& head) {
    if (line.text.starts_with("* expanding   symbol:")) {
      after_expanding_ = true;
      return true;
    }
    const bool path = head == "**" && (line.text.starts_with("** sym_path:") || line.text.starts_with("** sch_path:"));
    if (after_expanding_ && path) {
      return true;
    }
    after_expanding_ = false;
    return false;
  }

  void open(std::string_view header) {
    const auto fields = split_fields(header);
    if (fields.size() < 2) {
      return;
    }
    Definition& definition = definitions[ascii_lower(fields[1])];
    definition = Definition{};
    for (const std::string_view field : std::span{fields}.subspan(2)) {
      const std::size_t eq = field.find('=');
      if (eq != std::string_view::npos) {
        definition.defaults[ascii_lower(field.substr(0, eq))] = std::string{field.substr(eq + 1)};
      } else if (!iequals(field, "params:")) {
        definition.ports.push_back(ascii_lower(field));
      }
    }
    current_ = &definition;
    after_expanding_ = false;
  }

  Definition* current_ = nullptr;
  bool top_done_ = false;
  bool after_expanding_ = false;
};

/// Where one subcircuit body is substituted: its path, its port nets in the
/// parent, its parameter values.
static_assert(sizeof(ProcessedLine) <= kFlatLineOverhead, "kFlatLineOverhead must cover a kept line's record");

struct Scope {
  std::string path;  // instance names from the top joined with `_`
  std::map<std::string, std::string> ports;   // lower-case port -> parent net
  std::map<std::string, std::string> values;  // lower-case parameter -> value
  int depth = 0;
};

class Flattener {
 public:
  Flattener(const Definitions& definitions, const std::set<std::string>& globals, const FlatLimits& limits)
      : definitions_{definitions}, globals_{globals}, limits_{limits} {}

  void line(const ProcessedLine& line, const Scope* scope) {
    const std::string_view head = first_field(line.text);
    if (scope != nullptr && !line.architecture_code && is_probe_command(head)) {
      write({renamed_v_nodes(line.text, *scope), false});
      return;
    }
    if (line.architecture_code || head.empty() || head.starts_with('*') || head.starts_with('.')) {
      write(line);
      return;
    }
    DeviceLine device = parse_device(line.text);
    if (scope != nullptr) {
      localise(device, *scope);
    }
    const Definition* definition = instantiated(device, definitions_);
    const int depth = scope != nullptr ? scope->depth + 1 : 1;
    // An expanded instance counts its own line; once a limit is reached
    // the instance is kept as its X line.
    if (!expands(definition, depth) || !charge(cost(line.text))) {
      write({join(device.fields), false});
      return;
    }
    const Scope inner = enter(device, *definition, scope, depth);
    for (const ProcessedLine& body : definition->body) {
      this->line(body, &inner);
    }
  }

  FlatNetlist take() { return {std::move(out_), std::move(warnings_)}; }

 private:
  /// Whether an instance of `definition` at `depth` is replaced by its body;
  /// past the depth limit it is kept, with one warning per run.
  bool expands(const Definition* definition, int depth) {
    if (definition == nullptr) {
      return false;
    }
    if (depth <= limits_.depth) {
      return true;
    }
    if (!depth_warned_) {
      depth_warned_ = true;
      warnings_.push_back(diag::make(net_codes::kFlatStopped, "flat netlist stopped: depth limit of " +
                                                                  std::to_string(limits_.depth) + " levels"));
    }
    return false;
  }

  /// Keeps `line`. After the byte limit stopped the flattening, the lines
  /// still written are bounded by the input: no instance is expanded, so
  /// only the rest of the bodies already open (at most limits_.depth of
  /// them) and the rest of the top part remain.
  void write(ProcessedLine line) {
    charge(cost(line.text));
    out_.push_back(std::move(line));
  }

  /// What one kept line costs against the byte limit: its text, its LF and
  /// its in-memory record, so the limit bounds memory as well as text.
  static std::size_t cost(std::string_view text) noexcept { return kFlatLineOverhead + text.size() + 1; }

  /// Counts `bytes` of output; past the byte limit, stops the flattening.
  bool charge(std::size_t bytes) {
    if (stopped_) {
      return false;
    }
    if (bytes > limits_.bytes - bytes_) {  // bytes_ never exceeds the limit
      stopped_ = true;
      warnings_.push_back(diag::make(net_codes::kFlatStopped, "flat netlist stopped: output passed " +
                                                                  std::to_string(limits_.bytes) + " bytes"));
      return false;
    }
    bytes_ += bytes;
    return true;
  }

  static std::string join(const std::vector<std::string>& fields) {
    std::string out;
    for (const std::string& field : fields) {
      if (!out.empty()) {
        out += ' ';
      }
      out += field;
    }
    return out;
  }

  std::string node(const std::string& net, const Scope& scope) const {
    const std::string lower = ascii_lower(net);
    if (globals_.count(lower) != 0) {
      return net;
    }
    const auto port = scope.ports.find(lower);
    return port != scope.ports.end() ? port->second : scope.path + "_" + net;
  }

  static bool is_probe_command(std::string_view head) {
    return iequals(head, ".save") || iequals(head, ".print") || iequals(head, ".probe");
  }

  /// `text` with the nodes inside each `V(...)` renamed as node fields.
  std::string renamed_v_nodes(std::string_view text, const Scope& scope) const {
    std::string out;
    std::size_t at = 0;
    for (std::size_t i = 0; i + 1 < text.size(); ++i) {
      const bool starts = (text[i] == 'v' || text[i] == 'V') && text[i + 1] == '(' &&
                          (i == 0 || !is_identifier_char(text[i - 1]));
      if (!starts) {
        continue;
      }
      const std::size_t close = text.find(')', i + 2);
      if (close == std::string_view::npos) {
        break;  // no `)` further on: no later `V(` closes either (linear on hostile text)
      }
      out.append(text.substr(at, i + 2 - at));
      out += renamed_node_list(text.substr(i + 2, close - i - 2), scope);
      at = close;
      i = close;
    }
    return out.append(text.substr(at));
  }

  /// `a,b` of a `V(a,b)` with each node renamed (blanks around kept).
  std::string renamed_node_list(std::string_view list, const Scope& scope) const {
    std::string out;
    std::size_t start = 0;
    while (start <= list.size()) {
      const std::size_t comma = std::min(list.find(',', start), list.size());
      std::string_view item = list.substr(start, comma - start);
      const std::size_t first = item.find_first_not_of(" \t");
      const std::size_t last = item.find_last_not_of(" \t");
      if (first != std::string_view::npos) {
        out.append(item.substr(0, first));
        out += node(std::string{item.substr(first, last - first + 1)}, scope);
        out.append(item.substr(last + 1));
      } else {
        out.append(item);
      }
      if (comma < list.size()) out += ',';
      start = comma + 1;
    }
    return out;
  }

  /// An expression value with every whole-token parameter name of the scope
  /// replaced by its value (a token is not preceded by a letter, digit or
  /// `_`, and not followed by one or by `=`).
  static std::string substituted_tokens(std::string_view value, const Scope& scope) {
    std::string out;
    std::size_t i = 0;
    while (i < value.size()) {
      if (!is_identifier_char(value[i]) || (i > 0 && is_identifier_char(value[i - 1]))) {
        out += value[i++];
        continue;
      }
      std::size_t end = i;
      while (end < value.size() && is_identifier_char(value[end])) ++end;
      const std::string_view token = value.substr(i, end - i);
      const auto found = scope.values.find(ascii_lower(token));
      const bool replace = found != scope.values.end() && (end >= value.size() || value[end] != '=');
      out += replace ? std::string_view{found->second} : token;
      i = end;
    }
    return out;
  }

  /// A parameter field of a substituted device line.
  std::string localised_parameter(const std::string& field, const Scope& scope) const {
    const std::size_t eq = field.find('=');
    const std::string_view key = std::string_view{field}.substr(0, eq);
    const std::string_view value = std::string_view{field}.substr(eq + 1);
    if (const auto whole = scope.values.find(ascii_lower(value)); whole != scope.values.end()) {
      return field.substr(0, eq + 1) + whole->second;
    }
    if (is_expression_key(key)) {
      return field.substr(0, eq + 1) + renamed_v_nodes(substituted_tokens(value, scope), scope);
    }
    return field;
  }

  /// A device of a substituted body: name suffixed, nodes mapped, the
  /// controlling source of `F`/`H` suffixed, parameters substituted.
  void localise(DeviceLine& device, const Scope& scope) const {
    device.fields.front() += "_" + scope.path;
    const char kind = ascii_lower(device.fields.front().front());
    std::size_t positional = 0;
    for (std::size_t i = 1; i < device.fields.size(); ++i) {
      std::string& field = device.fields[i];
      if (is_parameter(field)) {
        field = localised_parameter(field, scope);
      } else if (positional < device.nodes) {
        field = node(field, scope);
        ++positional;
      } else if (positional++ == device.nodes && (kind == 'f' || kind == 'h')) {
        field += "_" + scope.path;
      }
    }
  }

  /// The scope of the body an X line (already localised) instantiates.
  static Scope enter(const DeviceLine& device, const Definition& definition, const Scope* parent, int depth) {
    Scope scope;
    std::string name = device.fields.front();
    if (parent != nullptr) {
      name.resize(name.size() - parent->path.size() - 1);  // the suffix localise() added
    }
    scope.path = parent != nullptr ? parent->path + "_" + name : name;
    scope.depth = depth;
    map_ports(device, definition, scope);
    default_values(definition, parent, scope);
    for (const std::string& field : device.fields) {
      const std::size_t eq = field.find('=');
      if (eq != std::string::npos) {
        scope.values[ascii_lower(std::string_view{field}.substr(0, eq))] = field.substr(eq + 1);
      }
    }
    return scope;
  }

  /// The definition's ports mapped onto the X line's nodes, in order.
  static void map_ports(const DeviceLine& device, const Definition& definition, Scope& scope) {
    for (std::size_t i = 0, k = 0; i + 1 < device.fields.size() && k < definition.ports.size(); ++i) {
      const std::string& field = device.fields[i + 1];
      if (!is_parameter(field) && k < device.nodes) {
        scope.ports[definition.ports[k++]] = field;
      }
    }
  }

  /// The header parameters; a default naming a parameter of the enclosing
  /// scope takes its value.
  static void default_values(const Definition& definition, const Scope* parent, Scope& scope) {
    for (const auto& [key, value] : definition.defaults) {
      scope.values[key] = value;
      if (parent == nullptr) {
        continue;
      }
      if (const auto outer = parent->values.find(ascii_lower(value)); outer != parent->values.end()) {
        scope.values[key] = outer->second;
      }
    }
  }

  const Definitions& definitions_;
  const std::set<std::string>& globals_;
  FlatLimits limits_;
  std::vector<ProcessedLine> out_;
  std::vector<diag::Diagnostic> warnings_;
  std::size_t bytes_ = 0;
  bool stopped_ = false;
  bool depth_warned_ = false;
};

/// The lines flattened from the top ("Root of the flat netlist", SR9-1).
/// OFF flattens the hierarchical netlist's top part as written. With
/// xschem-compat ON only the root is written, as xschem's flat netlist
/// shows: the first comment line, the root body and `.end`; the header
/// code, the commented top line and `**.ends`, the `.GLOBAL` lines and the
/// closing user-code block are dropped (an LVS top's real `.subckt` and
/// `.ends` lines are kept). The root body is that of the
/// subcircuit named like the top cell when the netlist defines one (sky130
/// `sky130_tests/top.sch` reaches `mips_cpu/top.sym`, SCHEM-NL-21
/// `top-flat.spice`), else the top level's own body.
std::vector<ProcessedLine> top_lines(const NetlistSplitter& split, bool xschem_compat) {
  if (!xschem_compat || split.top_end <= split.top_header) {
    return split.top;
  }
  const auto begin = split.top.begin();
  std::vector<ProcessedLine> out;
  if (split.top_header > 0) {
    out.push_back(split.top.front());
  }
  const auto keep_real = [&out](const ProcessedLine& line) {
    if (!line.text.starts_with("**")) out.push_back(line);
  };
  keep_real(split.top[split.top_header]);
  const auto shadow = split.definitions.find(split.top_cell);
  if (!split.top_cell.empty() && shadow != split.definitions.end()) {
    out.insert(out.end(), shadow->second.body.begin(), shadow->second.body.end());
  } else {
    out.insert(out.end(), begin + static_cast<std::ptrdiff_t>(split.top_header) + 1,
               begin + static_cast<std::ptrdiff_t>(split.top_end));
  }
  keep_real(split.top[split.top_end]);
  std::copy_if(begin + static_cast<std::ptrdiff_t>(split.top_end) + 1, split.top.end(), std::back_inserter(out),
               [](const ProcessedLine& line) { return iequals(first_field(line.text), ".end"); });
  return out;
}

}  // namespace

FlatNetlist flatten_netlist(std::span<const ProcessedLine> lines, const FlatLimits& limits, bool xschem_compat) {
  std::vector<ProcessedLine> compact;
  if (xschem_compat) {
    compact.reserve(lines.size());
    for (const ProcessedLine& line : lines) compact.push_back({without_quoted_spaces(line.text), line.architecture_code});
    lines = compact;
  }
  const NetlistSplitter split{lines};
  Flattener flattener{split.definitions, split.globals, limits};
  for (const ProcessedLine& line : top_lines(split, xschem_compat)) {
    flattener.line(line, nullptr);
  }
  return flattener.take();
}

}  // namespace hefesto::schem
