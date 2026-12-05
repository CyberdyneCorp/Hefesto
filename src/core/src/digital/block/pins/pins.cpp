// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The LEF summary of a block and its pin mapping (block/pins/pins.hpp;
// Q-DIGITAL-6). scan_lef is a tolerant token scanner over the MACRO, PIN,
// PORT and OBS statements a hardened block's LEF holds; every other section
// is skipped to its END. It never builds cells (block/rep does, through the
// lef-read engine), so it reads no magic-compat setting.
//
// Owner: IMPORT.

#include "hefesto/digital/block/pins/pins.hpp"

#include <algorithm>
#include <array>
#include <optional>
#include <string>
#include <utility>

#include "hefesto/digital/codes.hpp"

namespace hefesto::digital {

namespace {

constexpr std::int64_t kPicoPerMicron = 1'000'000;

// Whitespace-separated LEF tokens; `#` comments to the end of the line;
// a double-quoted string is one token (quotes kept).
class Tokens {
 public:
  explicit Tokens(std::string_view text) : text_(text) {}

  std::optional<std::string_view> next() {
    skip_blank();
    if (pos_ >= text_.size()) {
      return std::nullopt;
    }
    const std::size_t start = pos_;
    if (text_[pos_] == '"') {
      const std::size_t close = text_.find('"', pos_ + 1);
      pos_ = close == std::string_view::npos ? text_.size() : close + 1;
    } else {
      while (pos_ < text_.size() && !is_space(text_[pos_])) {
        ++pos_;
      }
    }
    return text_.substr(start, pos_ - start);
  }

  /// Skips to the token after the next `;`.
  void skip_statement() {
    for (auto t = next(); t && *t != ";"; t = next()) {
    }
  }

  /// Skips to the token after `END <name>`.
  void skip_section(std::string_view name) {
    for (auto t = next(); t; t = next()) {
      if (*t == "END") {
        auto n = next();
        if (!n || *n == name) {
          return;
        }
      }
    }
  }

 private:
  static bool is_space(char c) noexcept { return c == ' ' || c == '\t' || c == '\n' || c == '\r' || c == '\f'; }

  void skip_blank() {
    while (pos_ < text_.size()) {
      if (is_space(text_[pos_])) {
        ++pos_;
      } else if (text_[pos_] == '#') {
        const std::size_t eol = text_.find('\n', pos_);
        pos_ = eol == std::string_view::npos ? text_.size() : eol;
      } else {
        return;
      }
    }
  }

  std::string_view text_;
  std::size_t pos_ = 0;
};

// A LEF decimal in picometres (six fractional digits; more are cut).
std::optional<std::int64_t> picometres(std::string_view text) {
  bool negative = false;
  if (!text.empty() && (text.front() == '-' || text.front() == '+')) {
    negative = text.front() == '-';
    text.remove_prefix(1);
  }
  const auto dot = text.find('.');
  const std::string_view whole = text.substr(0, dot);
  const std::string_view frac = dot == std::string_view::npos ? std::string_view{} : text.substr(dot + 1);
  if ((whole.empty() && frac.empty()) || whole.size() > 12) {
    return std::nullopt;
  }
  const auto all_digits = [](std::string_view s) {
    return std::all_of(s.begin(), s.end(), [](char c) { return c >= '0' && c <= '9'; });
  };
  if (!all_digits(whole) || !all_digits(frac)) {
    return std::nullopt;
  }
  std::int64_t value = 0;
  for (const char c : whole) {
    value = value * 10 + (c - '0');
  }
  std::int64_t fraction = 0;
  std::int64_t scale = kPicoPerMicron;
  for (std::size_t i = 0; i < frac.size() && i < 6; ++i) {
    scale /= 10;
    fraction += (frac[i] - '0') * scale;
  }
  value = value * kPicoPerMicron + fraction;
  return negative ? -value : value;
}

PinDirection parse_direction(std::string_view word, Tokens& tokens) {
  if (word == "INPUT") {
    return PinDirection::input;
  }
  if (word == "INOUT") {
    return PinDirection::inout;
  }
  if (word == "FEEDTHRU") {
    return PinDirection::feedthru;
  }
  if (word == "OUTPUT") {
    auto next = tokens.next();
    if (next && *next == "TRISTATE") {
      return PinDirection::output_tristate;
    }
    return PinDirection::output;  // `next` was the `;`
  }
  return PinDirection::none;
}

PinUse parse_use(std::string_view word) {
  constexpr std::array<std::pair<std::string_view, PinUse>, 5> kUses{{{"SIGNAL", PinUse::signal},
                                                                      {"POWER", PinUse::power},
                                                                      {"GROUND", PinUse::ground},
                                                                      {"CLOCK", PinUse::clock},
                                                                      {"ANALOG", PinUse::analog}}};
  for (const auto& [name, use] : kUses) {
    if (word == name) {
      return use;
    }
  }
  return PinUse::none;
}

// RECT [MASK n] x1 y1 x2 y2 ;
std::optional<PicoRect> read_rect(Tokens& tokens) {
  std::array<std::int64_t, 4> v{};
  std::size_t n = 0;
  for (auto t = tokens.next(); t && *t != ";"; t = tokens.next()) {
    if (*t == "MASK") {
      (void)tokens.next();
      continue;
    }
    const auto value = picometres(*t);
    if (value && n < v.size()) {
      v[n++] = *value;
    }
  }
  if (n != v.size()) {
    return std::nullopt;
  }
  return PicoRect{std::min(v[0], v[2]), std::min(v[1], v[3]), std::max(v[0], v[2]), std::max(v[1], v[3])};
}

// The geometry statements of a PORT or OBS block, to its bare END.
void read_geometry(Tokens& tokens, std::vector<LefShape>& shapes) {
  std::string layer;
  for (auto t = tokens.next(); t && *t != "END"; t = tokens.next()) {
    if (*t == "LAYER") {
      auto name = tokens.next();
      layer = name ? std::string{*name} : std::string{};
      tokens.skip_statement();
    } else if (*t == "RECT") {
      if (auto rect = read_rect(tokens)) {
        shapes.push_back(LefShape{layer, *rect});
      }
    } else if (*t != ";") {
      tokens.skip_statement();
    }
  }
}

// One statement of a PIN section; false at `END <pin>`.
bool read_pin_statement(Tokens& tokens, std::string_view word, LefPin& pin) {
  if (word == "END") {
    (void)tokens.next();
    return false;
  }
  if (word == "DIRECTION") {
    auto value = tokens.next();
    pin.direction = value ? parse_direction(*value, tokens) : PinDirection::none;
    if (pin.direction != PinDirection::output) {
      tokens.skip_statement();
    }
  } else if (word == "USE") {
    auto value = tokens.next();
    pin.use = value ? parse_use(*value) : PinUse::none;
    tokens.skip_statement();
  } else if (word == "PORT") {
    read_geometry(tokens, pin.ports);
  } else if (word != ";") {
    tokens.skip_statement();
  }
  return true;
}

LefPin read_pin(Tokens& tokens, std::string_view name) {
  LefPin pin;
  pin.name = std::string{name};
  for (auto t = tokens.next(); t; t = tokens.next()) {
    if (!read_pin_statement(tokens, *t, pin)) {
      break;
    }
  }
  return pin;
}

void read_pair(Tokens& tokens, std::int64_t& x, std::int64_t& y, bool by) {
  auto a = tokens.next();
  if (by) {
    (void)tokens.next();  // BY
  }
  auto b = tokens.next();
  x = a ? picometres(*a).value_or(0) : 0;
  y = b ? picometres(*b).value_or(0) : 0;
  tokens.skip_statement();
}

// One statement of a MACRO section; false at `END <macro>`.
diag::Outcome<bool> read_macro_statement(Tokens& tokens, std::string_view word, LefMacro& macro, std::size_t& pins,
                                         const Limits& limits) {
  if (word == "END") {
    (void)tokens.next();
    return false;
  }
  if (word == "PIN") {
    auto name = tokens.next();
    if (++pins > limits.lef_pins) {
      return diag::make(codes::kBlockLimit, "the LEF holds more than " + std::to_string(limits.lef_pins) +
                                                " pins, above the limit of " + std::to_string(limits.lef_pins) +
                                                " LEF pins per block");
    }
    macro.pins.push_back(read_pin(tokens, name ? *name : std::string_view{}));
  } else if (word == "SIZE") {
    read_pair(tokens, macro.size_x, macro.size_y, true);
    macro.has_size = true;
  } else if (word == "ORIGIN") {
    read_pair(tokens, macro.origin_x, macro.origin_y, false);
  } else if (word == "OBS") {
    read_geometry(tokens, macro.obs);
  } else if (word != ";") {
    tokens.skip_statement();
  }
  return true;
}

diag::Status read_macro(Tokens& tokens, LefMacro& macro, std::size_t& pins, const Limits& limits) {
  for (auto t = tokens.next(); t; t = tokens.next()) {
    auto more = read_macro_statement(tokens, *t, macro, pins, limits);
    if (!more) {
      return more.error();
    }
    if (!more.value()) {
      break;
    }
  }
  return diag::Done{};
}

bool is_named_section(std::string_view word) noexcept {
  constexpr std::array<std::string_view, 8> kSections{"LAYER",  "VIA",      "VIARULE", "SITE", "NONDEFAULTRULE",
                                                      "UNITS",  "PROPERTYDEFINITIONS", "SPACING"};
  return std::find(kSections.begin(), kSections.end(), word) != kSections.end();
}

std::string_view section_end_name(std::string_view word, std::string_view name) noexcept {
  return word == "UNITS" || word == "PROPERTYDEFINITIONS" || word == "SPACING" ? word : name;
}

// The text without a Verilog/DEF escape: a leading `\` and trailing blanks.
std::string_view unescaped(std::string_view name) noexcept {
  if (!name.empty() && name.front() == '\\') {
    name.remove_prefix(1);
    while (!name.empty() && (name.back() == ' ' || name.back() == '\t')) {
      name.remove_suffix(1);
    }
  }
  return name;
}

}  // namespace

std::string_view direction_name(PinDirection d) noexcept {
  switch (d) {
    case PinDirection::input:
      return "input";
    case PinDirection::output:
      return "output";
    case PinDirection::inout:
      return "inout";
    case PinDirection::feedthru:
      return "feedthru";
    case PinDirection::output_tristate:
      return "output tristate";
    case PinDirection::none:
      break;
  }
  return "";
}

std::string_view use_name(PinUse u) noexcept {
  switch (u) {
    case PinUse::signal:
      return "signal";
    case PinUse::power:
      return "power";
    case PinUse::ground:
      return "ground";
    case PinUse::clock:
      return "clock";
    case PinUse::analog:
      return "analog";
    case PinUse::none:
      break;
  }
  return "";
}

const LefPin* LefMacro::pin(std::string_view pin_name) const {
  for (const auto& p : pins) {
    if (p.name == pin_name) {
      return &p;
    }
  }
  return nullptr;
}

const LefMacro* LefSummary::macro(std::string_view name) const {
  for (const auto& m : macros) {
    if (m.name == name) {
      return &m;
    }
  }
  return nullptr;
}

namespace {

diag::Status scan_macro(Tokens& tokens, LefSummary& summary, std::size_t& pins, const Limits& limits) {
  auto name = tokens.next();
  LefMacro macro;
  macro.name = name ? std::string{*name} : std::string{};
  if (auto read = read_macro(tokens, macro, pins, limits); !read) {
    return read;
  }
  summary.macros.push_back(std::move(macro));
  return diag::Done{};
}

// Skips a named section (LAYER x ... END x) or one statement.
void skip_other(Tokens& tokens, std::string_view word) {
  if (is_named_section(word)) {
    auto name = tokens.next();
    tokens.skip_section(section_end_name(word, name ? *name : std::string_view{}));
  } else if (word != ";") {
    tokens.skip_statement();
  }
}

}  // namespace

diag::Outcome<LefSummary> scan_lef(std::string_view text, const Limits& limits) {
  LefSummary summary;
  Tokens tokens{text};
  std::size_t pins = 0;
  for (auto t = tokens.next(); t; t = tokens.next()) {
    if (*t == "MACRO") {
      if (auto read = scan_macro(tokens, summary, pins, limits); !read) {
        return read.error();
      }
    } else if (*t == "END") {
      if (auto what = tokens.next(); what && *what == "LIBRARY") {
        break;
      }
    } else {
      skip_other(tokens, *t);
    }
  }
  return summary;
}

std::string canonical_pin_name(std::string_view name) {
  std::string out{unescaped(name)};
  const auto open = out.rfind('<');
  if (open != std::string::npos && out.back() == '>' && out.find('<') == open) {
    out[open] = '[';
    out.back() = ']';
  }
  return out;
}

std::string swap_brackets(std::string_view name) {
  std::string out{name};
  const auto count = [&](char c) { return std::count(out.begin(), out.end(), c); };
  if (count('[') == 1 && count(']') == 1 && out.find('[') < out.find(']')) {
    std::replace(out.begin(), out.end(), '[', '<');
    std::replace(out.begin(), out.end(), ']', '>');
  } else if (count('<') == 1 && count('>') == 1 && out.find('<') < out.find('>')) {
    std::replace(out.begin(), out.end(), '<', '[');
    std::replace(out.begin(), out.end(), '>', ']');
  }
  return out;
}

const PinMapEntry* PinMap::find(std::string_view lef_name) const {
  for (const auto& p : pins) {
    if (p.lef_name == lef_name) {
      return &p;
    }
  }
  return nullptr;
}

namespace {

// The label naming `pin` inside one of its port rectangles, or nullptr.
const GdsLabel* label_of(const LefPin& pin, const GdsLabels& labels) {
  const std::string want = canonical_pin_name(pin.name);
  for (const GdsLabel& label : labels) {
    if (canonical_pin_name(label.text) != want) {
      continue;
    }
    const bool inside = std::any_of(pin.ports.begin(), pin.ports.end(),
                                    [&](const LefShape& s) { return s.rect.contains(label.x, label.y); });
    if (inside) {
      return &label;
    }
  }
  return nullptr;
}

}  // namespace

PinMap map_pins(const LefMacro& macro, const GdsLabels& labels, bool full) {
  PinMap map;
  int index = 0;
  for (const LefPin& pin : macro.pins) {
    PinMapEntry entry{pin.name, pin.name, ++index, pin.direction, pin.use, false};
    if (const GdsLabel* label = full ? label_of(pin, labels) : nullptr) {
      entry.port_name = label->text;
      entry.labelled = true;
    } else if (full) {
      map.warnings.push_back(diag::make(codes::kUnlabelledPin, "block " + macro.name + ": LEF pin " + pin.name +
                                                                   " has no GDS label; its port labels are made "
                                                                   "from the LEF port geometry"));
    }
    if (pin.use == PinUse::power || pin.use == PinUse::ground) {
      map.supply_pins.push_back(pin.name);
    }
    map.pins.push_back(std::move(entry));
  }
  for (const GdsLabel& label : labels) {
    const std::string name = canonical_pin_name(label.text);
    const bool named = std::any_of(macro.pins.begin(), macro.pins.end(),
                                   [&](const LefPin& p) { return canonical_pin_name(p.name) == name; });
    if (!named) {
      map.stray_labels.push_back(label.text);
    }
  }
  return map;
}

}  // namespace hefesto::digital
