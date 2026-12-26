// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Pin matching (lvs-hierarchy "Pin matching"; lvs-reports "Pin table";
// Q-LVS-17: the results −1 and −2 are never produced; Q-LVS-23: the net
// correspondence is a local value, nothing is written after it is freed;
// Q-LVS-24: the size-1-array equivalence goes through
// placeholder_pin_equivalence, its one branch point).
//
// Owner: LVSHIER.

#include <algorithm>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

#include "hefesto/lvs/hier/hierarchy.hpp"
#include "hefesto/lvs/net/names.hpp"
#include "hefesto/lvs/report/format.hpp"

namespace hefesto::lvs {

namespace {

std::string_view normalized(std::string_view name, bool array_equivalence) {
  if (name.starts_with('\\')) {
    name.remove_prefix(1);
  }
  if (name.ends_with('!')) {
    name.remove_suffix(1);
  }
  if (array_equivalence && name.ends_with("[0]") && name.size() > 3) {
    name.remove_suffix(3);
  }
  return name;
}

}  // namespace

bool pin_names_equal(std::string_view a, std::string_view b, bool case_insensitive, bool array_equivalence) {
  return names_equal(normalized(a, array_equivalence), normalized(b, array_equivalence), case_insensitive);
}

namespace {

constexpr int kUnpaired = -1;
constexpr int kNoPinOnNet = -2;  // the partner net has no port: `(no pin, node is <net2>)`

/// The escape form of a name as names_equal() sees it: plain, `\x`, or
/// `\x ` (the escaped-name trailing space). Two case-insensitive names are
/// equal exactly when their name_key()s are equal and their forms are not
/// one of each escaped form (`\x` and `\x ` compare raw and differ).
enum class EscapeForm : char { plain = 'p', escaped = 'e', escaped_space = 's' };

EscapeForm escape_form(std::string_view name) {
  if (!name.starts_with('\\')) {
    return EscapeForm::plain;
  }
  return name.size() > 1 && name.ends_with(' ') ? EscapeForm::escaped_space : EscapeForm::escaped;
}

/// Circuit-2 ports bucketed by an exact names_equal() equivalence, each
/// bucket in port order with a cursor past its used ports: a lookup costs
/// the used ports it skips once, so a pass over every circuit-1 port is
/// linear in the two port counts (round-8 hardening of rule 2; it was
/// ports1 x ports2).
class PortNameIndex {
 public:
  explicit PortNameIndex(bool case_insensitive) : case_insensitive_(case_insensitive) {}

  /// Adds port `j` under `name` (an empty name equals nothing: skipped).
  void add(std::string_view name, std::size_t j) {
    if (!name.empty()) {
      buckets_[bucket_key(name, escape_form(name))].ports.push_back(j);
    }
  }

  /// The lowest unused port whose name equals `name`, if any.
  [[nodiscard]] std::optional<std::size_t> first_unused(std::string_view name, const std::vector<bool>& used) {
    if (name.empty()) {
      return std::nullopt;
    }
    std::optional<std::size_t> best;
    for (const EscapeForm form : compatible_forms(escape_form(name))) {
      const auto it = buckets_.find(bucket_key(name, form));
      if (it == buckets_.end()) {
        continue;
      }
      const auto j = it->second.first_unused(used);
      if (j && (!best || *j < *best)) {
        best = j;
      }
    }
    return best;
  }

 private:
  struct Bucket {
    std::vector<std::size_t> ports;
    std::size_t cursor = 0;

    std::optional<std::size_t> first_unused(const std::vector<bool>& used) {
      while (cursor < ports.size() && used[ports[cursor]]) {
        ++cursor;
      }
      return cursor < ports.size() ? std::optional<std::size_t>{ports[cursor]} : std::nullopt;
    }
  };

  [[nodiscard]] std::vector<EscapeForm> compatible_forms(EscapeForm form) const {
    if (!case_insensitive_) {
      return {EscapeForm::plain};
    }
    if (form == EscapeForm::plain) {
      return {EscapeForm::plain, EscapeForm::escaped, EscapeForm::escaped_space};
    }
    return {EscapeForm::plain, form};
  }

  /// Case-sensitive: the bytes (equality is byte equality). Insensitive:
  /// the form, then name_key().
  [[nodiscard]] std::string bucket_key(std::string_view name, EscapeForm form) const {
    if (!case_insensitive_) {
      return std::string{name};
    }
    return static_cast<char>(form) + name_key(name);
  }

  bool case_insensitive_;
  std::unordered_map<std::string, Bucket> buckets_;
};

/// Rebuilds `list` in `order`; a position past its end gets an empty value.
template <typename List>
void permute(List& list, const std::vector<std::size_t>& order) {
  List result;
  result.reserve(order.size());
  for (const auto j : order) {
    result.push_back(j < list.size() ? list[j] : typename List::value_type{});
  }
  list = std::move(result);
}

/// Device pins per net of `cell` (index NetId).
std::vector<std::size_t> device_pins(const Cell& cell) {
  std::vector<std::size_t> pins(cell.nets.size() + 1, 0);
  for (const auto& instance : cell.instances) {
    for (const NetId net : instance.connections) {
      if (net != kNoNet && net < pins.size()) {
        ++pins[net];
      }
    }
  }
  return pins;
}

std::size_t real_port_count(const Cell& cell) {
  return static_cast<std::size_t>(
      std::count_if(cell.ports.begin(), cell.ports.end(), [](const Port& p) { return !p.proxy && !p.name.empty(); }));
}

/// A new net `dummy_<n>` of `parent` for an instance's new pin, n being the
/// pin's position in the instance (its pin count with the new pin; R14-LVS-3:
/// NG-PIN-08, -09 `dummy_3` on a third pin, NG-PIN-10 `dummy_4` on a fourth),
/// or the next free n when the parent already has a net of that name (R6-23,
/// fix pass: names stay unique in both modes).
NetId add_dummy_net(Cell& parent, std::size_t pin_count) {
  std::size_t n = pin_count;
  while (parent.find_net("dummy_" + std::to_string(n)) != kNoNet) {
    ++n;
  }
  return parent.add_net("dummy_" + std::to_string(n));
}

/// Appends a port `proxy<name>` on `net` (a new net when kNoNet) to `cell`
/// and a pin to every instance of it. Each instance's new pin is on a new
/// net `dummy_<n>` of its parent (`(no pin, node is dummy_3)` in the
/// parent's pin table), so the parent's net count stays comparable.
void add_proxy(NetlistDb& db, CellId id, const std::string& name, NetId net) {
  Cell& cell = db.cells[id];
  const std::string proxy = "proxy" + name;
  if (net == kNoNet) {
    net = cell.add_net(proxy);
  }
  cell.ports.push_back(Port{proxy, net, false});
  for (CellId p = 0; p < db.cells.size(); ++p) {
    Cell& parent = db.cells[p];
    for (std::size_t k = 0; k < parent.instances.size(); ++k) {
      if (parent.instances[k].cell == id && p != id) {
        const NetId dummy = add_dummy_net(parent, cell.ports.size());
        parent.instances[k].connections.push_back(dummy);
      }
    }
  }
}

class PinMatcher {
 public:
  PinMatcher(NetlistDb& db1, CellId c1, NetlistDb& db2, CellId c2, const PinMatchInput& input)
      : db1_(db1), db2_(db2), c1_(c1), c2_(c2), in_(input) {}

  PinMatchResult run(const ColumnWidths& widths) {
    Cell& a = db1_.cells[c1_];
    Cell& b = db2_.cells[c2_];
    if (real_port_count(a) == 0 && real_port_count(b) == 0) {
      out_.result = 2;
      out_.output.push_back(OutputText{"Cells have no pins;  pin matching not needed.\n", false});
      return std::move(out_);
    }
    if (in_.empty_table) {
      return empty_table(widths);
    }
    placeholders(a, b);
    array_equivalence_ = placeholder_pin_equivalence(a, in_.netgen_compat) ||
                         placeholder_pin_equivalence(b, in_.netgen_compat);
    pins1_ = device_pins(a);
    pins2_ = device_pins(b);
    partner1_ = partners_of_second(b);
    partner_.assign(a.ports.size(), kUnpaired);
    used2_.assign(b.ports.size(), false);
    rows_.assign(a.ports.size(), std::nullopt);
    by_net_class();
    by_name();
    finish(widths);
    return std::move(out_);
  }

 private:
  /// R13-LVS-4 (netgen-compat ON): the table without rows, result 1, the
  /// ports as they are.
  PinMatchResult empty_table(const ColumnWidths& widths) {
    const Cell& a = db1_.cells[c1_];
    const Cell& b = db2_.cells[c2_];
    // netgen writes no closing divider under a table without rows.
    std::string table = pin_table(a.name, b.name, {}, widths);
    table.erase(table.rfind('\n', table.size() - 2) + 1);
    out_.output.push_back(OutputText{std::move(table), false});
    out_.output.push_back(OutputText{"Cell pin lists are equivalent.\n", false});
    for (const auto& port : a.ports) {
      out_.pins1.push_back(port.name);
    }
    for (const auto& port : b.ports) {
      out_.pins2.push_back(port.name);
    }
    return std::move(out_);
  }

  void placeholders(Cell& a, Cell& b) {
    if (in_.matching != nullptr || in_.blackbox || !(a.flags.placeholder || b.flags.placeholder)) {
      return;
    }
    // lvs-hierarchy "Placeholders", both modes (R6-19, fix pass): one line
    // for each cell that is a placeholder, circuit 1's first (NG-PDK-01,
    // NG-HIER-11, NG-PIN-07 black-box both cells, so two lines).
    for (const Cell* cell : {&a, &b}) {
      if (cell->flags.placeholder) {
        out_.output.push_back(OutputText{
            "Warning: Equate pins:  cell " + cell->name + " is a placeholder, treated as a black box.\n", false});
      }
    }
    a.flags.placeholder = true;
    b.flags.placeholder = true;
  }

  [[nodiscard]] bool disconnected(const std::vector<std::size_t>& pins, NetId net) const {
    return net == kNoNet || net >= pins.size() || pins[net] == 0;
  }

  /// The circuit-2 partner nets of each circuit-1 net (index NetId): its
  /// matched net, else, in a pair that is not equivalent, the circuit-2
  /// net in the same place of its class, in vertex order (R13-LVS-3: netgen
  /// pairs the nets of a class in order, NG-PIN-02, NG-PIN-05, NG-HIER-12).
  [[nodiscard]] std::vector<std::vector<NetId>> partner_nets(const Cell& a) const {
    std::vector<std::vector<NetId>> partners(a.nets.size() + 1);
    for (const auto& [n1, n2] : in_.matching->nets) {
      if (n1 < partners.size() && partners[n1].empty()) {
        partners[n1].push_back(n2);
      }
    }
    if (in_.classes == nullptr) {
      return partners;
    }
    for (const auto& cls : *in_.classes) {
      for (std::size_t k = 0; k < cls.first.size() && k < cls.second.size(); ++k) {
        const NetId n1 = cls.first[k];
        if (n1 < partners.size() && partners[n1].empty()) {
          partners[n1].push_back(cls.second[k]);
        }
      }
    }
    return partners;
  }

  /// Rule 1: ports on matched nets, or on the nets of their class.
  void by_net_class() {
    if (in_.matching == nullptr || in_.forced) {
      return;
    }
    const Cell& a = db1_.cells[c1_];
    const Cell& b = db2_.cells[c2_];
    const auto partners = partner_nets(a);
    ports_on_net2_.assign(b.nets.size() + 1, {});
    for (std::size_t j = 0; j < b.ports.size(); ++j) {
      if (b.ports[j].net < ports_on_net2_.size()) {
        ports_on_net2_[b.ports[j].net].push_back(j);
      }
    }
    for (std::size_t i = 0; i < a.ports.size(); ++i) {
      const NetId n1 = a.ports[i].net;
      if (n1 == kNoNet || n1 >= partners.size() || partners[n1].empty()) {
        continue;
      }
      const auto j = port_on(b, partners[n1], a.ports[i].name);
      if (!j) {
        const NetId n2 = partners[n1].front();
        partner_[i] = kNoPinOnNet;
        net2_[i] = n2;
        rows_[i] = PinRow{a.ports[i].name, "(no pin, node is " + b.net(n2).name + ")"};
        out_.result = 0;
        continue;
      }
      pair(i, *j);
      if (!names_equal(a.ports[i].name, b.ports[*j].name, in_.case_insensitive)) {
        rows_[i] = PinRow{a.ports[i].name, b.ports[*j].name + " **Mismatch**"};
        out_.result = 0;
      }
    }
  }

  /// The unused port of `b` on one of `nets` with `name`, else the unused
  /// one first in port order. Scans only the ports on `nets` (round-8
  /// hardening: it scanned every port of `b` for each circuit-1 port).
  std::optional<std::size_t> port_on(const Cell& b, const std::vector<NetId>& nets, std::string_view name) const {
    std::optional<std::size_t> first;
    for (const NetId net : nets) {
      if (net >= ports_on_net2_.size()) {
        continue;
      }
      for (const std::size_t j : ports_on_net2_[net]) {
        if (used2_[j]) {
          continue;
        }
        if (names_equal(b.ports[j].name, name, in_.case_insensitive)) {
          return j;
        }
        first = first && *first < j ? first : j;
      }
    }
    return first;
  }

  void pair(std::size_t i, std::size_t j) {
    partner_[i] = static_cast<int>(j);
    used2_[j] = true;
    rows_[i] = PinRow{db1_.cells[c1_].ports[i].name, shown_second(db2_.cells[c2_].ports[j].name)};
  }

  /// A paired circuit-2 pin's name in its row: with netgen-compat ON without
  /// its trailing `!` (R15-LVS-4; NG-PIN-04 pairs `VDD` with `VDD!` and
  /// shows `VDD` | `VDD`), OFF as it is.
  [[nodiscard]] std::string shown_second(const std::string& name) const {
    const bool strip = in_.netgen_compat && name.size() > 1 && name.ends_with('!');
    return strip ? name.substr(0, name.size() - 1) : name;
  }

  /// Whether rule 2 may pair a port without both being disconnected:
  /// forced, no partition, or two placeholders.
  [[nodiscard]] bool pairs_any_by_name() const {
    const bool placeholders = db1_.cells[c1_].flags.placeholder && db2_.cells[c2_].flags.placeholder;
    return in_.forced || in_.matching == nullptr || placeholders;
  }

  /// The three name indexes of rule 2 over the circuit-2 ports it may pair
  /// (all of them, or only the disconnected ones when pairs_any_by_name()
  /// is false), one per way a name matches:
  /// - `normalized`: pin_names_equal() (both names normalized);
  /// - `open_raw`: a disconnected port's own name, for a circuit-1
  ///   `proxy<name>`;
  /// - `proxied`: `<name>` of a circuit-2 `proxy<name>`, for a disconnected
  ///   circuit-1 port.
  struct NameIndexes {
    PortNameIndex normalized;
    PortNameIndex open_raw;
    PortNameIndex proxied;
  };

  [[nodiscard]] NameIndexes name_indexes() const {
    const Cell& b = db2_.cells[c2_];
    NameIndexes idx{PortNameIndex{in_.case_insensitive}, PortNameIndex{in_.case_insensitive},
                    PortNameIndex{in_.case_insensitive}};
    const bool any = pairs_any_by_name();
    for (std::size_t j = 0; j < b.ports.size(); ++j) {
      const bool open2 = disconnected(pins2_, b.ports[j].net);
      if (used2_[j] || !(any || open2)) {
        continue;
      }
      const std::string& name = b.ports[j].name;
      idx.normalized.add(normalized(name, array_equivalence_), j);
      if (open2) {
        idx.open_raw.add(name, j);
      }
      if (name.starts_with("proxy")) {
        idx.proxied.add(std::string_view{name}.substr(5), j);
      }
    }
    return idx;
  }

  /// The first unused circuit-2 port that rule 2 pairs with circuit-1 port
  /// `i`: the lowest index over the indexes its name may match in.
  [[nodiscard]] std::optional<std::size_t> name_partner(NameIndexes& idx, std::size_t i) const {
    const std::string& n1 = db1_.cells[c1_].ports[i].name;
    const bool open1 = disconnected(pins1_, db1_.cells[c1_].ports[i].net);
    if (!pairs_any_by_name() && !open1) {
      return std::nullopt;
    }
    std::optional<std::size_t> best = idx.normalized.first_unused(normalized(n1, array_equivalence_), used2_);
    const auto lower = [&best](std::optional<std::size_t> j) {
      if (j && (!best || *j < *best)) {
        best = j;
      }
    };
    if (n1.starts_with("proxy")) {
      lower(idx.open_raw.first_unused(std::string_view{n1}.substr(5), used2_));
    }
    if (open1) {
      lower(idx.proxied.first_unused(n1, used2_));
    }
    return best;
  }

  /// Rule 2: still-unpaired circuit-1 ports, by name. Each takes the first
  /// unused circuit-2 port in port order whose name matches (normalized
  /// names; a `proxy` prefix against a disconnected pin) and that it may
  /// pair with (forced, no partition, both disconnected, or both
  /// placeholders). Linear through name_indexes() (round-8 hardening).
  void by_name() {
    auto idx = name_indexes();
    for (std::size_t i = 0; i < partner_.size(); ++i) {
      if (partner_[i] != kUnpaired) {
        continue;
      }
      if (const auto j = name_partner(idx, i)) {
        pair(i, *j);
      }
    }
  }

  /// Rules 3 and 4, the reordering, the port connection errors and the
  /// messages.
  void finish(const ColumnWidths& widths);
  void unpaired_second(std::vector<std::size_t>& appended, std::vector<PinRow>& tail);
  [[nodiscard]] NetId partner_of_second(NetId net) const;
  [[nodiscard]] std::vector<NetId> partners_of_second(const Cell& b) const;
  void unpaired_first(std::vector<bool>& drop1);
  void reorder(const std::vector<std::size_t>& appended, const std::vector<bool>& drop1);
  void drop_pinless_instances(const std::vector<bool>& drop1);
  [[nodiscard]] std::vector<std::size_t> new_order(const std::vector<std::size_t>& appended,
                                                   const std::vector<bool>& drop1);
  void port_connection_errors();

  NetlistDb& db1_;
  NetlistDb& db2_;
  CellId c1_;
  CellId c2_;
  const PinMatchInput& in_;
  PinMatchResult out_;
  bool array_equivalence_ = false;
  std::vector<std::size_t> pins1_;
  std::vector<std::size_t> pins2_;
  std::vector<NetId> partner1_;  // circuit-2 net -> its circuit-1 partner (index NetId)
  std::vector<int> partner_;
  std::map<std::size_t, NetId> net2_;
  std::map<std::size_t, NetId> net1_;  // circuit-2 port -> partner circuit-1 net
  std::vector<bool> used2_;
  std::vector<std::vector<std::size_t>> ports_on_net2_;  // circuit-2 ports per net (index NetId), port order
  std::vector<std::optional<PinRow>> rows_;
};

/// The circuit-1 partner of each circuit-2 net (index NetId; kNoNet when
/// none), built once so that the unpaired-port pass stays linear (fix pass:
/// a scan of the matched nets per port was quadratic). The first pair of a
/// net wins, as the scan did.
std::vector<NetId> PinMatcher::partners_of_second(const Cell& b) const {
  std::vector<NetId> partner(b.nets.size() + 1, kNoNet);
  if (in_.matching == nullptr || in_.forced) {
    return partner;
  }
  for (const auto& [n1, n2] : in_.matching->nets) {
    if (n2 != kNoNet && n2 < partner.size() && partner[n2] == kNoNet) {
      partner[n2] = n1;
    }
  }
  if (in_.classes == nullptr) {
    return partner;
  }
  // R13-LVS-3: a net of a class names the circuit-1 net in its place, or
  // the class's first one past the circuit-1 nets (NG-PIN-05: `(no pin,
  // node is a)` | `b`).
  for (const auto& cls : *in_.classes) {
    for (std::size_t k = 0; k < cls.second.size() && !cls.first.empty(); ++k) {
      const NetId n2 = cls.second[k];
      if (n2 < partner.size() && partner[n2] == kNoNet) {
        partner[n2] = k < cls.first.size() ? cls.first[k] : cls.first.front();
      }
    }
  }
  return partner;
}

/// The circuit-1 partner of circuit-2 net `net`, or kNoNet.
NetId PinMatcher::partner_of_second(NetId net) const {
  return net < partner1_.size() ? partner1_[net] : kNoNet;
}

void PinMatcher::unpaired_second(std::vector<std::size_t>& appended, std::vector<PinRow>& tail) {
  const Cell& b = db2_.cells[c2_];
  // With netgen-compat ON each unpaired circuit-2 pin is listed twice when
  // each cell is a placeholder or holds no device, on every matching path:
  // a forced placeholder pair (R8-4, NG-PIN-10) and empty cells matched by
  // name without a partition (R8-13, NG-SET-09); once with OFF.
  const auto bare = [](const Cell& cell) { return cell.flags.placeholder || cell.instances.empty(); };
  const bool twice = in_.netgen_compat && bare(db1_.cells[c1_]) && bare(b);
  const auto list = [&tail, twice](const PinRow& row) {
    tail.push_back(row);
    if (twice) {
      tail.push_back(row);
    }
  };
  for (std::size_t j = 0; j < b.ports.size(); ++j) {
    if (used2_[j] || b.ports[j].proxy) {
      continue;
    }
    if (!disconnected(pins2_, b.ports[j].net)) {
      // A port whose net has a circuit-1 partner names that net
      // (NG-PIN-09; row R6-23); the circuit-1 proxy goes on it.
      const NetId partner = partner_of_second(b.ports[j].net);
      net1_[j] = partner;
      appended.push_back(j);
      list(PinRow{partner == kNoNet ? "(no matching pin)"
                                    : "(no pin, node is " + db1_.cells[c1_].net(partner).name + ")",
                  b.ports[j].name});
      out_.result = 0;
      continue;
    }
    // A disconnected port is listed and removed (reorder() leaves it out);
    // it alters the pin list only on the top pair (NG-PIN-03; row
    // R6-23), and with netgen-compat ON not on a top pair of cells without
    // devices either (R15-LVS-4, NG-PIN-04).
    list(PinRow{"(no matching pin)", b.ports[j].name});
    out_.result = in_.top && !twice ? 0 : out_.result;
  }
}

void PinMatcher::unpaired_first(std::vector<bool>& drop1) {
  const Cell& a = db1_.cells[c1_];
  for (std::size_t i = 0; i < partner_.size(); ++i) {
    if (partner_[i] != kUnpaired) {
      continue;
    }
    if (a.ports[i].proxy) {
      drop1[i] = true;  // the proxy port of a port-less cell pairs with nothing
      continue;
    }
    rows_[i] = PinRow{a.ports[i].name, "(no matching pin)"};
    if (disconnected(pins1_, a.ports[i].net)) {
      drop1[i] = true;
    } else {
      out_.result = 0;
    }
  }
}

std::vector<std::size_t> PinMatcher::new_order(const std::vector<std::size_t>& appended,
                                               const std::vector<bool>& drop1) {
  // Circuit 2's new order: the partner of each kept circuit-1 port (a proxy
  // for one that has none), then the appended circuit-2 ports, each with a
  // proxy in circuit 1.
  std::vector<std::size_t> order;
  for (std::size_t i = 0; i < partner_.size(); ++i) {
    if (drop1[i]) {
      continue;
    }
    if (partner_[i] >= 0) {
      order.push_back(static_cast<std::size_t>(partner_[i]));
      continue;
    }
    const auto net = net2_.count(i) != 0 ? net2_.at(i) : kNoNet;
    add_proxy(db2_, c2_, db1_.cells[c1_].ports[i].name, net);
    order.push_back(db2_.cells[c2_].ports.size() - 1);
  }
  for (const auto j : appended) {
    add_proxy(db1_, c1_, db2_.cells[c2_].ports[j].name, net1_.count(j) != 0 ? net1_.at(j) : kNoNet);
    order.push_back(j);
  }
  return order;
}

/// R15-LVS-5 (netgen-compat ON): when pin matching removed every port of
/// circuit 1's cell, its instances are left without pins and are removed
/// from their parents (NG-SET-09: `top` then holds `XY_inv` only, and the
/// pre-match flattens circuit 2's `blk2`). OFF keeps them.
void PinMatcher::drop_pinless_instances(const std::vector<bool>& drop1) {
  const bool dropped = std::find(drop1.begin(), drop1.end(), true) != drop1.end();
  if (!in_.netgen_compat || !dropped || !db1_.cells[c1_].ports.empty()) {
    return;
  }
  for (auto& parent : db1_.cells) {
    std::erase_if(parent.instances, [this](const Instance& instance) { return instance.cell == c1_; });
  }
}

void PinMatcher::reorder(const std::vector<std::size_t>& appended, const std::vector<bool>& drop1) {
  const auto order = new_order(appended, drop1);
  remove_ports(db1_, c1_, drop1);
  drop_pinless_instances(drop1);
  // Apply `order` to circuit 2's ports and to the pins of its instances;
  // the circuit-2 ports it leaves out (emptied by flattening, or the proxy
  // of a port-less cell) are dropped.
  permute(db2_.cells[c2_].ports, order);
  for (auto& parent : db2_.cells) {
    for (auto& instance : parent.instances) {
      if (instance.cell == c2_) {
        permute(instance.connections, order);
      }
    }
  }
}

void PinMatcher::port_connection_errors() {
  if (out_.result != 1 || in_.matching == nullptr) {
    return;
  }
  const Cell& a = db1_.cells[c1_];
  const Cell& b = db2_.cells[c2_];
  const auto ports_on = [](const Cell& cell, NetId net) {
    return static_cast<std::size_t>(
        std::count_if(cell.ports.begin(), cell.ports.end(), [net](const Port& p) { return p.net == net; }));
  };
  const auto net_line = [](const Cell& cell, NetId net, std::size_t ports) {
    return "    " + cell.net(net).name + " (" + std::to_string(cell.file) + ")" + (ports == 0 ? " (no port)" : "") +
           "\n";
  };
  std::string text;
  for (const auto& [n1, n2] : in_.matching->nets) {
    const auto p1 = ports_on(a, n1);
    const auto p2 = ports_on(b, n2);
    if (p1 != p2) {
      text += net_line(a, n1, p1) + net_line(b, n2, p2);
    }
  }
  if (!text.empty()) {
    out_.output.push_back(OutputText{"Port connection errors found:\n" + text, false});
  }
}

void PinMatcher::finish(const ColumnWidths& widths) {
  std::vector<std::size_t> appended;
  std::vector<PinRow> tail;
  unpaired_second(appended, tail);
  std::vector<bool> drop1(partner_.size(), false);
  unpaired_first(drop1);
  std::vector<PinRow> rows;
  for (std::size_t i = 0; i < rows_.size(); ++i) {
    if (rows_[i]) {
      rows.push_back(*rows_[i]);
    }
  }
  rows.insert(rows.end(), tail.begin(), tail.end());
  out_.rows = rows;
  const Cell& a = db1_.cells[c1_];
  const Cell& b = db2_.cells[c2_];
  out_.output.push_back(OutputText{pin_table(a.name, b.name, rows, widths), false});
  reorder(appended, drop1);
  port_connection_errors();
  const std::string names = db1_.cells[c1_].name + " and " + db2_.cells[c2_].name;
  out_.output.push_back(OutputText{
      out_.result == 1 ? "Cell pin lists are equivalent.\n" : "Cell pin lists for " + names + " altered to match.\n",
      false});
  for (const auto& port : db1_.cells[c1_].ports) {
    out_.pins1.push_back(port.name);
  }
  for (const auto& port : db2_.cells[c2_].ports) {
    out_.pins2.push_back(port.name);
  }
}

}  // namespace

PinMatchResult match_pins(NetlistDb& db1, CellId cell1, NetlistDb& db2, CellId cell2, const PinMatchInput& input,
                          const ColumnWidths& widths) {
  return PinMatcher{db1, cell1, db2, cell2, input}.run(widths);
}

}  // namespace hefesto::lvs
