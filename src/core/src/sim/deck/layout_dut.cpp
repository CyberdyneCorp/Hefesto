// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The `layout <cell>` circuit source (M9 R5, task 13.4): simulation
// settings, case-collision renames (Q-SIM-6), the sg13g2 mismatch flag
// (D-23 (a)), the net-name map (design D4 "Two namings, one node") and the
// composition of the deck. The layout is read through a LayoutBackend
// (layout_source.cpp). Hook R2 of m10-reliability (design D3, D10):
// DeckContext::dut_post_processor, empty by default, may replace the DUT
// text and add map entries before composition.
//
// Owner: SIMDECK.

#include "sim/deck/layout_dut.hpp"

#include <algorithm>
#include <limits>
#include <map>
#include <set>
#include <string_view>
#include <tuple>
#include <utility>

#include "hefesto/editor/editor_state.hpp"
#include "hefesto/sim/cmd/testbench_state.hpp"
#include "hefesto/sim/deck/spice_text.hpp"
#include "hefesto/sim/runset/montecarlo.hpp"
#include "sim/deck/compose.hpp"
#include "sim/deck/deck_text.hpp"

namespace hefesto::sim::deck {

namespace {

namespace spice = netlist::spice;

// --- cards ---------------------------------------------------------------------------

/// One logical line of the DUT text, its words and the subcircuit it is in.
struct Card {
  std::size_t first = 0;
  std::size_t last = 0;
  std::vector<std::string> words;
  std::string scope;  // lower-case subcircuit name; empty outside one
};

std::vector<std::string> words_of(std::string_view text) {
  std::vector<std::string> out;
  std::size_t i = 0;
  while (i < text.size()) {
    while (i < text.size() && (text[i] == ' ' || text[i] == '\t')) {
      ++i;
    }
    const std::size_t start = i;
    while (i < text.size() && text[i] != ' ' && text[i] != '\t') {
      ++i;
    }
    if (i > start) {
      out.emplace_back(text.substr(start, i - start));
    }
  }
  return out;
}

std::vector<Card> cards_of(const std::vector<std::string>& lines) {
  std::vector<Card> out;
  std::string scope;
  for (const LogicalLine& line : logical_lines(lines, 0)) {
    Card card{line.first, line.last, words_of(line.text), {}};
    if (card.words.empty()) {
      continue;
    }
    const std::string name = ascii_lower(card.words.front());
    if (name == ".subckt" && card.words.size() > 1) {
      scope = ascii_lower(card.words[1]);
    }
    card.scope = scope;
    if (name == ".ends") {
      scope.clear();
    }
    out.push_back(std::move(card));
  }
  return out;
}

bool is_param(const std::string& word) {
  return word.find('=') != std::string::npos;
}

/// The first parameter word at or after `from` (words.size() when none).
std::size_t first_param(const std::vector<std::string>& words, std::size_t from) {
  const auto it = std::find_if(words.begin() + static_cast<std::ptrdiff_t>(std::min(from, words.size())), words.end(),
                               is_param);
  return static_cast<std::size_t>(it - words.begin());
}

/// The subcircuit (or model) word of an `X` card: the last word that is no
/// parameter; 0 when there is none past the name.
std::size_t model_index(const std::vector<std::string>& words) {
  for (std::size_t i = words.size(); i > 1; --i) {
    if (!is_param(words[i - 1])) {
      return i - 1;
    }
  }
  return 0;
}

char kind_of(const std::vector<std::string>& words) {
  const char c = words.front().front();
  return static_cast<char>(c >= 'A' && c <= 'Z' ? c - 'A' + 'a' : c);
}

/// The node words [begin, end) of a card ({0, 0}: none).
std::pair<std::size_t, std::size_t> node_range(const std::vector<std::string>& words) {
  const std::size_t n = words.size();
  if (n < 2) {
    return {0, 0};
  }
  if (ascii_lower(words.front()) == ".subckt") {
    return {2, first_param(words, 2)};
  }
  switch (kind_of(words)) {
    case 'm':
    case 'e':
    case 'g': return {1, std::min<std::size_t>(5, n)};
    case 'x': return {1, std::max<std::size_t>(1, model_index(words))};
    case 'q':
    case 'j': return {1, std::min<std::size_t>(4, n)};
    case 'r':
    case 'c':
    case 'l':
    case 'd':
    case 'v':
    case 'i':
    case 'f':
    case 'h': return {1, std::min<std::size_t>(3, n)};
    default: return {0, 0};
  }
}

/// True for a device card (its first word names an instance).
bool is_device(const std::vector<std::string>& words) {
  const char c = kind_of(words);
  return c != '.' && c != '*' && node_range(words).second > 1;
}

// --- case collisions ----------------------------------------------------------------

/// The names of one namespace (nodes or instances) of one subcircuit.
class Namespace {
 public:
  void reserve(const std::string& word) { used_.insert(ascii_lower(word)); }

  /// The name `word` takes: nullopt for itself, or its rename (made on
  /// first use, which sets `created`).
  std::optional<std::string> assign(const std::string& word, bool& created) {
    created = false;
    if (const auto done = renamed_.find(word); done != renamed_.end()) {
      return done->second;
    }
    const std::string lower = ascii_lower(word);
    const auto [first, inserted] = first_.emplace(lower, word);
    if (inserted || first->second == word) {
      return std::nullopt;
    }
    std::string name;
    do {
      name = word + "__c" + std::to_string(++count_[lower]);
    } while (used_.contains(ascii_lower(name)));
    used_.insert(ascii_lower(name));
    renamed_.emplace(word, name);
    created = true;
    return name;
  }

 private:
  std::set<std::string> used_;
  std::map<std::string, std::string> first_;
  std::map<std::string, std::size_t> count_;
  std::map<std::string, std::string> renamed_;
};

struct Scope {
  Namespace nodes;
  Namespace instances;
};

std::map<std::string, Scope> reserve_names(const std::vector<Card>& cards) {
  std::map<std::string, Scope> scopes;
  for (const Card& card : cards) {
    Scope& scope = scopes[card.scope];
    const auto [begin, end] = node_range(card.words);
    for (std::size_t i = begin; i < end; ++i) {
      scope.nodes.reserve(card.words[i]);
    }
    if (is_device(card.words)) {
      scope.instances.reserve(card.words.front());
    }
  }
  return scopes;
}

/// Renames the words of `card` in place; true when one changed.
bool rename_card(Card& card, Scope& scope, std::vector<Rename>& renames) {
  bool changed = false;
  const auto rename = [&](std::string& word, Namespace& names, bool instance) {
    bool created = false;
    if (auto to = names.assign(word, created)) {
      if (created) {
        renames.push_back(Rename{card.scope, word, *to, instance});
      }
      word = std::move(*to);
      changed = true;
    }
  };
  if (is_device(card.words)) {
    rename(card.words.front(), scope.instances, true);
  }
  const auto [begin, end] = node_range(card.words);
  for (std::size_t i = begin; i < end; ++i) {
    rename(card.words[i], scope.nodes, false);
  }
  return changed;
}

/// `lines` with every card of `changed` (by first line) replaced by its
/// words joined with spaces.
std::vector<std::string> rewrite(const std::vector<std::string>& lines, const std::map<std::size_t, const Card*>& changed) {
  std::vector<std::string> out;
  out.reserve(lines.size());
  for (std::size_t i = 0; i < lines.size(); ++i) {
    const auto hit = changed.find(i);
    if (hit == changed.end()) {
      out.push_back(lines[i]);
      continue;
    }
    std::string text;
    for (const std::string& word : hit->second->words) {
      text += (text.empty() ? "" : " ") + word;
    }
    out.push_back(std::move(text));
    i = hit->second->last;
  }
  return out;
}

// --- mismatch flag ------------------------------------------------------------------

bool is_sg13_mos(const std::string& model) {
  const std::string m = ascii_lower(model);
  return m.starts_with("sg13_") && (m.ends_with("_nmos") || m.ends_with("_pmos"));
}

/// The model word of an `M` or `X` card; 0 when it has none.
std::size_t mos_model(const std::vector<std::string>& words) {
  const char c = kind_of(words);
  if (c == 'x') {
    return model_index(words);
  }
  return c == 'm' && words.size() > 5 ? 5 : 0;
}

bool has_mm_ok(const std::vector<std::string>& words) {
  return std::any_of(words.begin(), words.end(),
                     [](const std::string& w) { return ascii_lower(w).starts_with("mm_ok="); });
}

// --- the DUT text -------------------------------------------------------------------

std::vector<std::string> split_text(const std::string& text) {
  std::vector<std::string> lines;
  std::size_t start = 0;
  while (start < text.size()) {
    std::size_t end = text.find('\n', start);
    if (end == std::string::npos) {
      end = text.size();
    }
    std::string line = text.substr(start, end - start);
    if (!line.empty() && line.back() == '\r') {
      line.pop_back();
    }
    lines.push_back(std::move(line));
    start = end + 1;
  }
  return lines;
}

/// The DUT lines without a top-level `.end` card (ext2spice ends a
/// top-level circuit with one; the deck has its own).
std::vector<std::string> without_end(std::vector<std::string> lines) {
  std::erase_if(lines, [](const std::string& line) {
    const std::vector<std::string> words = words_of(line);
    return words.size() == 1 && ascii_lower(words.front()) == ".end";
  });
  return lines;
}

/// True when `name` ends in one of the suffixes `extresist` generates for
/// an rnode: `.t<n>`, `.n<n>` or `.r<n>` (Magic resis/ResRex.c and
/// resis/ResPrint.c). A labelled net such as `bus.1` is no rnode.
bool has_rnode_suffix(const std::string& name) {
  const std::size_t dot = name.rfind('.');
  if (dot == std::string::npos || dot + 2 >= name.size()) {
    return false;
  }
  const char kind = name[dot + 1];
  if (kind != 't' && kind != 'n' && kind != 'r') {
    return false;
  }
  const std::string_view digits = std::string_view(name).substr(dot + 2);
  return std::all_of(digits.begin(), digits.end(), [](char c) { return c >= '0' && c <= '9'; });
}

/// The net an rnode name belongs to: the part before its `extresist`
/// suffix (any other name is its own parent).
std::string parent_of(const std::string& name) {
  return has_rnode_suffix(name) ? name.substr(0, name.rfind('.')) : name;
}

/// The node words of one subcircuit with an `extresist` suffix (rnode
/// candidates), each once, by the part before their last `.` (the parent
/// net).
struct Dotted {
  std::set<std::string> seen;
  std::map<std::string, std::vector<std::string>> by_parent;
};

/// What the map needs from the DUT text before the renames.
struct Structure {
  std::string subckt;                                                       // the DUT subcircuit, as written
  std::vector<std::string> ports;                                           // its ports, as written
  std::map<std::string, std::vector<std::pair<std::string, std::string>>> calls;  // scope -> (instance, callee)
  std::map<std::string, std::set<std::string>> section_ports;              // scope -> its ports
  std::set<std::string> globals;                                            // lower-case `.global` names
  std::map<std::string, Dotted> dotted;                                     // scope -> its dotted node words
};

/// Fix pass (review of PR #155): the dotted words are indexed by parent net
/// as they are read, so collecting them and finding a net's are logarithmic
/// (a linear search per word made a resistance-extracted DUT quadratic in
/// its rnodes).
void note_dotted(Structure& s, const Card& card) {
  const auto [begin, end] = node_range(card.words);
  for (std::size_t i = begin; i < end; ++i) {
    const std::string& word = card.words[i];
    if (!has_rnode_suffix(word)) {
      continue;
    }
    Dotted& dotted = s.dotted[card.scope];
    if (dotted.seen.insert(word).second) {
      dotted.by_parent[parent_of(word)].push_back(word);
    }
  }
}

void note_card(Structure& s, const Card& card) {
  const std::string name = ascii_lower(card.words.front());
  if (name == ".global") {
    for (std::size_t i = 1; i < card.words.size(); ++i) {
      s.globals.insert(ascii_lower(card.words[i]));
    }
    return;
  }
  if (name == ".subckt" && card.words.size() > 1) {
    s.section_ports[card.scope].insert(card.words.begin() + 2,
                                       card.words.begin() + static_cast<std::ptrdiff_t>(first_param(card.words, 2)));
  }
  if (kind_of(card.words) == 'x' && model_index(card.words) > 0) {
    s.calls[card.scope].emplace_back(card.words.front(), ascii_lower(card.words[model_index(card.words)]));
  }
  note_dotted(s, card);
}

std::optional<Structure> structure_of(const std::vector<Card>& cards, const std::string& subckt) {
  Structure s;
  bool found = false;
  for (const Card& card : cards) {
    note_card(s, card);
    if (ascii_lower(card.words.front()) == ".subckt" && card.words.size() > 1 &&
        ascii_lower(card.words[1]) == ascii_lower(subckt)) {
      s.subckt = card.words[1];
      s.ports.assign(card.words.begin() + 2, card.words.begin() + static_cast<std::ptrdiff_t>(first_param(card.words, 2)));
      found = true;
    }
  }
  return found ? std::optional{std::move(s)} : std::nullopt;
}

// --- the net-name map ---------------------------------------------------------------

/// The use id of a subcircuit call: ext2spice writes `X` and the use's
/// hierarchical name with commas as `|` (renumber off).
std::string use_id(const std::string& instance) {
  std::string id = instance.size() > 1 ? instance.substr(1) : instance;
  std::replace(id.begin(), id.end(), '|', ',');
  return id;
}

/// One subcircuit instance reached from the DUT.
struct Visit {
  std::string scope;              // lower-case subcircuit name
  std::string path;               // "xdut." and the lower-case instance names, each with a "."
  std::vector<std::string> uses;  // the use path from the DUT cell
};

/// M9 R7 (SIMLAYOUT): the netlister's nets of one subcircuit section. In
/// mode rc a net named `<parent>.<suffix>` (suffix `t`, `n` or `r` and a
/// number, as `extresist` writes them) that ends a `.res.ext` resistor
/// of the section is an `extresist` rnode of `<parent>`, whether or not
/// `extresist` killed the parent net (the netlister lists every rnode as a
/// node of its own).
struct SectionNets {
  std::vector<const DutNet*> nets;
  std::map<std::string, std::vector<const DutNet*>> rnodes;  // by parent net
  std::set<std::string> names;                               // of `nets`
  std::map<std::string, const DutNet*> by_name;              // every net and rnode
};

class MapBuilder {
 public:
  MapBuilder(const Testbench& tb, const Structure& s, const std::vector<Rename>& renames, const LayoutBackend& backend,
             std::size_t limit, PreparedDeck& out)
      : tb_(tb), s_(s), backend_(backend), limit_(limit), out_(out) {
    for (const Rename& r : renames) {
      renamed_[{r.scope, r.from, r.instance}] = r.to;
    }
  }

  /// The DUT port names as the deck writes them.
  [[nodiscard]] std::vector<std::string> port_nodes() const {
    std::vector<std::string> out;
    for (const std::string& port : s_.ports) {
      out.push_back(name_in(dut_scope(), port, false));
    }
    return out;
  }

  /// One entry per SPICE node: the nets of each section, instance by
  /// instance from the DUT down (SIM-DECK-022 past the limit).
  diag::Status build(const DutNetlist& dut, bool rnodes) {
    for (const DutNet& net : dut.nets) {
      map_names_.insert(net.name);
    }
    classify(dut, rnodes);
    std::vector<Visit> stack{Visit{dut_scope(), "xdut.", {}}};
    while (!stack.empty()) {
      Visit visit = std::move(stack.back());
      stack.pop_back();
      if (!count(1)) {
        return over_limit();
      }
      visit_section(visit, rnodes);
      if (count_ > limit_) {
        return over_limit();
      }
      push_calls(visit, stack);
    }
    return diag::Done{};
  }

  /// M9 R7 (SIMLAYOUT): the segment geometry of the DUT subcircuit's
  /// `.res.ext` resistors (by card name as the deck writes it), one backend
  /// call per parent net.
  [[nodiscard]] std::vector<ResistorSegment> segments(const std::vector<DutResistor>& resistors) const {
    std::vector<ResistorSegment> out;
    if (!backend_.segments) {
      return out;
    }
    std::map<std::string, std::vector<std::pair<const DutResistor*, SegmentEnds>>> groups;
    for (const DutResistor& r : resistors) {
      if (std::optional<SegmentEnds> ends = ends_of(r)) {
        groups[parent_of(r.node1)].emplace_back(&r, std::move(*ends));
      }
    }
    for (const auto& [parent, group] : groups) {
      add_segments(group, out);
    }
    return out;
  }

  [[nodiscard]] std::vector<NetNameEntry> take() { return std::move(entries_); }

 private:
  [[nodiscard]] std::string dut_scope() const { return ascii_lower(s_.subckt); }

  [[nodiscard]] std::string scope_of(const std::string& section) const {
    return section.empty() ? dut_scope() : ascii_lower(section);
  }

  void classify(const DutNetlist& dut, bool rnodes) {
    std::set<std::pair<std::string, std::string>> ends;
    if (rnodes) {
      for (const DutResistor& r : dut.resistors) {
        ends.emplace(scope_of(r.section), r.node1);
        ends.emplace(scope_of(r.section), r.node2);
      }
    }
    for (const DutNet& net : dut.nets) {
      const std::string scope = scope_of(net.section);
      SectionNets& section = sections_[scope];
      section.by_name.emplace(net.name, &net);
      if (has_rnode_suffix(net.name) && ends.contains({scope, net.name})) {
        section.rnodes[parent_of(net.name)].push_back(&net);
        continue;
      }
      section.nets.push_back(&net);
      section.names.insert(net.name);
    }
  }

  void visit_section(const Visit& visit, bool rnodes) {
    const auto found = sections_.find(visit.scope);
    if (found == sections_.end()) {
      return;
    }
    const SectionNets& section = found->second;
    for (const DutNet* net : section.nets) {
      add(*net, visit, rnodes);
    }
    for (const auto& [parent, group] : section.rnodes) {
      if (!section.names.contains(parent)) {
        add_orphans(group, visit);
      }
    }
  }

  bool count(std::size_t n) {
    count_ += n;
    return count_ <= limit_;
  }

  [[nodiscard]] diag::Status over_limit() const {
    return diag::make("SIM-DECK-022", "net map limit " + std::to_string(limit_) + " exceeded by layout " + tb_.dut.name);
  }

  void push_calls(const Visit& visit, std::vector<Visit>& stack) const {
    const auto calls = s_.calls.find(visit.scope);
    if (calls == s_.calls.end()) {
      return;
    }
    for (auto it = calls->second.rbegin(); it != calls->second.rend(); ++it) {
      Visit next{it->second, visit.path + ascii_lower(name_in(visit.scope, it->first, true)) + ".", visit.uses};
      next.uses.push_back(use_id(it->first));
      stack.push_back(std::move(next));
    }
  }

  /// False for a node that is not a node of its own in this instance: a
  /// port of an instantiated subcircuit (the parent's net) or a global
  /// already in the map.
  bool own_node(const DutNet& net, const Visit& visit) {
    if (s_.globals.contains(ascii_lower(net.name))) {
      return emitted_globals_.insert(ascii_lower(net.name)).second;
    }
    if (visit.uses.empty()) {
      return true;
    }
    const auto ports = s_.section_ports.find(visit.scope);
    return ports == s_.section_ports.end() || !ports->second.contains(net.name);
  }

  /// `net`'s point with the visit's use path in front.
  static std::optional<LayoutPoint> placed(const DutNet& net, const Visit& visit) {
    if (!net.point) {
      return std::nullopt;
    }
    LayoutPoint point{visit.uses, net.point->point};
    point.use_path.insert(point.use_path.end(), net.point->use_path.begin(), net.point->use_path.end());
    return point;
  }

  void add(const DutNet& net, const Visit& visit, bool rnodes) {
    if (!own_node(net, visit)) {
      return;
    }
    const std::optional<LayoutPoint> point = placed(net, visit);
    const std::string layout = layout_name(net, point, NodeHint{net.type, {}});
    const std::string spice_name = name_in(visit.scope, net.name, false);
    count_ += 1;
    entries_.push_back(
        NetNameEntry{layout, spice_name, sim_name(net, visit, spice_name), point.value_or(LayoutPoint{}), {}});
    if (rnodes) {
      add_rnodes(net, visit, layout, point.value_or(LayoutPoint{}));
      add_group(net.name, visit, layout, point.value_or(LayoutPoint{}));
    }
  }

  /// The netlister's rnodes of a net that is in the map carry the net's
  /// layout name and point.
  void add_group(const std::string& parent, const Visit& visit, const std::string& layout, const LayoutPoint& point) {
    const SectionNets& section = sections_.at(visit.scope);
    const auto group = section.rnodes.find(parent);
    if (group == section.rnodes.end()) {
      return;
    }
    for (const DutNet* rnode : group->second) {
      add_rnode(*rnode, visit, layout, point);
    }
  }

  /// M9 R7 (SIMLAYOUT): the rnodes of a net `extresist` killed. Their layout
  /// name is the node's at the first rnode's point, on the paint that also
  /// reaches the next rnodes (never a well under the point, which the
  /// layer-less `rnode` lines of the `.res.ext` file cannot tell apart);
  /// each keeps its own point.
  void add_orphans(const std::vector<const DutNet*>& group, const Visit& visit) {
    NodeHint hint;
    for (std::size_t i = 1; i < group.size() && hint.also_on.size() < kAlsoOn; ++i) {
      if (std::optional<LayoutPoint> p = placed(*group[i], visit)) {
        hint.also_on.push_back(std::move(*p));
      }
    }
    const std::string layout = layout_name(*group.front(), placed(*group.front(), visit), hint);
    for (const DutNet* rnode : group) {
      add_rnode(*rnode, visit, layout, placed(*rnode, visit).value_or(LayoutPoint{}));
    }
  }

  void add_rnode(const DutNet& rnode, const Visit& visit, const std::string& layout, const LayoutPoint& point) {
    const std::string spice_name = name_in(visit.scope, rnode.name, false);
    count_ += 1;
    entries_.push_back(NetNameEntry{layout, spice_name, visit.path + ascii_lower(spice_name), point, spice_name});
  }

  [[nodiscard]] std::string name_in(const std::string& scope, const std::string& name, bool instance) const {
    const auto hit = renamed_.find({scope, name, instance});
    return hit == renamed_.end() ? name : hit->second;
  }

  [[nodiscard]] std::string sim_name(const DutNet& net, const Visit& visit, const std::string& spice_name) const {
    if (visit.uses.empty()) {
      const auto port = std::find(s_.ports.begin(), s_.ports.end(), net.name);
      if (port != s_.ports.end()) {
        return port_node(static_cast<std::size_t>(port - s_.ports.begin()));
      }
    }
    if (s_.globals.contains(ascii_lower(net.name)) || net.name == "0") {
      return ascii_lower(net.name);
    }
    return visit.path + ascii_lower(spice_name);
  }

  /// "Port net": the testbench node a DUT port is bound to.
  [[nodiscard]] std::string port_node(std::size_t index) const {
    const std::string& port = s_.ports[index];
    const auto bound = std::find_if(tb_.bindings.begin(), tb_.bindings.end(),
                                    [&](const PortBinding& b) { return b.port == port; });
    if (bound != tb_.bindings.end()) {
      return ascii_lower(bound->node);
    }
    return "nc_" + ascii_lower(name_in(dut_scope(), port, false));
  }

  /// D4: the layout name is the naming rule at the entry's point, never a
  /// string taken from the netlist.
  std::string layout_name(const DutNet& net, const std::optional<LayoutPoint>& point, const NodeHint& hint) {
    if (!point) {
      warn("net " + net.name + ": the netlister's map has no layout point");
      return {};
    }
    auto name = backend_.layout_name(tb_.dut.name, *point, hint);
    if (name.ok()) {
      return std::move(name).value();
    }
    warn("net " + net.name + ": no layout name (" + name.error().text + ")");
    return {};
  }

  /// "Net name map": the `rnode` network nodes `<net>.<suffix>` of a net in
  /// mode rc that the netlister's map does not list carry the net's layout
  /// name and point.
  void add_rnodes(const DutNet& net, const Visit& visit, const std::string& layout, const LayoutPoint& point) {
    const auto dotted = s_.dotted.find(visit.scope);
    if (dotted == s_.dotted.end()) {
      return;
    }
    const auto words = dotted->second.by_parent.find(net.name);
    if (words == dotted->second.by_parent.end()) {
      return;
    }
    for (const std::string& word : words->second) {
      if (map_names_.contains(word)) {
        continue;
      }
      const std::string spice_name = name_in(visit.scope, word, false);
      count_ += 1;
      entries_.push_back(NetNameEntry{layout, spice_name, visit.path + ascii_lower(spice_name), point, spice_name});
    }
  }

  /// The point of node `name` of the DUT section; nullptr without one.
  [[nodiscard]] const LayoutPoint* dut_point(const std::string& name) const {
    const auto section = sections_.find(dut_scope());
    if (section == sections_.end()) {
      return nullptr;
    }
    const auto net = section->second.by_name.find(name);
    return net == section->second.by_name.end() || !net->second->point ? nullptr : &*net->second->point;
  }

  /// The ends of a DUT-level resistor whose two nodes have map points.
  [[nodiscard]] std::optional<SegmentEnds> ends_of(const DutResistor& r) const {
    if (scope_of(r.section) != dut_scope()) {
      return std::nullopt;
    }
    const LayoutPoint* a = dut_point(r.node1);
    const LayoutPoint* b = dut_point(r.node2);
    if (a == nullptr || b == nullptr) {
      return std::nullopt;
    }
    return SegmentEnds{*a, *b};
  }

  void add_segments(const std::vector<std::pair<const DutResistor*, SegmentEnds>>& group,
                    std::vector<ResistorSegment>& out) const {
    std::vector<SegmentEnds> ends;
    for (const auto& [resistor, end] : group) {
      ends.push_back(end);
    }
    const auto sizes = backend_.segments(tb_.dut.name, ends.front().a, NodeHint{{}, {ends.front().b}}, ends);
    if (!sizes.ok() || sizes.value().size() != group.size()) {
      return;
    }
    for (std::size_t i = 0; i < group.size(); ++i) {
      const SegmentSize& size = sizes.value()[i];
      out.push_back(ResistorSegment{name_in(dut_scope(), group[i].first->name, true), size.width_um, size.thickness_um});
    }
  }

  void warn(std::string text) { out_.diagnostics.push_back(diag::make("SIM-DECK-020", std::move(text))); }

  /// How many further rnodes the naming of a killed net's rnodes checks.
  static constexpr std::size_t kAlsoOn = 2;

  const Testbench& tb_;
  const Structure& s_;
  const LayoutBackend& backend_;
  std::size_t limit_;
  PreparedDeck& out_;
  std::map<std::tuple<std::string, std::string, bool>, std::string> renamed_;
  std::map<std::string, SectionNets> sections_;
  std::set<std::string> map_names_;
  std::set<std::string> emitted_globals_;
  std::vector<NetNameEntry> entries_;
  std::size_t count_ = 0;
};

bool mismatch_mode(const Testbench& tb) {
  return tb.extras && tb.extras->monte_carlo && tb.extras->monte_carlo->mode != McMode::process;
}

LayoutRequest request_of(const Testbench& tb, const DeckContext& context, const spice::SpiceSettings& user) {
  const LayoutDutOptions options = tb.extras ? tb.extras->layout : LayoutDutOptions{};
  return LayoutRequest{tb.dut.name, simulation_settings(user, tb.dut.parasitics, options.cthresh), tb.dut.parasitics,
                       options.reuse, context.magic_compat};
}

/// Hook R2 (m10-reliability): the post-processor replaces the DUT lines and
/// adds its entries to the map.
diag::Status post_process(const DutPostProcessor& processor, std::vector<std::string>& lines, NetNameMap& names) {
  auto replaced = processor(lines, names);
  if (!replaced.ok()) {
    return replaced.error();
  }
  std::vector<NetNameEntry> entries{names.entries().begin(), names.entries().end()};
  entries.insert(entries.end(), replaced.value().entries.begin(), replaced.value().entries.end());
  std::vector<ResistorSegment> segments{names.segments().begin(), names.segments().end()};
  names = NetNameMap(std::move(entries), std::move(segments));
  lines = std::move(replaced.value().lines);
  return diag::Done{};
}

/// The deck from the backend's netlist: renames, mismatch flag, map and
/// composition (and hook R2's post-processor when the context has one).
diag::Outcome<PreparedDeck> compose_layout(const Testbench& tb, const DeckContext& context, const LayoutRequest& request,
                                           DutNetlist dut, const LayoutBackend& backend) {
  PreparedDeck out;
  out.dut = tb.dut.name;
  out.diagnostics = std::move(dut.diagnostics);
  if (request.reuse) {
    out.diagnostics.push_back(diag::make("SIM-DECK-019", "Simulating stale extraction of " + tb.dut.name));
  }
  std::vector<std::string> lines = without_end(split_text(dut.text));
  const std::string subckt = tb.subckt.empty() ? tb.dut.name : tb.subckt;
  const std::optional<Structure> structure = structure_of(cards_of(lines), subckt);
  if (!structure) {
    return diag::make("SIM-DECK-013", "subcircuit " + subckt + " is not defined in the netlist of layout " + tb.dut.name);
  }
  const std::vector<Rename> renames = rename_case_collisions(lines);
  for (const Rename& r : renames) {
    out.diagnostics.push_back(diag::make("SIM-DECK-018", std::string{"Renamed "} + (r.instance ? "instance " : "node ") +
                                                             r.from + " to " + r.to + " (case collision)"));
  }
  if (mismatch_mode(tb)) {
    (void)add_mismatch_flag(lines);
  }
  MapBuilder map(tb, *structure, renames, backend, context.limits.max_map_entries, out);
  const bool rc = request.mode == ParasiticMode::rc;
  if (diag::Status built = map.build(dut, rc); !built.ok()) {
    return built.error();
  }
  std::vector<ResistorSegment> segments = rc ? map.segments(dut.resistors) : std::vector<ResistorSegment>{};
  out.names = NetNameMap(map.take(), std::move(segments));
  if (context.dut_post_processor) {
    if (diag::Status replaced = post_process(context.dut_post_processor, lines, out.names); !replaced.ok()) {
      return replaced.error();
    }
  }
  Testbench composed = tb;
  composed.subckt = structure->subckt;
  return compose_dut(composed, DutText{std::move(lines), structure->ports, map.port_nodes()}, std::move(out),
                     context.limits);
}

}  // namespace

spice::SpiceSettings simulation_settings(spice::SpiceSettings user, ParasiticMode mode, std::optional<double> cthresh) {
  user.format = spice::Dialect::ngspice;
  user.hierarchy = true;
  user.subckt_top = spice::TopSubckt::on;
  user.subckt_descend = true;
  user.scale = false;
  user.renumber = false;
  user.global = true;
  user.blackbox = false;
  user.merge = spice::MergeMode::none;
  user.shorts = spice::ShortMode::resistor;
  user.cthresh = mode == ParasiticMode::none ? std::numeric_limits<double>::infinity() : cthresh.value_or(0.0);
  user.extresist = mode == ParasiticMode::rc;
  return user;
}

std::vector<Rename> rename_case_collisions(std::vector<std::string>& lines) {
  std::vector<Card> cards = cards_of(lines);
  std::map<std::string, Scope> scopes = reserve_names(cards);
  std::vector<Rename> renames;
  std::map<std::size_t, const Card*> changed;
  for (Card& card : cards) {
    if (rename_card(card, scopes[card.scope], renames)) {
      changed.emplace(card.first, &card);
    }
  }
  if (!changed.empty()) {
    lines = rewrite(lines, changed);
  }
  return renames;
}

std::size_t add_mismatch_flag(std::vector<std::string>& lines) {
  std::size_t count = 0;
  for (const Card& card : cards_of(lines)) {
    const std::size_t model = mos_model(card.words);
    if (model == 0 || !is_sg13_mos(card.words[model]) || has_mm_ok(card.words)) {
      continue;
    }
    lines[card.last] += " mm_ok=1";
    ++count;
  }
  return count;
}

diag::Outcome<PreparedDeck> prepare_layout(const Testbench& tb, const DeckContext& context,
                                           const LayoutBackend& backend) {
  if (diag::Status limits = check_limits(context.limits); !limits.ok()) {
    return limits.error();
  }
  const spice::SpiceSettings user = context.editor != nullptr ? context.editor->netlist.spice : spice::SpiceSettings{};
  const LayoutRequest request = request_of(tb, context, user);
  auto netlist = backend.netlist(request);
  if (!netlist.ok()) {
    return netlist.error();
  }
  if (netlist.value().text.size() > context.limits.max_deck_bytes) {
    return diag::make("SIM-DECK-003", "prepared deck larger than the limit of " +
                                          std::to_string(context.limits.max_deck_bytes) + " bytes in " + tb.dut.name);
  }
  return compose_layout(tb, context, request, std::move(netlist.value()), backend);
}

}  // namespace hefesto::sim::deck

namespace hefesto::sim {

diag::Outcome<PreparedDeck> prepare_layout(const Testbench& testbench, const DeckContext& context) {
  if (context.editor == nullptr || context.files == nullptr) {
    return diag::make("SIM-DECK-013", "a layout source needs the editor and a file system");
  }
  return deck::prepare_layout(testbench, context, deck::layout_backend(context));
}

}  // namespace hefesto::sim
