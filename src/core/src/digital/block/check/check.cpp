// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The GDS structure scan and the consistency checks of a block's views
// (block/check/check.hpp; Q-DIGITAL-6, -16). scan_gds walks the records once
// (no seek), hashing each structure's record bytes from BGNSTR to ENDSTR and
// keeping what the checks and the pin mapping need: references, the box of
// the structure's own shapes and its text labels. Netlist names and ports
// come from small tolerant scanners (block/check/netlist.cpp); they only
// inform warnings.
//
// Owner: IMPORT.

#include "hefesto/digital/block/check/check.hpp"

#include <algorithm>
#include <cmath>
#include <map>
#include <set>
#include <string>
#include <utility>

#include "hefesto/digital/codes.hpp"
#include "hefesto/gds/stream/records.hpp"
#include "hefesto/gds/stream/values.hpp"
#include "hefesto/pdk/sha256.hpp"

namespace hefesto::digital {

namespace {

using gds::RecordType;

constexpr std::uint8_t type_of(RecordType t) noexcept {
  return static_cast<std::uint8_t>(t);
}

bool is_element_start(std::uint8_t type) noexcept {
  return type == type_of(RecordType::boundary) || type == type_of(RecordType::box) ||
         type == type_of(RecordType::path) || type == type_of(RecordType::text) ||
         type == type_of(RecordType::sref) || type == type_of(RecordType::aref);
}

bool is_reference(std::uint8_t type) noexcept {
  return type == type_of(RecordType::sref) || type == type_of(RecordType::aref);
}

void extend(std::optional<PicoRect>& box, std::int64_t x0, std::int64_t y0, std::int64_t x1, std::int64_t y1) {
  if (!box) {
    box = PicoRect{x0, y0, x1, y1};
    return;
  }
  box->x0 = std::min(box->x0, x0);
  box->y0 = std::min(box->y0, y0);
  box->x1 = std::max(box->x1, x1);
  box->y1 = std::max(box->y1, y1);
}

// One database unit in picometres, clamped to [1 pm, 1 µm] so that an int32
// coordinate times the unit (and the boxes built from it) fit an int64
// whatever the UNITS record says; a missing value is 1 nm.
std::int64_t db_unit_picometres(std::optional<double> meters) {
  if (!meters) {
    return 1000;
  }
  const double pm = *meters * 1e12;
  if (!(pm >= 1.0)) {  // also NaN
    return 1;
  }
  return pm >= 1e6 ? 1'000'000 : std::llround(pm);
}

// `delta * (n - 1) / n` without overflow (an AREF's last element offset).
std::int64_t scaled_offset(std::int64_t delta, std::int32_t n) {
  return static_cast<std::int64_t>(static_cast<long double>(delta) * (n - 1) / n);
}

// The element being read.
struct Element {
  std::uint8_t kind = 0;
  int layer = 0;
  std::int32_t width = 0;
  std::vector<std::int32_t> xy;
  std::string text;
  GdsRef ref;
};

class Scanner {
 public:
  explicit Scanner(std::size_t max_references) : max_references_(max_references) {}

  GdsSummary summary;

  /// True once more references than the limit were seen (the rest are dropped).
  [[nodiscard]] bool over_limit() const noexcept { return over_limit_; }

  void record(const gds::Record& r) {
    if (r.type == type_of(RecordType::units)) {
      const auto meters = gds::r8_at(r.data, 1);
      summary.db_unit_pm = db_unit_picometres(meters);
      return;
    }
    if (r.type == type_of(RecordType::bgnstr)) {
      summary.structures.emplace_back();
      in_structure_ = true;
      summary.structures.back().begin = r.offset;
      hash_ = pdk::Sha256{};
    }
    if (in_structure_) {
      hash(r);
      structure_record(r);
    }
  }

 private:
  GdsStructure& current() { return summary.structures.back(); }

  void hash(const gds::Record& r) {
    const std::size_t length = r.data.size() + 4;
    const std::string header{static_cast<char>((length >> 8U) & 0xFFU), static_cast<char>(length & 0xFFU),
                             static_cast<char>(r.type), static_cast<char>(r.data_type)};
    hash_.update(header);
    hash_.update(std::string_view{reinterpret_cast<const char*>(r.data.data()), r.data.size()});
  }

  void structure_record(const gds::Record& r) {
    if (r.type == type_of(RecordType::strname)) {
      current().name = gds::string_value(r.data);
    } else if (r.type == type_of(RecordType::endstr)) {
      current().end = r.offset + r.data.size() + 4;
      current().sha256 = hash_.finish_hex();
      in_structure_ = false;
    } else if (is_element_start(r.type)) {
      element_ = Element{};
      element_->kind = r.type;
    } else if (r.type == type_of(RecordType::endel)) {
      end_element();
    } else if (element_) {
      element_field(r);
    }
  }

  void element_field(const gds::Record& r);
  void end_element();

  std::size_t max_references_;
  bool over_limit_ = false;
  bool in_structure_ = false;
  pdk::Sha256 hash_;
  std::optional<Element> element_;
};

void Scanner::element_field(const gds::Record& r) {
  Element& e = *element_;
  const auto type = r.type;
  if (type == type_of(RecordType::layer)) {
    e.layer = gds::i2_at(r.data, 0).value_or(0);
  } else if (type == type_of(RecordType::width)) {
    e.width = gds::i4_at(r.data, 0).value_or(0);
  } else if (type == type_of(RecordType::xy)) {
    e.xy = gds::i4_values(r.data);
  } else if (type == type_of(RecordType::string)) {
    e.text = gds::string_value(r.data);
  } else if (type == type_of(RecordType::sname)) {
    e.ref.child = gds::string_value(r.data);
  } else if (type == type_of(RecordType::strans)) {
    e.ref.reflect = (static_cast<std::uint16_t>(gds::i2_at(r.data, 0).value_or(0)) & 0x8000U) != 0;
  } else if (type == type_of(RecordType::angle)) {
    const double turns = gds::r8_at(r.data, 0).value_or(0.0) / 90.0;
    e.ref.quarter_turns = std::isfinite(turns) && std::abs(turns) < 1e6 ? static_cast<int>(std::lround(turns) % 4) : 0;
  } else if (type == type_of(RecordType::colrow)) {
    const auto v = gds::i2_values(r.data);
    e.ref.cols = !v.empty() ? std::max<std::int32_t>(1, v[0]) : 1;
    e.ref.rows = v.size() > 1 ? std::max<std::int32_t>(1, v[1]) : 1;
  }
}

void Scanner::end_element() {
  if (!element_) {
    return;
  }
  Element& e = *element_;
  const std::int64_t unit = summary.db_unit_pm;
  if (is_reference(e.kind) && summary.refs.size() >= max_references_) {
    over_limit_ = true;
  } else if (is_reference(e.kind)) {
    current().children.push_back(e.ref.child);
    e.ref.parent = current().name;
    e.ref.xy = std::move(e.xy);
    summary.refs.push_back(std::move(e.ref));
  } else if (e.kind == type_of(RecordType::text)) {
    if (e.xy.size() >= 2) {
      current().labels.push_back(GdsLabel{e.text, e.xy[0] * unit, e.xy[1] * unit, e.layer});
    }
  } else {
    const std::int64_t grow = e.kind == type_of(RecordType::path) ? std::abs(std::int64_t{e.width}) / 2 : 0;
    for (std::size_t i = 0; i + 1 < e.xy.size(); i += 2) {
      extend(current().own_box, (e.xy[i] - grow) * unit, (e.xy[i + 1] - grow) * unit, (e.xy[i] + grow) * unit,
             (e.xy[i + 1] + grow) * unit);
    }
  }
  element_.reset();
}

// (x, y) after the reference's reflection and rotation.
std::pair<std::int64_t, std::int64_t> oriented(const GdsRef& ref, std::int64_t x, std::int64_t y) {
  if (ref.reflect) {
    y = -y;
  }
  for (int i = 0; i < (ref.quarter_turns % 4 + 4) % 4; ++i) {
    const std::int64_t t = x;
    x = -y;
    y = t;
  }
  return {x, y};
}

// The placement origins of a reference (an AREF's corner elements).
std::vector<std::pair<std::int64_t, std::int64_t>> origins(const GdsRef& ref, std::int64_t unit) {
  const std::int64_t ox = ref.xy[0] * unit;
  const std::int64_t oy = ref.xy[1] * unit;
  std::vector<std::pair<std::int64_t, std::int64_t>> out{{ox, oy}};
  if (ref.xy.size() >= 6) {
    const std::int64_t cx = scaled_offset(ref.xy[2] * unit - ox, ref.cols);
    const std::int64_t cy = scaled_offset(ref.xy[3] * unit - oy, ref.cols);
    const std::int64_t rx = scaled_offset(ref.xy[4] * unit - ox, ref.rows);
    const std::int64_t ry = scaled_offset(ref.xy[5] * unit - oy, ref.rows);
    out.insert(out.end(), {{ox + cx, oy + cy}, {ox + rx, oy + ry}, {ox + cx + rx, oy + cy + ry}});
  }
  return out;
}

// Hierarchical boxes, memoized; a reference cycle contributes nothing.
class Boxes {
 public:
  explicit Boxes(const GdsSummary& summary) : summary_(summary) {
    for (const GdsRef& ref : summary.refs) {
      by_parent_[ref.parent].push_back(&ref);
    }
  }

  std::optional<PicoRect> of(const std::string& name, int depth) {
    if (auto it = memo_.find(name); it != memo_.end()) {
      return it->second;
    }
    const GdsStructure* s = summary_.find(name);
    if (s == nullptr || depth > 64) {
      return std::nullopt;
    }
    memo_[name] = std::nullopt;  // a cycle back to `name` adds nothing
    std::optional<PicoRect> box = s->own_box;
    for (const GdsRef* ref : by_parent_[name]) {
      add(box, *ref, depth);
    }
    memo_[name] = box;
    return box;
  }

 private:
  void add(std::optional<PicoRect>& box, const GdsRef& ref, int depth) {
    const auto child = ref.xy.size() >= 2 ? of(ref.child, depth + 1) : std::nullopt;
    if (!child) {
      return;
    }
    for (const auto& [px, py] : origins(ref, summary_.db_unit_pm)) {
      for (const auto& [cx, cy] : {std::pair{child->x0, child->y0}, std::pair{child->x1, child->y1}}) {
        const auto [tx, ty] = oriented(ref, cx, cy);
        extend(box, px + tx, py + ty, px + tx, py + ty);
      }
    }
  }

  const GdsSummary& summary_;
  std::map<std::string, std::vector<const GdsRef*>> by_parent_;
  std::map<std::string, std::optional<PicoRect>> memo_;
};

// --- checks -------------------------------------------------------------

// Picometres as micron text without trailing zeros ("0.2", "100").
std::string microns(std::int64_t pm) {
  const bool negative = pm < 0;
  const std::uint64_t v = negative ? static_cast<std::uint64_t>(-pm) : static_cast<std::uint64_t>(pm);
  std::string frac = std::to_string(v % 1'000'000);
  frac = std::string(6 - frac.size(), '0') + frac;
  while (!frac.empty() && frac.back() == '0') {
    frac.pop_back();
  }
  return (negative ? "-" : "") + std::to_string(v / 1'000'000) + (frac.empty() ? "" : "." + frac);
}

void check_lef_macro(const CheckInputs& in, std::vector<CheckFinding>& out) {
  if (in.lef->macro(in.name) != nullptr) {
    return;
  }
  std::string names;
  for (const LefMacro& m : in.lef->macros) {
    names += (names.empty() ? "" : ", ") + m.name;
  }
  out.push_back({1, true, "the LEF has no MACRO named " + in.name + (names.empty() ? "" : " (it has " + names + ")")});
}

void check_gds_top(const CheckInputs& in, std::vector<CheckFinding>& out) {
  if (in.gds == nullptr) {
    return;
  }
  if (in.gds->find(in.name) == nullptr) {
    out.push_back({2, true, "the GDS has no structure named " + in.name});
  } else if (!in.gds->is_top(in.name)) {
    out.push_back({2, true, "the GDS structure " + in.name + " is referenced by another structure; it is not a top"});
  }
}

void check_design_names(const CheckInputs& in, std::vector<CheckFinding>& out) {
  for (const auto& [view, text] : in.texts) {
    const auto declared = declared_design(view, text);
    if (declared && *declared != in.name) {
      out.push_back({3, false, "view " + view + " declares " + *declared + ", not " + in.name});
    }
  }
}

void check_box(const CheckInputs& in, std::vector<CheckFinding>& out) {
  const LefMacro* macro = in.lef->macro(in.name);
  if (in.gds == nullptr || macro == nullptr || !macro->has_size) {
    return;
  }
  const auto box = in.gds->bbox(in.name);
  if (!box) {
    return;
  }
  const std::int64_t tolerance = in.manufacturing_grid_nm * 1000;
  const PicoRect lef{-macro->origin_x, -macro->origin_y, macro->size_x - macro->origin_x,
                     macro->size_y - macro->origin_y};
  const std::pair<std::string_view, std::int64_t> sides[] = {
      {"left", lef.x0 - box->x0}, {"bottom", lef.y0 - box->y0}, {"right", box->x1 - lef.x1}, {"top", box->y1 - lef.y1}};
  for (const auto& [side, excess] : sides) {
    if (excess > tolerance) {
      out.push_back({4, false, "the GDS extends " + microns(excess) + " \xC2\xB5m beyond the LEF box on the " +
                                   std::string{side} + " side"});
    }
  }
}

// The LEF pins of `macro` that are not in `ports` of netlist `view`, comma
// separated; the unpowered netlist `nl` has no supply ports (Q-DIGITAL-41).
std::string missing_ports(const LefMacro& macro, const std::vector<std::string>& ports, const std::string& view) {
  std::string missing;
  for (const LefPin& pin : macro.pins) {
    const bool supply = pin.use == PinUse::power || pin.use == PinUse::ground;
    if ((supply && view == "nl") || std::find(ports.begin(), ports.end(), canonical_pin_name(pin.name)) != ports.end()) {
      continue;
    }
    missing += (missing.empty() ? "" : ", ") + pin.name;
  }
  return missing;
}

void check_ports(const CheckInputs& in, std::vector<CheckFinding>& out) {
  const LefMacro* macro = in.lef->macro(in.name);
  if (macro == nullptr) {
    return;
  }
  for (const auto& [view, text] : in.texts) {
    if (view == "def") {
      continue;
    }
    const std::vector<std::string> ports = netlist_ports(view, text, in.name);
    if (ports.empty()) {
      continue;  // no module/subcircuit of that name: check 3 reports it
    }
    const std::string missing = missing_ports(*macro, ports, view);
    if (!missing.empty()) {
      out.push_back({5, false, "LEF pins " + missing + " are not ports of " + in.name + " in view " + view});
    }
  }
}

}  // namespace

const GdsStructure* GdsSummary::find(std::string_view name) const {
  for (const auto& s : structures) {
    if (s.name == name) {
      return &s;
    }
  }
  return nullptr;
}

bool GdsSummary::is_top(std::string_view name) const {
  if (find(name) == nullptr) {
    return false;
  }
  return std::none_of(refs.begin(), refs.end(), [&](const GdsRef& r) { return r.child == name; });
}

std::optional<PicoRect> GdsSummary::bbox(std::string_view name) const {
  Boxes boxes{*this};
  return boxes.of(std::string{name}, 0);
}

std::vector<std::string> GdsSummary::hierarchy(std::string_view name) const {
  std::vector<std::string> out;
  std::set<std::string, std::less<>> seen;
  std::vector<std::string> stack{std::string{name}};
  while (!stack.empty()) {
    std::string next = std::move(stack.back());
    stack.pop_back();
    const GdsStructure* s = find(next);
    if (s == nullptr || !seen.insert(next).second) {
      continue;
    }
    out.push_back(next);
    for (auto it = s->children.rbegin(); it != s->children.rend(); ++it) {
      stack.push_back(*it);
    }
  }
  return out;
}

diag::Outcome<GdsSummary> scan_gds(gds::ByteSource& source, std::size_t max_references) {
  gds::RecordReader reader{source};
  Scanner scanner{max_references};
  for (;;) {
    auto next = reader.next();
    if (!next) {
      return next.error();
    }
    if (!next.value() || next.value()->type == type_of(RecordType::endlib)) {
      break;
    }
    scanner.record(*next.value());
    if (scanner.over_limit()) {
      return diag::make(codes::kBlockLimit, "GDS reference (SREF/AREF) count exceeds the limit of " +
                                                std::to_string(max_references));
    }
  }
  auto& structures = scanner.summary.structures;
  structures.erase(std::remove_if(structures.begin(), structures.end(),
                                  [](const GdsStructure& s) { return s.sha256.empty(); }),
                   structures.end());  // a structure without ENDSTR
  return std::move(scanner.summary);
}

std::vector<CheckFinding> run_checks(const CheckInputs& inputs) {
  std::vector<CheckFinding> out;
  if (inputs.lef == nullptr) {
    return out;
  }
  check_lef_macro(inputs, out);
  check_gds_top(inputs, out);
  check_design_names(inputs, out);
  check_box(inputs, out);
  check_ports(inputs, out);
  return out;
}

std::vector<diag::Diagnostic> check_diagnostics(const std::vector<CheckFinding>& findings) {
  std::vector<diag::Diagnostic> out;
  for (const CheckFinding& f : findings) {
    const std::string_view code = f.check == 1 ? codes::kNoLefMacro : f.check == 2 ? codes::kNoGdsTop : codes::kMismatch;
    out.push_back(diag::make(code, "check " + std::to_string(f.check) + ": " + f.message));
  }
  return out;
}

}  // namespace hefesto::digital
