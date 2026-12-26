// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The SPICE/CDL reader: file loop, dot cards, subcircuit definitions,
// globals, parameters, models and includes (lvs-netlist-input "SPICE
// lexical structure", "SPICE subcircuit definitions", "Globals, includes
// and parameters", "Library and black-box reads", "Input limits").
// Element cards are in spice_cards.cpp.
//
// Includes recurse once per nested file and stop at the include-depth limit
// (Q-LVS-36), so the recursion is bounded by the limit (at most 128 files).
//
// Owner: LVSREAD.

#include "lvs/read/spice_reader.hpp"

#include <algorithm>
#include <utility>
#include <vector>

#include "hefesto/diag/sink.hpp"
#include "hefesto/lvs/net/codes.hpp"
#include "hefesto/lvs/net/names.hpp"
#include "hefesto/lvs/read/codes.hpp"
#include "hefesto/lvs/report/format.hpp"
#include "hefesto/platform/file_system.hpp"
#include "lvs/read/read_common.hpp"
#include "lvs/read/spice_lexer.hpp"

namespace hefesto::lvs::spice {

namespace codes = read_codes;

namespace {

constexpr std::uint32_t kMaxReportedWarnings = 100;

char upper(char c) noexcept {
  return (c >= 'a' && c <= 'z') ? static_cast<char>(c - 'a' + 'A') : c;
}

std::optional<DeviceClass> model_class(std::string_view type) {
  const auto paren = type.find('(');
  const auto word = type.substr(0, paren);
  static constexpr std::pair<std::string_view, DeviceClass> kTypes[] = {
      {"NMOS", DeviceClass::nmos},   {"PMOS", DeviceClass::pmos},     {"PNP", DeviceClass::pnp},
      {"NPN", DeviceClass::npn},     {"D", DeviceClass::diode},       {"R", DeviceClass::resistor},
      {"C", DeviceClass::capacitor}, {"L", DeviceClass::inductor},    {"V", DeviceClass::vsource},
      {"I", DeviceClass::isource},
  };
  for (const auto& [name, device_class] : kTypes) {
    if (keyword_equal(word, name)) {
      return device_class;
    }
  }
  return std::nullopt;
}

}  // namespace

bool keyword_equal(std::string_view token, std::string_view keyword) noexcept {
  if (token.size() != keyword.size()) {
    return false;
  }
  for (std::size_t i = 0; i < token.size(); ++i) {
    if (upper(token[i]) != upper(keyword[i])) {
      return false;
    }
  }
  return true;
}

SpiceReader::SpiceReader(NetlistDb& db, const ReadOptions& options, FileNumber file, std::string top_name)
    : db_(db),
      options_(options),
      file_(file),
      top_name_(std::move(top_name)),
      case_insensitive_(!db.case_sensitive_read),
      devices_(db.instance_count()),
      first_new_cell_(static_cast<CellId>(db.cells.size())) {}

// R11-LVS-7 (A), approved 2026-12-22: with netgen-compat ON every warning
// is reported (no `Too many warnings` cap), and the `.ENDS`, parameter-list
// and self-instance warnings are followed by the line that raised them
// (NG-READ-03, -04, -07). OFF keeps the cap of 100 per file.
void SpiceReader::warn(FileState& file, std::string_view code, std::string text) {
  ++file.warnings;
  if (options_.sink == nullptr) {
    return;
  }
  if (options_.netgen_compat) {
    options_.sink->emit(error(file, code, with_line(file, code, std::move(text))));
    return;
  }
  if (file.warnings > kMaxReportedWarnings + 1) {
    return;
  }
  if (file.warnings == kMaxReportedWarnings + 1) {
    options_.sink->emit(error(file, codes::kTooManyWarnings, "Too many warnings. . . will not report any more."));
    return;
  }
  options_.sink->emit(error(file, code, std::move(text)));
}

std::string SpiceReader::with_line(const FileState& file, std::string_view code, std::string text) {
  const bool quoted = code == codes::kStrayEnds || code == codes::kMissingEnds || code == codes::kParameterMismatch ||
                      code == codes::kSelfInstance;
  if (!quoted) {
    return text;
  }
  return text + "\nline number " + std::to_string(file.line) + " = '" + file.text + "'";
}

void SpiceReader::summary(const FileState& file) {
  // R11-LVS-7 (A): netgen-compat ON prints no summary.
  if (file.warnings == 0 || options_.netgen_compat) {
    return;
  }
  note(file, codes::kSummary,
       "File " + file.name + " read with " + std::to_string(file.warnings) +
           (file.warnings == 1 ? " warning." : " warnings."));
}

void SpiceReader::note(const FileState& file, std::string_view code, std::string text) {
  if (options_.sink != nullptr) {
    options_.sink->emit(error(file, code, std::move(text)));
  }
}

diag::Diagnostic SpiceReader::error(const FileState& file, std::string_view code, std::string text) const {
  return diag::make(code, std::move(text), diag::SourceLocation{file.name, file.line});
}

diag::Status SpiceReader::check_tokens(const FileState& file, const Tokens& tokens) const {
  for (const auto& token : tokens) {
    if (token.find('=') == std::string::npos && token.size() > options_.limits.name_length) {
      return error(file, codes::kNameLength,
                   "name of " + std::to_string(token.size()) + " bytes exceeds the name-length limit of " +
                       std::to_string(options_.limits.name_length) + " bytes in " + file.name + " line " +
                       std::to_string(file.line));
    }
  }
  return diag::Done{};
}

CellId SpiceReader::new_cell(std::string name, DeviceClass device_class) {
  Cell cell{std::move(name), file_};
  cell.device_class = device_class;
  cell.flags.case_insensitive = case_insensitive_;
  return db_.add_cell(std::move(cell));
}

CellId SpiceReader::current_cell() {
  if (!open_.empty()) {
    return open_.back();
  }
  if (!file_cell_) {
    file_cell_ = new_cell(top_name_, DeviceClass::subcircuit);
    cell(*file_cell_).flags.top = true;
  }
  return *file_cell_;
}

std::optional<CellId> SpiceReader::defining() const noexcept {
  if (open_.empty()) {
    return std::nullopt;
  }
  return open_.back();
}

diag::Status SpiceReader::add_device(const FileState& file) {
  if (++devices_ > options_.limits.devices) {
    return error(file, net_codes::kDeviceLimit,
                 "the device limit of " + std::to_string(options_.limits.devices) +
                     " per netlist database is exceeded in " + file.name + " line " + std::to_string(file.line));
  }
  return diag::Done{};
}

diag::Outcome<CellId> SpiceReader::read_top(std::string_view bytes) {
  FileState file{top_name_};
  db_.case_insensitive_read = db_.case_insensitive_read || case_insensitive_;
  if (!case_insensitive_) {
    std::string text =
        "Warning:  A case-sensitive file has been read and so the SPICE netlist must be treated case-sensitive to "
        "match.";
    // netgen-compat ON: not counted as a warning (no `File <f> read with`
    // summary follows it in NG-NAME-02; proposed row R10-LVS-2).
    if (options_.netgen_compat) {
      note(file, codes::kCaseSensitive, std::move(text));
    } else {
      warn(file, codes::kCaseSensitive, std::move(text));
    }
  }
  bool stopped = false;
  if (auto status = read_text(file, bytes); !status) {
    if (!keeps_read(file, status.error())) {
      return status.error();
    }
    stopped = true;
  }
  close_open_definitions(file, !stopped);
  finish_instances();
  if (!stopped) {
    summary(file);
  }
  return top_cell();
}

// R8-6 (approved 2026-12-02): with
// netgen-compat ON a class instanced inside itself stops the read as netgen
// does in NG-READ-07: the message is printed, what was read so far is kept
// and the read succeeds, with no `Missing .ENDS` or summary line. OFF the
// read fails and nothing of it is kept.
bool SpiceReader::keeps_read(const FileState& file, const diag::Diagnostic& stop) const {
  // M9 R11 (bug fix): binary input ends the read, which keeps what it read
  // before the card and gives the file its number, in both modes
  // (lvs-netlist-input "Unknown card of mostly non-ASCII bytes", R6-1;
  // NG-NAME-04).
  const bool kept = stop.code == codes::kBinary || (options_.netgen_compat && stop.code == codes::kSelfInstance);
  if (!kept) {
    return false;
  }
  if (options_.sink != nullptr) {
    diag::Diagnostic shown = stop;
    if (options_.netgen_compat && stop.code == codes::kSelfInstance) {
      shown.text = with_line(file, stop.code, std::move(shown.text));
    }
    options_.sink->emit(std::move(shown));
  }
  return true;
}

void SpiceReader::close_open_definitions(FileState& file, bool warn_missing) {
  if (library_skip_ > 0 && warn_missing) {
    warn(file, codes::kMissingEnds, "Missing .ENDS statement on subcircuit.");
  }
  while (!open_.empty()) {
    if (warn_missing) {
      warn(file, codes::kMissingEnds, "Missing .ENDS statement on subcircuit.");
    }
    close_definition(open_.back());
  }
}

diag::Status SpiceReader::read_text(FileState& file, std::string_view bytes) {
  Lexer lexer{bytes, options_.limits.logical_line};
  LogicalLine line;
  for (;;) {
    const auto next = lexer.next(line);
    file.line = line.line;
    file.text.assign(line.text);
    if (next == Lexer::Next::end) {
      return diag::Done{};
    }
    if (next == Lexer::Next::too_long) {
      return error(file, codes::kLineLength,
                   "logical line exceeds the line limit of " + std::to_string(options_.limits.logical_line) +
                       " bytes in " + file.name + " line " + std::to_string(file.line));
    }
    const auto tokens = tokenize(line.text);
    if (tokens.empty()) {
      continue;
    }
    if (auto status = check_tokens(file, tokens); !status) {
      return status;
    }
    if (auto status = process(file, tokens); !status) {
      return status;
    }
  }
}

diag::Status SpiceReader::process(FileState& file, const Tokens& tokens) {
  const std::string& first = tokens.front();
  if (file.control) {
    file.control = !keyword_equal(first, ".endc");
    return diag::Done{};
  }
  if (library_skip_ > 0) {
    return skip_library_body(file, tokens);
  }
  if (first.starts_with('*')) {
    if (keyword_equal(first, "*.global")) {
      global(tokens);
    }
    return diag::Done{};
  }
  if (first.starts_with('.')) {
    return dot_card(file, tokens);
  }
  switch (upper(first.front())) {
    case 'X': return options_.library ? diag::Status{diag::Done{}} : call(file, tokens);
    case 'M':
    case 'Q':
    case 'D':
    case 'C':
    case 'R':
    case 'L':
    case 'T':
    case 'V':
    case 'I':
    case 'E': return options_.library ? diag::Status{diag::Done{}} : primitive(file, tokens);
    default: return unknown_card(file, first);
  }
}

// R6-1 (A), approved 2026-12-01, both netgen-compat modes (replaces R6-11):
// the binary-input test reads only the first token of a card that no rule
// recognises; names and values are never tested (NG-NAME-03 reads the net
// `n\xc3\xa9t1`).
diag::Status SpiceReader::unknown_card(FileState& file, const std::string& first) {
  if (read::looks_binary(first)) {
    return error(file, codes::kBinary, "Input file \"" + file.name + "\" appears to be binary. . . bailing out");
  }
  warn(file, codes::kIgnoredCard, "Ignoring line starting with token: " + first);
  return diag::Done{};
}

diag::Status SpiceReader::dot_card(FileState& file, const Tokens& tokens) {
  const std::string& card = tokens.front();
  if (keyword_equal(card, ".subckt")) {
    return subckt(file, tokens);
  }
  if (keyword_equal(card, ".include")) {
    return include(file, tokens);
  }
  if (keyword_equal(card, ".ends")) {
    ends(file);
  } else if (keyword_equal(card, ".global")) {
    global(tokens);
  } else if (keyword_equal(card, ".param")) {
    param(tokens);
  } else if (keyword_equal(card, ".model")) {
    model(tokens);
  } else if (keyword_equal(card, ".control")) {
    file.control = true;
  } else if (!keyword_equal(card, ".end")) {
    return unknown_card(file, card);
  }
  return diag::Done{};
}

diag::Status SpiceReader::skip_library_body(FileState& /*file*/, const Tokens& tokens) {
  if (keyword_equal(tokens.front(), ".subckt")) {
    ++library_skip_;
  } else if (keyword_equal(tokens.front(), ".ends")) {
    --library_skip_;
  }
  return diag::Done{};
}

std::optional<CellId> SpiceReader::reuse_placeholder(FileState& file, std::string_view name, diag::Status& status) {
  const auto existing = db_.find_cell(name, file_);
  if (!existing || !cell(*existing).flags.placeholder) {
    return std::nullopt;
  }
  (void)status;
  Cell& placeholder = cell(*existing);
  if (!read::numbered_ports(placeholder)) {
    // A Verilog placeholder (task 6.3): its instances follow the SPICE port
    // order, by pin name, once the definition is closed.
    replacements_.emplace_back(db_, *existing);
    pending_note_.emplace_back(file.name, file.line);
  }
  placeholder.calls_before_definition = calls_of(*existing);
  read::clear_definition(placeholder);
  placeholder.device_class = options_.library ? DeviceClass::module : DeviceClass::subcircuit;
  return existing;
}

std::uint64_t SpiceReader::calls_of(CellId klass) const {
  std::uint64_t calls = 0;
  for (const Cell& parent : db_.cells) {
    if (parent.file != file_) {
      continue;
    }
    calls += static_cast<std::uint64_t>(std::count_if(parent.instances.begin(), parent.instances.end(),
                                                      [klass](const Instance& i) { return i.cell == klass; }));
  }
  return calls;
}

void SpiceReader::rename_duplicate(FileState& file, CellId existing) {
  const std::string base = cell(existing).name;
  const std::string renamed = read::duplicate_name(db_, base, file_);
  // netgen-compat ON (M9 R11, NG-READ-05; row R11-LVS-1): netgen
  // prints the two lines on stdout and does not count them, so they add no
  // `File <f> read with <n> warnings.` summary. OFF warns and counts them.
  const auto report = [&](std::string text) {
    options_.netgen_compat ? note(file, codes::kDuplicateCell, std::move(text))
                           : warn(file, codes::kDuplicateCell, std::move(text));
  };
  report("Duplicate cell " + base + " in file");
  report("Renaming original cell to " + renamed);
  db_.rename_cell(existing, renamed);
  cell(existing).flags.duplicate = true;
}

namespace {

/// The ports and the `key=value` properties of interest of a .SUBCKT line;
/// a definition without ports gets one proxy port.
void read_header(Cell& definition, const Tokens& tokens) {
  for (std::size_t i = 2; i < tokens.size(); ++i) {
    const std::string& token = tokens[i];
    const auto eq = token.find('=');
    if (keyword_equal(token, "params:")) {
      continue;
    }
    if (eq != std::string::npos && eq > 0) {
      definition.properties.push_back(PropertyDef{token.substr(0, eq), PropertyType::string, 0.0, token.substr(eq + 1)});
      continue;
    }
    const NetId net = definition.find_net(token) == kNoNet ? definition.add_net(token) : kNoNet;
    definition.ports.push_back(Port{token, net, false});
  }
  if (definition.ports.empty()) {
    definition.ports.push_back(Port{"", kNoNet, true});
  }
}

// The global nets of the enclosing cell that `definition` lacks are added
// to it.
void inherit_globals(Cell& definition, const Cell& enclosing) {
  for (const auto& net : enclosing.nets) {
    if (net.global && definition.find_net(net.name) == kNoNet) {
      definition.add_net(net.name, true);
    }
  }
}

// A port without a net takes the net of an earlier port of the same name; a
// proxy port gets a new unnamed net.
void bind_port_nets(Cell& definition) {
  for (auto& port : definition.ports) {
    if (port.proxy) {
      port.net = definition.add_net("");
      continue;
    }
    if (port.net != kNoNet) {
      continue;
    }
    for (const auto& other : definition.ports) {
      if (other.net != kNoNet && names_equal(other.name, port.name, definition.flags.case_insensitive)) {
        port.net = other.net;
        break;
      }
    }
  }
}

// The nets to keep: every non-global net, and the global nets that a port or
// an instance connects.
std::vector<bool> kept_nets(const Cell& definition) {
  std::vector<bool> used(definition.nets.size(), false);
  const auto mark = [&used](NetId net) {
    if (net != kNoNet && net <= used.size()) {
      used[net - 1] = true;
    }
  };
  for (const auto& port : definition.ports) {
    mark(port.net);
  }
  for (const auto& instance : definition.instances) {
    for (const NetId net : instance.connections) {
      mark(net);
    }
  }
  for (std::size_t i = 0; i < used.size(); ++i) {
    used[i] = used[i] || !definition.nets[i].global;
  }
  return used;
}

}  // namespace

diag::Status SpiceReader::subckt(FileState& file, const Tokens& tokens) {
  if (tokens.size() < 2) {
    warn(file, codes::kBadlyFormed, "Badly formed line in input.");
    return diag::Done{};
  }
  if (!open_.empty()) {
    warn(file, codes::kMissingEnds, "Missing .ENDS statement on subcircuit.");
  }
  const std::string& name = tokens[1];
  diag::Status status = diag::Done{};
  auto id = reuse_placeholder(file, name, status);
  if (!status) {
    return status;
  }
  if (!id) {
    if (const auto existing = db_.find_cell(name, file_)) {
      rename_duplicate(file, *existing);
    }
    id = new_cell(name, options_.library ? DeviceClass::module : DeviceClass::subcircuit);
  }
  Cell& definition = cell(*id);
  read_header(definition, tokens);
  const std::optional<CellId> enclosing = open_.empty() ? file_cell_ : std::optional{open_.back()};
  if (enclosing) {
    inherit_globals(definition, cell(*enclosing));
  }
  if (options_.library) {
    finish_ports(definition);
    library_skip_ = 1;
    last_top_definition_ = *id;
    return diag::Done{};
  }
  open_.push_back(*id);
  return diag::Done{};
}

void SpiceReader::ends(FileState& file) {
  if (open_.empty()) {
    warn(file, codes::kStrayEnds, ".ENDS occurred outside of a subcircuit!");
    return;
  }
  close_definition(open_.back());
}

void SpiceReader::close_definition(CellId id) {
  open_.pop_back();
  Cell& definition = cell(id);
  finish_ports(definition);
  finish_replacement(id);
  if (options_.auto_blackbox && definition.instances.empty()) {
    definition.device_class = DeviceClass::module;
  }
  if (open_.empty()) {
    last_top_definition_ = id;
  }
}

namespace {

/// R14-LVS-7 (netgen-compat ON, NG-READ-09): the pin table netgen prints
/// when a SPICE definition replaces a Verilog placeholder, circuit 1 named
/// `_PLACEHOLDER_`: each placeholder port against the definition's port of
/// the same name (`(no matching pin)` when it has none), then the
/// definition's other ports. Without the table's last line end.
std::string placeholder_pin_table(const std::vector<std::string>& old_ports, const Cell& definition) {
  std::vector<PinRow> rows;
  std::vector<bool> used(definition.ports.size(), false);
  for (const auto& name : old_ports) {
    const auto it = std::find_if(definition.ports.begin(), definition.ports.end(),
                                 [&](const Port& port) { return port.name == name; });
    if (it == definition.ports.end()) {
      rows.push_back(PinRow{name, "(no matching pin)"});
      continue;
    }
    used[static_cast<std::size_t>(it - definition.ports.begin())] = true;
    rows.push_back(PinRow{name, it->name});
  }
  for (std::size_t k = 0; k < definition.ports.size(); ++k) {
    if (!used[k]) {
      rows.push_back(PinRow{"(no matching pin)", definition.ports[k].name});
    }
  }
  std::string table = "\n" + pin_table("_PLACEHOLDER_", definition.name, rows, ColumnWidths{});
  if (table.ends_with('\n')) {
    table.pop_back();
  }
  return table;
}

}  // namespace

void SpiceReader::finish_replacement(CellId id) {
  for (std::size_t i = 0; i < replacements_.size(); ++i) {
    if (replacements_[i].cell() != id) {
      continue;
    }
    replacements_[i].finish(db_);
    const FileState at{pending_note_[i].first, pending_note_[i].second};
    std::string text = "Verilog placeholder " + cell(id).name + " replaced by SPICE definition";
    if (options_.netgen_compat) {
      // R14-LVS-7 (NG-READ-09): the pin table of the placeholder against
      // the definition follows.
      text += placeholder_pin_table(replacements_[i].old_ports(), cell(id));
    }
    note(at, codes::kVerilogPlaceholder, std::move(text));
    replacements_.erase(replacements_.begin() + static_cast<std::ptrdiff_t>(i));
    pending_note_.erase(pending_note_.begin() + static_cast<std::ptrdiff_t>(i));
    return;
  }
}

void SpiceReader::finish_ports(Cell& definition) {
  bind_port_nets(definition);
  const std::vector<bool> used = kept_nets(definition);
  if (std::find(used.begin(), used.end(), false) != used.end()) {
    definition.compact_nets(used);
  }
}

void SpiceReader::finish_instances() {
  for (auto& owner : db_.cells) {
    if (owner.file != file_) {
      continue;
    }
    for (auto& instance : owner.instances) {
      instance.connections.resize(db_.cells.at(instance.cell).ports.size(), kNoNet);
    }
  }
}

CellId SpiceReader::top_cell() {
  if (file_cell_ && !cell(*file_cell_).instances.empty()) {
    return *file_cell_;
  }
  auto named = db_.find_cell_exact(top_name_, file_);
  if (!named) {
    named = new_cell(top_name_, DeviceClass::subcircuit);
    cell(*named).flags.top = true;
  }
  return last_top_definition_.value_or(*named);
}

void SpiceReader::global(const Tokens& tokens) {
  Cell& owner = cell(current_cell());
  for (std::size_t i = 1; i < tokens.size(); ++i) {
    const NetId net = owner.find_net(tokens[i]);
    if (net != kNoNet) {
      owner.net(net).global = true;
    } else {
      owner.add_net(tokens[i], true);
    }
  }
}

void SpiceReader::param(const Tokens& tokens) {
  auto& table = db_.parameters[file_];
  for (std::size_t i = 1; i < tokens.size(); ++i) {
    const auto eq = tokens[i].find('=');
    if (eq != std::string::npos && eq > 0) {
      table[name_key(std::string_view{tokens[i]}.substr(0, eq))] = tokens[i].substr(eq + 1);
    }
  }
}

void SpiceReader::model(const Tokens& tokens) {
  if (tokens.size() < 3) {
    return;
  }
  const auto id = db_.find_cell(tokens[1], file_);
  const auto device_class = model_class(tokens[2]);
  if (id && device_class) {
    cell(*id).device_class = *device_class;
  }
}

diag::Status SpiceReader::include(FileState& file, const Tokens& tokens) {
  if (tokens.size() < 2) {
    warn(file, codes::kIncludeUnreadable, "Missing file name on .include line.");
    return diag::Done{};
  }
  if (include_depth_ >= options_.limits.include_depth) {
    return error(file, codes::kIncludeDepth,
                 "include depth limit of " + std::to_string(options_.limits.include_depth) + " exceeded in " +
                     file.name + " line " + std::to_string(file.line));
  }
  if (++includes_ > kMaxIncludes) {
    return error(file, codes::kIncludeCount,
                 "more than " + std::to_string(kMaxIncludes) + " include reads in one netlist at " + file.name +
                     " line " + std::to_string(file.line));
  }
  auto path = read::include_path(options_, file.name, file.line, tokens[1]);
  if (!path) {
    return path.error();
  }
  if (options_.files == nullptr) {
    return error(file, codes::kPathUnreadable, "no file service to read include file '" + path.value() + "'");
  }
  auto bytes = options_.files->read(path.value());
  if (!bytes) {
    // R3-7 k (approved 2026-11-28): netgen's text, naming the file as the
    // line writes it (quotes stripped, not the resolved path); reading
    // continues.
    warn(file, codes::kIncludeUnreadable, "Error in SPICE file include: No file " + read::strip_quotes(tokens[1]));
    return diag::Done{};
  }
  const std::uint64_t byte_limit = kIncludeBytesPerLogicalLine * options_.limits.logical_line;
  include_bytes_ += bytes.value().size();
  if (include_bytes_ > byte_limit) {
    return error(file, codes::kIncludeCount,
                 "more than " + std::to_string(byte_limit) + " bytes of include files in one netlist at " +
                     file.name + " line " + std::to_string(file.line));
  }
  FileState inner{std::move(path).value()};
  ++include_depth_;
  auto status = read_text(inner, bytes.value());
  --include_depth_;
  if (status) {
    summary(inner);
  }
  return status;
}

}  // namespace hefesto::lvs::spice
