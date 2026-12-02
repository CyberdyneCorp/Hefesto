// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// "Simulator vector names" (capability schematic-simulation-integration;
// design D13, M8 part: the name mapping). A net seen at a hierarchy path is
// resolved upwards while it is a port of the schematic shown at that level,
// through the session's descents (Session::edit.hierarchy) that match the
// path: the parent's connectivity (schem/net name_nets) gives the net on the
// instance's pin. The result is prefixed with the path components below the
// level reached (each starting with `x`) and lowercased.
//
// The levels may also be given (PathLevel: `schematic vector -path` walks a
// path the session has not descended along, edit walk_hierarchy_path()).
//
// Limits (recorded in tasks.md 11.1): a port of a vector instance
// (`xinv[3:0]`) is not resolved bit by bit (the name stays at its level), and
// without given levels a path that does not follow the session's descents
// is only prefixed.
//
// The same resolution gives `xschem resolved_net` (resolved_net(): case kept,
// the path prefix as written, a pin of the symbol descended through counts
// as a port), and the connectivity of one level gives the net of a pin, a
// wire or a label (pin_net(), wire_net(), single_pin_net()) for `@@<pin>`
// and the selection.
//
// Owner: SIMINT.

#include <algorithm>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <span>
#include <string>
#include <utility>
#include <vector>

#include "hefesto/schem/file/properties.hpp"
#include "hefesto/schem/file/transform.hpp"
#include "hefesto/schem/lib/symbol_cache.hpp"
#include "hefesto/schem/net/bus.hpp"
#include "hefesto/schem/net/connectivity.hpp"
#include "hefesto/schem/session.hpp"
#include "hefesto/schem/sim/annotate.hpp"
#include "hefesto/schem/sim/crossprobe.hpp"
#include "hefesto/schem/sim/deck.hpp"
#include "hefesto/schem/sym/instance.hpp"
#include "hefesto/schem/sym/symbol.hpp"
#include "hefesto/schem/sym/types.hpp"
#include "schem/sim/text.hpp"

namespace hefesto::schem {

namespace {

// The symbols of one vector_name() call: a fresh cache over the session's
// search path, as netlist(const Session&, ...) uses.
class Symbols {
 public:
  explicit Symbols(const Session& session)
      : fs_(session.files != nullptr ? *session.files : local_),
        context_{session.search_path, fs_, nullptr, session.compat == nullptr || session.compat->xschem_compat} {}

  const Symbol& of(const InstanceRecord& record, const Document& from) {
    return cache_.resolve(Reference{record.symbol}, from, context_);
  }

 private:
  platform::LocalFileSystem local_;
  platform::FileSystem& fs_;
  ResolveContext context_;
  SymbolCache cache_;
};

// The connectivity input of one instance (the reduction schem/edit makes
// for net highlighting, without parent substitution).
NetInstance net_instance(const InstanceRecord& record, const Symbol& symbol, BusBudget& budget) {
  NetInstance n;
  n.name = get_token(record.props, "name").value_or(std::string{});
  n.type = symbol_type(symbol);
  const auto ignore = get_token(record.props, "spice_ignore");
  n.ignored = symbol.placeholder || (ignore && is_true(*ignore));
  n.shorted = ignore == "short";
  if (is_naming_type(n.type) || n.type == "bus_tap") n.lab = get_token(record.props, "lab");
  auto global = get_token(record.props, "global");
  if (!global) global = get_token(symbol.property(), "global");
  n.global = global && (is_true(*global) || *global == "ground");
  n.vector_width = bus_width(n.name, &budget);
  const Placement placement{record.origin, record.rotation, record.flip};
  for (const PinIndex k : pin_order(symbol)) {
    const Pin& pin = symbol.pins[k];
    n.pins.push_back({pin.name, transform_point(placement, pin_point(pin.box)), bus_width(pin.name, &budget)});
  }
  return n;
}

struct LevelNets {
  SchematicNets nets;
  NetNaming naming;
};

LevelNets level_nets(const Document& document, Symbols& symbols) {
  LevelNets level;
  BusBudget budget;  // one connectivity pass, as one netlist run
  level.nets.bus_budget = &budget;
  for (const WireRecord& wire : document.wires) {
    const auto ignore = get_token(wire.props, "spice_ignore");
    level.nets.wires.push_back({wire.p1, wire.p2, ignore && is_true(*ignore)});
  }
  for (const InstanceRecord& record : document.instances) {
    level.nets.instances.push_back(net_instance(record, symbols.of(record, document), budget));
  }
  level.naming = name_nets(level.nets);
  level.nets.bus_budget = nullptr;
  return level;
}

const Document* document_of(const Session& session, DocumentId id) {
  const auto it = std::find_if(session.documents.begin(), session.documents.end(),
                               [id](const OpenDocument& open) { return open.id == id; });
  return it == session.documents.end() ? nullptr : &it->document;
}

bool is_port_type(std::string_view type) {
  return type == "ipin" || type == "opin" || type == "iopin";
}

bool is_port(const LevelNets& level, std::string_view net) {
  return std::any_of(level.nets.instances.begin(), level.nets.instances.end(), [net](const NetInstance& n) {
    return is_port_type(n.type) && n.lab && *n.lab == net;
  });
}

// The net on pin `pin` of the scalar instance `instance` of `parent`; empty
// when there is none (or the instance is a vector instance).
std::string net_on_pin(const LevelNets& parent, std::string_view instance, std::string_view pin) {
  for (std::size_t i = 0; i < parent.nets.instances.size() && i < parent.naming.pin_nets.size(); ++i) {
    const NetInstance& n = parent.nets.instances[i];
    if (n.name != instance || n.vector_width != 1) continue;
    for (std::size_t p = 0; p < n.pins.size() && p < parent.naming.pin_nets[i].size(); ++p) {
      if (n.pins[p].name == pin) return parent.naming.pin_nets[i][p];
    }
  }
  return {};
}

std::string without_hash(std::string net) {
  if (net.starts_with('#')) net.erase(0, 1);
  return net;
}

// The levels of the session's descents that follow `path` from the top;
// all of them, or none when the session is elsewhere.
std::vector<PathLevel> descents(const Session& session, const HierPath& path) {
  const std::vector<HierFrame>& stack = session.edit.hierarchy;
  std::vector<PathLevel> levels;
  for (std::size_t i = 0; i < path.elements.size() && i < stack.size(); ++i) {
    if (stack[i].element != path.elements[i]) break;
    const Document* parent = document_of(session, stack[i].parent);
    const Document* child = document_of(session, stack[i].child);
    if (parent == nullptr || child == nullptr) break;
    levels.push_back(PathLevel{parent, child, stack[i].instance});
  }
  if (levels.size() != path.elements.size()) levels.clear();
  return levels;
}

// Resolves `net` upwards from the level `levels.size()`; returns the level
// reached and leaves the resolved name in `net`.
class Resolver {
 public:
  /// `pins_are_ports`: a net named as a pin of the instance descended
  /// through is resolved upwards even with no port label inside
  /// (`xschem resolved_net`).
  Resolver(const Session& session, std::span<const PathLevel> levels, bool pins_are_ports = false)
      : symbols_(session), levels_(levels), pins_are_ports_(pins_are_ports) {}

  std::size_t resolve(std::string& net) {
    std::size_t level = levels_.size();
    if (level > 0 && levels_.back().child != nullptr) (void)nets(*levels_.back().child);
    while (level > 0 && !global(net)) {
      const PathLevel& frame = levels_[level - 1];
      if (frame.parent == nullptr || frame.child == nullptr) break;
      std::optional<std::string> up = step(*frame.parent, *frame.child, frame, net);
      if (!up) break;
      net = std::move(*up);
      --level;
    }
    return level;
  }

  [[nodiscard]] bool global(std::string_view net) const { return net == "0" || globals_.contains(std::string{net}); }

 private:
  // The parent-level name of `net` (rule 2), or nullopt when it stays.
  std::optional<std::string> step(const Document& parent, const Document& child, const PathLevel& frame,
                                  const std::string& net) {
    if (net.starts_with('@')) return attribute(parent, frame.instance, net.substr(1));
    const LevelNets& inside = nets(child);
    if (!pins_are_ports_ && !is_port(inside, net)) return std::nullopt;
    const std::string outside = without_hash(net_on_pin(nets(parent), frame.instance, net));
    return outside.empty() ? std::nullopt : std::optional<std::string>{outside};
  }

  static std::optional<std::string> attribute(const Document& parent, std::string_view instance,
                                              std::string_view key) {
    for (const InstanceRecord& record : parent.instances) {
      if (get_token(record.props, "name") == instance) return get_token(record.props, key);
    }
    return std::nullopt;
  }

  const LevelNets& nets(const Document& document) {
    auto [it, added] = cache_.try_emplace(&document);
    if (added) {
      it->second = level_nets(document, symbols_);
      globals_.insert(it->second.naming.globals.begin(), it->second.naming.globals.end());
    }
    return it->second;
  }

  Symbols symbols_;
  std::span<const PathLevel> levels_;
  bool pins_are_ports_ = false;
  std::map<const Document*, LevelNets> cache_;
  std::set<std::string> globals_;
};

// Rule 3: the path components below `level`, each starting with `x`, each
// followed by `.`.
std::string prefix(const HierPath& path, std::size_t level) {
  std::string out;
  for (std::size_t i = 0; i < level && i < path.elements.size(); ++i) {
    const std::string& element = path.elements[i];
    if (element.empty() || (element.front() != 'x' && element.front() != 'X')) out += 'x';
    out += element + '.';
  }
  return out;
}

}  // namespace

std::string vector_name(const Session& session, const HierPath& path, std::string_view net) {
  return vector_name(session, path, net, descents(session, path));
}

std::string vector_name(const Session& session, const HierPath& path, std::string_view net,
                        std::span<const PathLevel> levels) {
  std::string name{net};
  const bool resolvable = !levels.empty() && levels.size() == path.elements.size();
  Resolver resolver(session, resolvable ? levels : std::span<const PathLevel>{});
  const std::size_t level = resolvable ? resolver.resolve(name) : path.elements.size();
  if (resolver.global(name)) return sim_text::lower(name);
  return sim_text::lower(prefix(path, level) + without_hash(name));
}

std::string device_vector_name(const HierPath& path, std::string_view device) {
  return sim_text::lower(prefix(path, path.elements.size()) + std::string{device});
}

std::string resolved_net(const Session& session, const HierPath& path, std::string_view net) {
  std::string name{net};
  const std::vector<PathLevel> levels = descents(session, path);
  const bool resolvable = !levels.empty();
  Resolver resolver(session, levels, true);
  const std::size_t level = resolvable ? resolver.resolve(name) : path.elements.size();
  if (resolver.global(name)) return name;
  std::string out;
  for (std::size_t i = 0; i < level && i < path.elements.size(); ++i) out += path.elements[i] + '.';
  return out + without_hash(name);
}

std::function<std::string(std::size_t)> pin_net_lookup(const Session& session, const Document& document,
                                                       std::size_t instance) {
  // Built on the first call: the symbols read and the level's connectivity.
  struct State {
    std::unique_ptr<Symbols> symbols;
    std::vector<PinIndex> order;
    std::vector<std::string> nets;  // the instance's pin nets, in pin order
  };
  auto state = std::make_shared<State>();
  return [&session, &document, instance, state](std::size_t pin) -> std::string {
    if (instance >= document.instances.size()) return {};
    if (!state->symbols) {
      state->symbols = std::make_unique<Symbols>(session);
      state->order = pin_order(state->symbols->of(document.instances[instance], document));
      LevelNets level = level_nets(document, *state->symbols);
      if (instance < level.naming.pin_nets.size()) state->nets = std::move(level.naming.pin_nets[instance]);
    }
    const auto at = std::find(state->order.begin(), state->order.end(), pin);
    const auto position = static_cast<std::size_t>(at - state->order.begin());
    if (at == state->order.end() || position >= state->nets.size()) return {};
    return without_hash(state->nets[position]);
  };
}

std::string pin_net(const Session& session, const Document& document, std::size_t instance, std::size_t pin) {
  return pin_net_lookup(session, document, instance)(pin);
}

std::string wire_net(const Session& session, const Document& document, std::size_t wire) {
  if (wire >= document.wires.size()) return {};
  Symbols symbols(session);
  const LevelNets level = level_nets(document, symbols);
  return wire < level.naming.wire_nets.size() ? without_hash(level.naming.wire_nets[wire]) : std::string{};
}

std::string single_pin_net(const Session& session, const Document& document, std::size_t instance) {
  if (instance >= document.instances.size()) return {};
  Symbols symbols(session);
  // A label or a port only (not a noconn, probe or other one-pin symbol).
  if (!is_naming_type(symbol_type(symbols.of(document.instances[instance], document)))) return {};
  const LevelNets level = level_nets(document, symbols);
  const auto& nets = level.naming.pin_nets;
  if (instance >= nets.size() || nets[instance].size() != 1) return {};
  return without_hash(nets[instance].front());
}

// M9 R7 (task 16.2): the scope of an instance's `spice_get_*` tokens.
SpiceGetScope spice_get_scope(const Session& session, const HierPath& path, const Document& document,
                              std::size_t instance) {
  SpiceGetScope scope;
  if (instance >= document.instances.size()) return scope;
  const InstanceRecord& record = document.instances[instance];
  Symbols symbols(session);
  const Symbol& symbol = symbols.of(record, document);
  const std::string name = get_token(record.props, "name").value_or(std::string{});
  const std::string spice_prefix = instance_attribute(record.props, symbol, "spiceprefix").value_or(std::string{});
  scope.device = device_vector_name(path, spice_prefix + name);
  HierPath inside = path;
  inside.elements.push_back(name);
  scope.inside = sim_text::lower(prefix(inside, inside.elements.size()));
  const auto nets = pin_net_lookup(session, document, instance);
  for (const PinIndex k : pin_order(symbol)) {
    const std::string net = nets(k);
    scope.pin_nets.push_back(net.empty() ? std::string{} : vector_name(session, path, net));
  }
  return scope;
}

// M9 R7 (task 16.2): the names of one level, for vector_net().
LevelNames level_names(const Session& session, const Document& document) {
  LevelNames names;
  for (const InstanceRecord& record : document.instances) {
    names.instances.push_back(get_token(record.props, "name").value_or(std::string{}));
  }
  Symbols symbols(session);
  const LevelNets level = level_nets(document, symbols);
  std::set<std::string> nets;
  for (const std::string& net : level.naming.wire_nets) nets.insert(without_hash(net));
  for (const std::vector<std::string>& pins : level.naming.pin_nets) {
    for (const std::string& net : pins) nets.insert(without_hash(net));
  }
  nets.erase(std::string{});
  names.nets.assign(nets.begin(), nets.end());
  return names;
}

}  // namespace hefesto::schem
