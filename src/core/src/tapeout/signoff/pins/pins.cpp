// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Pin and power-pin items (see hefesto/tapeout/signoff/pins/pins.hpp;
// design D10, Q-TAPEOUT-69).
//
// Owner: PINS.

#include "hefesto/tapeout/signoff/pins/pins.hpp"

#include <algorithm>
#include <charconv>
#include <cmath>
#include <deque>
#include <optional>
#include <set>
#include <string>
#include <utility>

#include "hefesto/diag/diagnostic.hpp"
#include "hefesto/gds/stream/io.hpp"
#include "hefesto/lef/lex/lexer.hpp"
#include "hefesto/lvs/net/netlist_db.hpp"
#include "hefesto/lvs/read/reader.hpp"
#include "hefesto/tapeout/signoff/structure/items.hpp"
#include "tapeout/signoff/model/decimal.hpp"
#include "tapeout/signoff/pins/codes.hpp"

namespace hefesto::tapeout::signoff {

namespace {

std::string upper(std::string_view text) {
  std::string out{text};
  std::transform(out.begin(), out.end(), out.begin(), [](unsigned char c) { return static_cast<char>(std::toupper(c)); });
  return out;
}

std::optional<double> number(std::string_view text) {
  const auto value = detail::parse_decimal(text);
  if (!value || std::fabs(*value) > 1e12) {
    return std::nullopt;
  }
  return value;
}

std::int64_t nm(double value, double per_nm) { return static_cast<std::int64_t>(std::llround(value * per_nm)); }

diag::Diagnostic over_limit(const platform::Path& path, const std::string& what) {
  return diag::make(pin_codes::kInputLimit, path.generic_string() + " " + what);
}

// A cursor over the tokens of a LEF or DEF file, lexed as they are taken
// (one token of lookahead), so a large file is never held as tokens. It
// also counts the pins and pin shapes read against kMaxPinRecords.
class Cursor {
 public:
  explicit Cursor(lef::Lexer& lexer) : lexer_(&lexer) {}
  [[nodiscard]] bool done() { return !fill(1); }
  [[nodiscard]] const std::string& peek(std::size_t ahead = 0) {
    static const std::string kEmpty;
    return fill(ahead + 1) ? buffer_[ahead] : kEmpty;
  }
  std::string take() {
    if (!fill(1)) {
      return {};
    }
    std::string t = std::move(buffer_.front());
    buffer_.pop_front();
    return t;
  }
  void skip_statement() {
    while (!done() && take() != ";") {
    }
  }
  /// Counts one pin or pin shape; false once over the limit (the cursor then ends).
  bool count_record() {
    if (++records_ > kMaxPinRecords) {
      over_ = true;
      ended_ = true;
      buffer_.clear();
    }
    return !over_;
  }
  [[nodiscard]] bool over_limit() const noexcept { return over_; }
  [[nodiscard]] const std::optional<diag::Diagnostic>& error() const noexcept { return error_; }

 private:
  bool fill(std::size_t n) {
    while (buffer_.size() < n && !ended_) {
      auto token = lexer_->next();
      if (!token.ok()) {
        error_ = token.error();
        ended_ = true;
      } else if (!token.value()) {
        ended_ = true;
      } else {
        buffer_.push_back(std::move(token.value()->text));
      }
    }
    return buffer_.size() >= n;
  }

  lef::Lexer* lexer_;
  std::deque<std::string> buffer_;
  std::optional<diag::Diagnostic> error_;
  std::size_t records_ = 0;
  bool ended_ = false;
  bool over_ = false;
};

// Opens `path` (plain or gzip) within kMaxPinFileBytes and parses it with
// `parse(cursor)`; the lexer's error or the record limit replaces the result.
template <typename Parse>
diag::Outcome<std::vector<PinRecord>> parse_file(platform::FileSystem& files, const platform::Path& path, Parse parse) {
  if (auto size = files.size(path); size.ok() && size.value() > kMaxPinFileBytes) {
    return over_limit(path, "is larger than " + std::to_string(kMaxPinFileBytes >> 20U) + " MiB");
  }
  auto source = gds::open_source(files, path);
  if (!source.ok()) {
    return diag::make(pin_codes::kUnreadable, "cannot read " + path.generic_string() + ": " + source.error().text);
  }
  lef::Lexer lexer{*source.value()};
  Cursor cursor{lexer};
  std::vector<PinRecord> pins = parse(cursor);
  if (cursor.error()) {
    return diag::make(pin_codes::kUnreadable, "cannot read " + path.generic_string() + ": " + cursor.error()->text);
  }
  if (cursor.over_limit()) {
    return over_limit(path, "has more than " + std::to_string(kMaxPinRecords) + " pins and pin shapes");
  }
  return pins;
}

// LEF: "RECT [MASK n] x1 y1 x2 y2" in microns, after the RECT keyword.
std::optional<PinShape> lef_rect(Cursor& c, const std::string& layer) {
  if (upper(c.peek()) == "MASK") {
    c.take();
    c.take();  // the mask number is not a coordinate
  }
  std::vector<double> v;
  while (!c.done() && c.peek() != ";" && v.size() < 4) {
    if (auto n = number(c.take())) {
      v.push_back(*n);
    }
  }
  if (v.size() != 4) {
    return std::nullopt;
  }
  return PinShape{layer, nm(std::min(v[0], v[2]), 1000), nm(std::min(v[1], v[3]), 1000),
                  nm(std::max(v[0], v[2]), 1000), nm(std::max(v[1], v[3]), 1000)};
}

// LEF: PIN <name> ... END <name>, with USE and PORT LAYER/RECT.
PinRecord lef_pin(Cursor& c) {
  PinRecord pin;
  pin.name = c.take();
  std::string layer;
  while (!c.done()) {
    const std::string keyword = upper(c.take());
    if (keyword == "END" && c.peek() == pin.name) {
      c.take();
      break;
    }
    if (keyword == "USE") {
      pin.use = upper(c.take());
    } else if (keyword == "LAYER") {
      layer = c.take();
    } else if (keyword == "RECT") {
      if (auto shape = lef_rect(c, layer); shape && c.count_record()) {
        pin.shapes.push_back(std::move(*shape));
      }
    }
  }
  return pin;
}

struct DefShape {
  std::string layer;
  std::array<double, 4> box{};
  std::array<double, 2> at{};
  std::string orient = "N";
};

std::array<double, 2> orient_point(double x, double y, std::string_view o) {
  if (o == "S") return {-x, -y};
  if (o == "E") return {y, -x};
  if (o == "W") return {-y, x};
  if (o == "FN") return {-x, y};
  if (o == "FS") return {x, -y};
  if (o == "FE") return {y, x};
  if (o == "FW") return {-y, -x};
  return {x, y};
}

PinShape placed(const DefShape& s, double per_nm) {
  const auto a = orient_point(s.box[0], s.box[1], s.orient);
  const auto b = orient_point(s.box[2], s.box[3], s.orient);
  return PinShape{s.layer, nm(std::min(a[0], b[0]) + s.at[0], per_nm), nm(std::min(a[1], b[1]) + s.at[1], per_nm),
                  nm(std::max(a[0], b[0]) + s.at[0], per_nm), nm(std::max(a[1], b[1]) + s.at[1], per_nm)};
}

// "( x y )" into `out`.
bool def_point(Cursor& c, double* out) {
  if (c.peek() != "(") {
    return false;
  }
  c.take();
  const auto x = number(c.take());
  const auto y = number(c.take());
  if (c.peek() == ")") {
    c.take();
  }
  if (!x || !y) {
    return false;
  }
  out[0] = *x;
  out[1] = *y;
  return true;
}

// DEF: "- <name> + NET ... + USE <u> + LAYER <l> ( x y ) ( x y ) + PLACED ( x y ) <o> ;"
PinRecord def_pin(Cursor& c, double per_nm) {
  PinRecord pin;
  pin.name = c.take();
  DefShape shape;
  bool has_shape = false;
  while (!c.done() && c.peek() != ";") {
    const std::string keyword = upper(c.take());
    if (keyword == "USE") {
      pin.use = upper(c.take());
    } else if (keyword == "LAYER") {
      shape.layer = c.take();
      has_shape = def_point(c, shape.box.data()) && def_point(c, shape.box.data() + 2);
    } else if (keyword == "PLACED" || keyword == "FIXED" || keyword == "COVER") {
      (void)def_point(c, shape.at.data());
      shape.orient = upper(c.take());
    }
  }
  c.take();  // ';'
  if (has_shape) {
    pin.shapes.push_back(placed(shape, per_nm));
  }
  return pin;
}

std::vector<PinRecord> def_pins_of(Cursor& c) {
  double per_nm = 1.0;  // DEF database units per nm: 1000 / UNITS DISTANCE MICRONS
  std::vector<PinRecord> pins;
  bool in_pins = false;
  while (!c.done()) {
    const std::string keyword = upper(c.take());
    if (keyword == "UNITS" && upper(c.peek()) == "DISTANCE") {
      c.take();
      c.take();  // MICRONS
      const auto per_micron = number(c.take());
      per_nm = per_micron && *per_micron > 0 ? 1000.0 / *per_micron : 1.0;
    } else if (keyword == "PINS") {
      in_pins = true;
      c.skip_statement();
    } else if (keyword == "END" && upper(c.peek()) == "PINS") {
      break;
    } else if (in_pins && keyword == "-" && c.count_record()) {
      pins.push_back(def_pin(c, per_nm));
    }
  }
  return pins;
}

const PinRecord* find_pin(const std::vector<PinRecord>& pins, std::string_view name) {
  const auto it = std::find_if(pins.begin(), pins.end(), [name](const PinRecord& p) { return p.name == name; });
  return it == pins.end() ? nullptr : &*it;
}

bool is_power(const ChecklistProfile& profile, const PinRecord& pin) {
  const auto& power = profile.layers.power_pins;
  return pin.use == "POWER" || pin.use == "GROUND" || std::find(power.begin(), power.end(), pin.name) != power.end();
}

bool layer_allowed(const ChecklistProfile& profile, std::string_view layer) {
  const auto& allowed = profile.layers.pin_layers;
  return allowed.empty() || std::any_of(allowed.begin(), allowed.end(), [layer](const std::string& rule) {
           const std::string_view base = std::string_view{rule}.substr(0, rule.find('.'));
           return structure::glob_match(rule, layer) || base == layer;
         });
}

void add(ItemResult& item, std::string_view code, std::string text) {
  item.messages.push_back(Message{std::string{code}, std::move(text), std::nullopt});
}

ItemResult item_of(std::string id, Result result, std::string_view code, std::string text) {
  ItemResult item;
  item.id = std::move(id);
  item.result = result;
  add(item, code, std::move(text));
  return item;
}

std::string file_name(const platform::Path& path) { return path.filename().generic_string(); }

void compare_template(ItemResult& item, const ChecklistProfile& profile, const std::vector<PinRecord>& lef,
                      const std::vector<PinRecord>& def, const PinInputs& inputs) {
  const std::string lef_name = file_name(*inputs.lef);
  for (const PinRecord& want : def) {
    const PinRecord* got = find_pin(lef, want.name);
    if (got == nullptr) {
      add(item, pin_codes::kMissing, "Pin " + want.name + " not found in " + lef_name);
    } else if (got->shapes != want.shapes) {
      add(item, pin_codes::kDimensions,
          "Port " + want.name + " has different dimensions in " + lef_name + " and " + file_name(*inputs.template_def));
    }
  }
  for (const PinRecord& have : lef) {
    if (find_pin(def, have.name) == nullptr && !is_power(profile, have)) {
      add(item, pin_codes::kExtra, "Extra pin " + have.name + " in " + lef_name + " is not in the template");
    }
    for (const PinShape& shape : have.shapes) {
      if (!layer_allowed(profile, shape.layer)) {
        add(item, pin_codes::kLayer, "Pin " + have.name + " has a shape on " + shape.layer + ", not an allowed pin layer");
      }
    }
  }
}

diag::Outcome<std::vector<std::string>> verilog_ports(platform::FileSystem& files, const platform::Path& path) {
  lvs::NetlistDb db;
  lvs::ReadOptions options;
  options.files = &files;
  auto top = lvs::read_netlist(db, lvs::Source{path.generic_string(), std::nullopt}, lvs::Format::verilog, options);
  if (!top.ok()) {
    return diag::make(pin_codes::kUnreadable, "cannot read " + path.generic_string() + ": " + top.error().text);
  }
  std::vector<std::string> ports;
  for (const auto& port : db.cells.at(top.value()).ports) {
    ports.push_back(port.name);
  }
  return ports;
}

bool is_ground(std::string_view name) {
  const std::string u = upper(name);
  return u.find("GND") != std::string::npos || u.find("VSS") != std::string::npos;
}

void check_power_pin(ItemResult& item, const std::string& pin, const std::vector<std::string>& ports,
                     const std::vector<PinRecord>& lef) {
  if (std::find(ports.begin(), ports.end(), pin) == ports.end()) {
    add(item, pin_codes::kVerilogMissing, pin + " is not a port of the Verilog top module");
  }
  const PinRecord* record = find_pin(lef, pin);
  if (record == nullptr) {
    add(item, pin_codes::kLefMissing, pin + " is not a pin of the LEF");
    return;
  }
  const std::string_view use = is_ground(pin) ? "GROUND" : "POWER";
  if (record->use != use) {
    add(item, pin_codes::kUse, pin + " does not have a corresponding 'USE " + std::string{use} + " ;'");
  }
}

}  // namespace

diag::Outcome<std::vector<PinRecord>> read_lef_pins(platform::FileSystem& files, const platform::Path& path) {
  return parse_file(files, path, [](Cursor& c) {
    std::vector<PinRecord> pins;
    while (!c.done()) {
      if (upper(c.take()) == "PIN" && c.count_record()) {
        pins.push_back(lef_pin(c));
      }
    }
    return pins;
  });
}

diag::Outcome<std::vector<PinRecord>> read_def_pins(platform::FileSystem& files, const platform::Path& path) {
  return parse_file(files, path, [](Cursor& c) { return def_pins_of(c); });
}

ItemResult check_pins(platform::FileSystem& files, const ChecklistProfile& profile, const PinInputs& inputs) {
  if (!inputs.template_def) {
    return item_of("pins", Result::not_applicable, pin_codes::kNotApplicable,
                   "not-applicable: the profile has no pin template");
  }
  if (!inputs.lef) {
    return item_of("pins", Result::fail, pin_codes::kRequiredFile, "required file not provided: LEF (-lef)");
  }
  auto def = read_def_pins(files, *inputs.template_def);
  auto lef = read_lef_pins(files, *inputs.lef);
  if (!def.ok() || !lef.ok()) {
    const auto& error = def.ok() ? lef.error() : def.error();
    return item_of("pins", Result::fail, error.code, error.text);
  }
  ItemResult item;
  item.id = "pins";
  compare_template(item, profile, lef.value(), def.value(), inputs);
  item.result = item.messages.empty() ? Result::pass : Result::fail;
  return item;
}

ItemResult check_power_pins(platform::FileSystem& files, const ChecklistProfile& profile, const PinInputs& inputs) {
  if (profile.layers.power_pins.empty()) {
    return item_of("power-pins", Result::not_applicable, pin_codes::kNotApplicable,
                   "not-applicable: the profile names no power pins");
  }
  if (!inputs.lef || !inputs.verilog) {
    return item_of("power-pins", Result::fail, pin_codes::kRequiredFile,
                   std::string{"required file not provided: "} + (!inputs.lef ? "LEF (-lef)" : "Verilog (-verilog)"));
  }
  auto lef = read_lef_pins(files, *inputs.lef);
  auto ports = verilog_ports(files, *inputs.verilog);
  if (!lef.ok() || !ports.ok()) {
    const auto& error = lef.ok() ? ports.error() : lef.error();
    return item_of("power-pins", Result::fail, error.code, error.text);
  }
  ItemResult item;
  item.id = "power-pins";
  for (const std::string& pin : profile.layers.power_pins) {
    check_power_pin(item, pin, ports.value(), lef.value());
  }
  item.result = item.messages.empty() ? Result::pass : Result::fail;
  return item;
}

PinInputs pin_inputs_for(platform::FileSystem& files, const RunRequest& request) {
  PinInputs inputs;
  inputs.lef = request.lef;
  inputs.verilog = request.verilog;
  if (request.profile.pin_template) {
    const platform::Path given{*request.profile.pin_template};
    const platform::Path in_pdk = request.pdk_root / request.pdk.variant / given;
    inputs.template_def = given.is_relative() && !request.pdk_root.empty() && files.exists(in_pdk) ? in_pdk : given;
  }
  return inputs;
}

void add_pin_evaluators(RunContext& context) {
  const auto outcome_of = [](ItemResult r) {
    ItemOutcome o;
    o.result = r.result;
    o.messages = std::move(r.messages);
    return o;
  };
  context.evaluators["pins"] = [outcome_of](ItemContext& item) {
    return outcome_of(check_pins(item.context.files, item.request.profile, pin_inputs_for(item.context.files, item.request)));
  };
  context.evaluators["power-pins"] = [outcome_of](ItemContext& item) {
    return outcome_of(
        check_power_pins(item.context.files, item.request.profile, pin_inputs_for(item.context.files, item.request)));
  };
}

}  // namespace hefesto::tapeout::signoff
