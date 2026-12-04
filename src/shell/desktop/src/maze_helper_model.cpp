// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The maze helper's view model (see maze_helper_model.hpp). Each action
// follows its procedure in Magic's tcltk/mazeroute.tcl; the line numbers
// are given at each function.

#include "hefesto/shell/maze_helper_model.hpp"

#include <algorithm>
#include <array>
#include <charconv>
#include <fstream>
#include <functional>
#include <iterator>
#include <limits>
#include <map>
#include <sstream>
#include <utility>

#include "hefesto/pcell/framework/tcl_list.hpp"
#include "hefesto/shell/manager_views.hpp"

namespace hefesto::shell {

namespace {

using Words = std::vector<std::string>;

constexpr std::string_view kNoNetlist = "(no netlist loaded)";

std::string text_of(const cmd::CommandResult& result) {
  return pcell::tcl_string(result.value);
}

/// The elements of a command's value: a list value as it is, a string split
/// as a Tcl list (a result that went through the interpreter).
std::vector<std::string> elements(const cmd::Value& value) {
  if (const auto* list = std::get_if<cmd::Value::List>(&value.data())) {
    std::vector<std::string> out;
    out.reserve(list->size());
    for (const cmd::Value& v : *list) out.push_back(pcell::tcl_string(v));
    return out;
  }
  diag::Outcome<std::vector<std::string>> split = pcell::split_tcl_list(pcell::tcl_string(value));
  return split.ok() ? split.value() : std::vector<std::string>{};
}

/// Tcl's `gets` lines (auto translation).
std::vector<std::string> tcl_lines(std::string_view text) {
  std::vector<std::string> lines;
  std::string line;
  bool any = false;
  for (std::size_t i = 0; i < text.size(); ++i) {
    const char c = text[i];
    any = true;
    if (c != '\n' && c != '\r') {
      line.push_back(c);
      continue;
    }
    if (c == '\r' && i + 1 < text.size() && text[i + 1] == '\n') ++i;
    lines.push_back(std::move(line));
    line.clear();
    any = false;
  }
  if (any) lines.push_back(std::move(line));
  return lines;
}

enum class LineKind : std::uint8_t { separator, comment, pin };

/// Q-SCRIPT-60, as tools::route_net_file reads the same files.
LineKind classify(const std::string& line, tools::NetLineRules rules) {
  if (line.empty()) return LineKind::separator;
  if (rules == tools::NetLineRules::script) return LineKind::pin;
  if (line.find_first_not_of(" \t") == std::string::npos) return LineKind::separator;
  return line.front() == '#' ? LineKind::comment : LineKind::pin;
}

}  // namespace

bool read_capped(std::istream& in, std::size_t limit, std::string& text) {
  text.clear();
  std::array<char, 65536> chunk{};
  while (in.read(chunk.data(), static_cast<std::streamsize>(chunk.size())) || in.gcount() > 0) {
    text.append(chunk.data(), static_cast<std::size_t>(in.gcount()));
    if (text.size() > limit) {
      text.clear();
      return false;
    }
  }
  return true;
}

namespace {

/// A file's text when it opens and is not over the netlist size limit
/// (Q-SCRIPT-62's limit, proposed for the helper's files).
enum class ReadState : std::uint8_t { ok, missing, too_large };

ReadState read_text(const std::filesystem::path& path, std::string& text) {
  std::error_code ec;
  if (!std::filesystem::is_regular_file(path, ec)) return ReadState::missing;
  const std::uintmax_t size = std::filesystem::file_size(path, ec);
  if (ec) return ReadState::missing;
  if (size > tools::kMaxNetFileBytes) return ReadState::too_large;
  std::ifstream in(path, std::ios::binary);
  if (!in) return ReadState::missing;
  // The read itself is capped: a file that grew after the size check is
  // refused too.
  return read_capped(in, tools::kMaxNetFileBytes, text) ? ReadState::ok : ReadState::too_large;
}

/// `file`, else `file<ext>` (the scripts' fallback).
ReadState read_with_fallback(const std::filesystem::path& file, std::string_view ext, std::string& text) {
  ReadState state = read_text(file, text);
  if (state == ReadState::missing) state = read_text(std::filesystem::path{file.string() + std::string{ext}}, text);
  return state;
}

std::string too_large_text(const std::filesystem::path& file) {
  return "File " + file.string() + " is larger than " + std::to_string(tools::kMaxNetFileBytes) +
         " bytes; nothing loaded.";
}

/// `[string map {[ < ] >} ...]` of verifynet (mazeroute.tcl:603-604).
std::string angle_brackets(std::string text) {
  std::replace(text.begin(), text.end(), '[', '<');
  std::replace(text.begin(), text.end(), ']', '>');
  return text;
}

/// The label names of a `what -list` result: `inst/text`, or `text`
/// (mazeroute.tcl:587-599).
std::vector<std::string> selected_labels(const cmd::CommandResult& what) {
  const std::vector<std::string> parts = elements(what.value);
  std::vector<std::string> names;
  if (parts.size() < 2) return names;
  diag::Outcome<std::vector<std::string>> labels = pcell::split_tcl_list(parts[1]);
  if (!labels.ok()) return names;
  for (const std::string& label : labels.value()) {
    diag::Outcome<std::vector<std::string>> fields = pcell::split_tcl_list(label);
    const std::vector<std::string> f = fields.ok() ? fields.value() : std::vector<std::string>{};
    const std::string text = f.empty() ? std::string{} : f[0];
    const std::string inst = f.size() > 2 ? f[2] : std::string{};
    names.push_back(angle_brackets(inst.empty() ? text : inst + "/" + text));
  }
  return names;
}

/// `select clear; goto <pin>; select more box <layer>,connect` three times
/// (chunk, region, net); the layer `goto` answered (empty: no such node).
std::string select_net(MazeHelperHost& host, const std::string& pin) {
  (void)host.run({"select", "clear"});
  const std::string layer = text_of(host.run({"goto", pin}));
  if (layer.empty()) return layer;
  for (int i = 0; i < 3; ++i) (void)host.run({"select", "more", "box", layer + ",connect"});
  return layer;
}

std::string first_pin(const MazeNet& net) {
  return net.pins.empty() ? std::string{} : net.pins.front();
}

/// `metal<n>` -> n + 1; nullopt for any other layer (obstructendpoints).
std::optional<int> obstruction_level(const std::string& layer) {
  if (!layer.starts_with("metal")) return std::nullopt;
  int level = 0;
  const char* begin = layer.data() + 5;
  const char* end = layer.data() + layer.size();
  const auto [ptr, ec] = std::from_chars(begin, end, level);
  if (ec != std::errc{} || ptr != end || level == std::numeric_limits<int>::max()) return std::nullopt;
  return level + 1;
}

/// Paints (`paint`) or erases (`erase`) the obstruction over one endpoint
/// (mazeroute.tcl:220-230, 244-252, 265-273).
void obstruct_pin(MazeHelperHost& host, const std::string& pin, std::string_view op) {
  const std::optional<int> level = obstruction_level(text_of(host.run({"goto", pin})));
  if (!level) return;
  const std::string n = std::to_string(*level);
  const std::string via = text_of(host.run({"tech", "drc", "width", "m" + n + "c"}));
  (void)host.run({"box", "size", via + "i", via + "i"});
  (void)host.run({std::string{op}, "obsm" + n});
}

/// An endpoint (`a/b`, a pin of a subcell) or a pin of the cell itself.
bool is_endpoint(const std::string& pin) {
  const std::size_t slash = pin.find('/');
  return slash != std::string::npos && slash > 0;
}

/// freeendpoints (`endpoints` true) and freepinobstructions.
void free_obstructions(MazeHelperHost& host, const MazeNet& net, bool endpoints) {
  (void)host.run({"box", "values", "0", "0", "0", "0"});
  for (const std::string& pin : net.pins) {
    if (is_endpoint(pin) == endpoints) obstruct_pin(host, pin, "erase");
  }
}

/// The x of the box's lower left corner after `goto <pin>` (getnetleft).
long long box_left(MazeHelperHost& host, const std::string& pin) {
  (void)host.run({"goto", pin});
  const std::vector<std::string> values = elements(host.run({"box", "values"}).value);
  double x = 0.0;
  if (!values.empty()) {
    std::istringstream in(values.front());
    in >> x;
  }
  return static_cast<long long>(x);
}

long long net_left(MazeHelperHost& host, const MazeNet& net) {
  long long left = std::numeric_limits<long long>::max();
  for (const std::string& pin : net.pins) left = std::min(left, box_left(host, pin));
  return left;
}

/// Tcl's `lsort -command` (tclCmdIL.c Tcl_LsortObjCmd and MergeLists): a
/// bottom-up merge sort over linked elements, so the comparator runs on
/// the same pairs in the same order as Magic's script. `cmp(a, b)` takes
/// element indexes and answers <0, 0 or >0; returns the sorted indexes.
class TclMergeSort {
 public:
  using Cmp = std::function<int(std::size_t, std::size_t)>;

  TclMergeSort(std::size_t n, Cmp cmp) : next_(n, kNil), cmp_(std::move(cmp)) {}

  std::vector<std::size_t> run() {
    std::array<std::size_t, kLists> sub{};
    sub.fill(kNil);
    for (std::size_t j = 0; j < next_.size(); ++j) {
      std::size_t el = j;
      std::size_t i = 0;
      for (; i < kLists && sub[i] != kNil; ++i) {
        el = merge(sub[i], el);
        sub[i] = kNil;
      }
      sub[std::min(i, kLists - 1)] = el;
    }
    std::size_t el = kNil;
    for (const std::size_t s : sub) el = merge(s, el);
    std::vector<std::size_t> order;
    order.reserve(next_.size());
    for (; el != kNil; el = next_[el]) order.push_back(el);
    return order;
  }

 private:
  static constexpr std::size_t kNil = std::numeric_limits<std::size_t>::max();
  static constexpr std::size_t kLists = 30;  // NUM_LISTS

  std::size_t merge(std::size_t left, std::size_t right) {
    if (left == kNil) return right;
    if (right == kNil) return left;
    std::size_t head = kNil;
    std::size_t tail = kNil;
    while (left != kNil && right != kNil) {
      std::size_t& from = cmp_(left, right) > 0 ? right : left;
      (head == kNil ? head : next_[tail]) = from;
      tail = from;
      from = next_[from];
    }
    next_[tail] = left != kNil ? left : right;
    return head;
  }

  std::vector<std::size_t> next_;
  Cmp cmp_;
};

/// `routecomp` (mazeroute.tcl:322-335): more pins first; on a tie the net
/// whose leftmost pin is further left, by `getnetleft` on both nets each
/// time (its `goto`s move the box). Never 0.
int routecomp(MazeHelperHost& host, const MazeNet& a, const MazeNet& b) {
  if (a.pins.size() != b.pins.size()) return a.pins.size() > b.pins.size() ? -1 : 1;
  const long long aleft = net_left(host, a);
  const long long bleft = net_left(host, b);
  return aleft > bleft ? 1 : -1;
}

/// Native Sort (magic-compat OFF): each net's leftmost pin is looked up
/// once, only for nets that share their pin count with another net, and
/// the box is restored afterwards.
std::vector<std::size_t> native_sort_order(MazeHelperHost& host, const std::vector<MazeNet>& nets) {
  std::map<std::size_t, int> per_count;
  for (const MazeNet& n : nets) ++per_count[n.pins.size()];
  std::vector<long long> left(nets.size(), 0);
  (void)host.run({"pushbox"});
  for (std::size_t i = 0; i < nets.size(); ++i) {
    if (per_count[nets[i].pins.size()] > 1) left[i] = net_left(host, nets[i]);
  }
  (void)host.run({"popbox"});
  std::vector<std::size_t> order(nets.size());
  for (std::size_t i = 0; i < order.size(); ++i) order[i] = i;
  std::stable_sort(order.begin(), order.end(), [&](std::size_t a, std::size_t b) {
    if (nets[a].pins.size() != nets[b].pins.size()) return nets[a].pins.size() > nets[b].pins.size();
    return left[a] < left[b];
  });
  return order;
}

std::vector<MazeRow> rows(const std::vector<MazeNet>& nets) {
  std::vector<MazeRow> out;
  out.reserve(nets.size());
  for (const MazeNet& n : nets) out.push_back(MazeRow{net_text(n.pins), n.pins.size(), n.selected, n.one_pin});
  return out;
}

bool any_selected(const std::vector<MazeNet>& nets) {
  return std::any_of(nets.begin(), nets.end(), [](const MazeNet& n) { return n.selected; });
}

}  // namespace

JobMazeHost::JobMazeHost(PlotRouteJobHost& jobs, Run run, Print print)
    : jobs_(jobs), run_(std::move(run)), print_(std::move(print)) {}

cmd::CommandResult JobMazeHost::run(const std::vector<std::string>& words) {
  if (before) before();
  const std::string line = command_line(words);
  return jobs_.command([this, &line] { return run_(line); });
}

void JobMazeHost::print(const std::string& text, bool error) {
  print_(text, error);
}

bool JobMazeHost::interrupt_requested() {
  return jobs_.busy() && jobs_.cancel_requested();
}

std::string net_text(const std::vector<std::string>& pins) {
  return "{" + pcell::merge_tcl_list(pins) + "}";
}

std::string one_pin_note(const MazeNet& net) {
  return "Net " + net_text(net.pins) + " has fewer than two pins; left unrouted.";
}

std::string elide_start(std::string_view text, std::size_t max_chars) {
  constexpr std::string_view kEllipsis = "…";
  const auto is_continuation = [](char c) { return (static_cast<unsigned char>(c) & 0xC0U) == 0x80U; };
  std::size_t chars = 0;
  for (const char c : text) chars += is_continuation(c) ? 0U : 1U;
  if (chars <= max_chars) return std::string{text};
  if (max_chars == 0) return {};
  // Keep the last max_chars - 1 characters behind the ellipsis.
  std::size_t start = text.size();
  for (std::size_t kept = 0; start > 0 && kept < max_chars - 1;) {
    --start;
    if (!is_continuation(text[start])) ++kept;
  }
  return std::string{kEllipsis} + std::string{text.substr(start)};
}

std::vector<std::vector<std::string>> parse_netlist(std::string_view text, tools::NetLineRules rules) {
  std::vector<std::vector<std::string>> nets;
  std::vector<std::string> current;
  const std::vector<std::string> lines = tcl_lines(text);
  for (std::size_t i = 1; i < lines.size(); ++i) {  // the first line is thrown away
    const LineKind kind = classify(lines[i], rules);
    if (kind == LineKind::pin) {
      current.push_back(lines[i]);
    } else if (kind == LineKind::separator && !current.empty()) {
      nets.push_back(std::move(current));
      current.clear();
    }
  }
  if (!current.empty()) nets.push_back(std::move(current));
  return nets;
}

const std::vector<MazeNet>& MazeHelperModel::nets(MazeList which) const noexcept {
  return which == MazeList::routed ? routed_ : unrouted_;
}

MazeHelperView MazeHelperModel::view() const {
  MazeHelperView v;
  v.netlist = elide_start(label_, kMazeNetlistLabelChars);
  v.netlist_full = label_;
  v.unrouted = rows(unrouted_);
  v.routed = rows(routed_);
  if (unrouted_.empty()) v.unrouted_empty = loaded_ ? "No unrouted nets" : "Load a .net netlist";
  if (routed_.empty()) v.routed_empty = "No routed nets";
  v.running = running_;
  v.can_route = !running_ && any_selected(unrouted_);
  v.can_rip_up = !running_ && any_selected(routed_);
  v.can_verify = v.can_rip_up;
  v.footer = footer_;
  return v;
}

// --- selection ---------------------------------------------------------------------------

// During a Route run the selection is the run's (routenet reads it): a
// click on the lists changes nothing until the run ends.

void MazeHelperModel::set_selected(MazeList which, std::size_t index, bool on) {
  std::vector<MazeNet>& l = list(which);
  if (!running_ && index < l.size()) l[index].selected = on;
}

void MazeHelperModel::select_only(MazeList which, std::size_t index) {
  if (running_) return;
  clear_selection(which);
  set_selected(which, index, true);
}

void MazeHelperModel::select_all(MazeList which) {
  if (running_) return;
  for (MazeNet& n : list(which)) n.selected = true;
}

void MazeHelperModel::clear_selection(MazeList which) {
  if (running_) return;
  for (MazeNet& n : list(which)) n.selected = false;
}

std::optional<std::size_t> MazeHelperModel::first_selected(MazeList which) const {
  const std::vector<MazeNet>& l = nets(which);
  const auto it = std::find_if(l.begin(), l.end(), [](const MazeNet& n) { return n.selected; });
  if (it == l.end()) return std::nullopt;
  return static_cast<std::size_t>(std::distance(l.begin(), it));
}

void MazeHelperModel::select_at(MazeList which, std::size_t index) {
  std::vector<MazeNet>& l = list(which);
  if (index < l.size()) l[index].selected = true;  // Tk ignores an index past the end
}

// --- files -------------------------------------------------------------------------------

bool MazeHelperModel::load_netlist(const std::filesystem::path& file, MazeHelperHost& host) {
  if (running_) return false;
  std::string text;
  const ReadState state = read_with_fallback(file, ".net", text);
  if (state == ReadState::too_large) {
    host.print(too_large_text(file), true);
    return false;
  }
  if (state == ReadState::missing) {
    host.print("Can't read netlist file " + file.string(), true);
    return false;
  }
  load_netlist_text(text, file.filename().string(), host);
  return true;
}

void MazeHelperModel::load_netlist_text(std::string_view text, std::string label, MazeHelperHost& host) {
  if (running_) return;
  unrouted_.clear();
  routed_.clear();
  // Magic's `set $Opts(preproutes) 0` sets the variable named after the
  // flag's value, so the flag survives a new netlist: kept with
  // magic-compat ON, cleared with it OFF (proposed row of round 4).
  if (!magic_compat_) preproutes_ = false;
  const tools::NetLineRules rules = magic_compat_ ? tools::NetLineRules::script : tools::NetLineRules::netlist;
  for (std::vector<std::string>& pins : parse_netlist(text, rules)) unrouted_.push_back(MazeNet{std::move(pins)});
  label_ = std::move(label);
  loaded_ = true;
  // Verify all unrouted nets quietly (mazeroute.tcl:195-199).
  select_all(MazeList::unrouted);
  verify(host, MazeList::unrouted, false);
  clear_selection(MazeList::unrouted);
}

bool MazeHelperModel::load_failed(const std::filesystem::path& file, MazeHelperHost& host) {
  if (running_) return false;
  std::string text;
  const ReadState state = read_with_fallback(file, ".failed", text);
  if (state == ReadState::too_large) {
    host.print(too_large_text(file), true);
    return false;
  }
  if (state == ReadState::missing) {
    host.print("Can't read file of failed routes " + file.string(), true);
    return false;
  }
  unrouted_.clear();
  routed_.clear();
  for (const std::string& line : tcl_lines(text)) {
    diag::Outcome<std::vector<std::string>> pins = pcell::split_tcl_list(line);
    unrouted_.push_back(MazeNet{pins.ok() ? pins.value() : std::vector<std::string>{line}});
  }
  label_ = file.string();  // mazeroute.tcl:438: the path as given
  loaded_ = true;
  return true;
}

std::string MazeHelperModel::failed_text() const {
  std::string out;
  for (const MazeNet& n : unrouted_) out += pcell::merge_tcl_list(n.pins) + "\n";
  return out;
}

bool MazeHelperModel::save_failed(const std::filesystem::path& file, MazeHelperHost& host) const {
  std::ofstream out(file, std::ios::binary | std::ios::trunc);
  if (out) out << failed_text();
  if (!out) {
    host.print("Can't write file of failed routes " + file.string(), true);
    return false;
  }
  return true;
}

std::string MazeHelperModel::default_failed_file() const {
  if (!loaded_ || label_ == kNoNetlist) return "routes.failed";
  return std::filesystem::path{label_}.replace_extension(".failed").filename().string();
}

// --- route ---------------------------------------------------------------------------------

void MazeHelperModel::obstruct_endpoints(MazeHelperHost& host) {
  preproutes_ = true;  // mazeroute.tcl:213-233
  (void)host.run({"box", "values", "0", "0", "0", "0"});
  for (const MazeNet& net : unrouted_) {
    for (const std::string& pin : net.pins) obstruct_pin(host, pin, "paint");
  }
}

void MazeHelperModel::prepare_obstructions(MazeHelperHost& host) {
  if (preproutes_) return;
  // Only when the technology has obstruction layers (mazeroute.tcl:486-493).
  const std::vector<std::string> layers = elements(host.run({"tech", "layers", "*"}).value);
  const bool obs = std::any_of(layers.begin(), layers.end(), [](const std::string& l) { return l.starts_with("obs"); });
  if (obs) obstruct_endpoints(host);
}

std::optional<std::string> MazeHelperModel::route_chain(MazeHelperHost& host, const MazeNet& net,
                                                        MazeRouteReport& report, bool& stopped) {
  // mazeroute.tcl:502-517: `iroute route -slabel <pin i-1> -dlabel <pin i>`.
  for (std::size_t i = 1; i < net.pins.size(); ++i) {
    footer_ = net_status_ + " · " + net.pins[i - 1] + " → " + net.pins[i];
    const std::string result = text_of(
        host.run({"iroute", "route", "-slabel", net.pins[i - 1], "-dlabel", net.pins[i], "-timeout", "3"}));
    ++report.routes;
    if (!tools::route_result_accepted(result)) return result;
    if (host.interrupt_requested() && i + 1 < net.pins.size()) {
      stopped = true;  // the chain is cut: the net stays as it is
      return result;
    }
  }
  return std::nullopt;
}

bool MazeHelperModel::route_net(MazeHelperHost& host, std::size_t at, MazeRouteReport& report,
                                std::vector<MazeNet>& unroutable) {
  if (host.interrupt_requested()) {  // Q-LEGACY-139: pressed between two nets; this one is not tried
    report.interrupted = true;
    return false;
  }
  MazeNet net = unrouted_[at];
  if (net.pins.size() < 2) {  // Q-LEGACY-49: stays, with a note; the run goes on
    unrouted_[at].selected = false;
    unrouted_[at].one_pin = true;
    host.print(one_pin_note(net), true);
    ++report.one_pin;
    return true;
  }
  if (preproutes_) free_obstructions(host, net, true);
  bool stopped = false;
  const std::optional<std::string> failure = route_chain(host, net, report, stopped);
  if (stopped) {
    unrouted_[at].selected = false;
    report.interrupted = true;
    return false;
  }
  unrouted_.erase(unrouted_.begin() + static_cast<std::ptrdiff_t>(at));
  net.selected = false;
  if (!failure) {
    routed_.push_back(net);
    ++report.routed;
  } else {
    // Scramble: the first pin goes last (mazeroute.tcl:522-527).
    std::rotate(net.pins.begin(), net.pins.begin() + 1, net.pins.end());
    unroutable.push_back(net);
    ++report.failed;
  }
  if (preproutes_) free_obstructions(host, net, false);
  report.interrupted = host.interrupt_requested();
  return !report.interrupted;
}

MazeRouteReport MazeHelperModel::route(MazeHelperHost& host) {
  MazeRouteReport report;
  const std::optional<std::size_t> start = first_selected(MazeList::unrouted);
  if (!start || running_) return report;
  running_ = true;
  for (MazeNet& n : unrouted_) n.one_pin = false;
  const bool drc_on = text_of(host.run({"drc", "status"})) == "1";
  (void)host.run({"drc", "off"});
  prepare_obstructions(host);
  std::vector<MazeNet> unroutable;
  const std::size_t total = static_cast<std::size_t>(
      std::count_if(unrouted_.begin(), unrouted_.end(), [](const MazeNet& n) { return n.selected; }));
  std::size_t number = 0;
  while (const std::optional<std::size_t> at = first_selected(MazeList::unrouted)) {
    ++number;
    net_status_ = "Routing net " + std::to_string(number) + " of " + std::to_string(total);
    footer_ = net_status_;
    if (!route_net(host, *at, report, unroutable)) break;
  }
  // mazeroute.tcl:532-535: the selection at the start index, then the failed
  // nets inserted there (each before the previous one), which shifts it.
  if (!report.interrupted) select_at(MazeList::unrouted, *start);
  const std::size_t at = std::min(*start, unrouted_.size());
  for (MazeNet& bad : unroutable) {
    unrouted_.insert(unrouted_.begin() + static_cast<std::ptrdiff_t>(at), std::move(bad));
  }
  if (drc_on) (void)host.run({"drc", "on"});
  running_ = false;
  footer_.clear();
  return report;
}

MazeRouteReport MazeHelperModel::route_job(PlotRouteJobHost& jobs, MazeHelperHost& host) {
  const auto selected = static_cast<std::size_t>(
      std::count_if(unrouted_.begin(), unrouted_.end(), [](const MazeNet& n) { return n.selected; }));
  MazeRouteReport report;
  if (selected == 0 || running_) return report;
  const std::string label = "Routing " + std::to_string(selected) + (selected == 1 ? " net" : " nets");
  (void)jobs.run(PlotRouteJobKind::maze_route, label, [&] {
    report = route(host);
    return cmd::CommandResult::success();
  });
  return report;
}

// --- rip up, verify ------------------------------------------------------------------------

void MazeHelperModel::rip_up(MazeHelperHost& host) {
  const std::optional<std::size_t> start = first_selected(MazeList::routed);
  if (!start || running_) return;
  // mazeroute.tcl:544-564.
  while (const std::optional<std::size_t> at = first_selected(MazeList::routed)) {
    MazeNet net = routed_[*at];
    (void)select_net(host, first_pin(net));
    (void)host.run({"delete"});
    routed_.erase(routed_.begin() + static_cast<std::ptrdiff_t>(*at));
    net.selected = false;
    unrouted_.push_back(std::move(net));
  }
  select_at(MazeList::routed, *start);
}

bool MazeHelperModel::verify_net(MazeHelperHost& host, const MazeNet& net, bool verbose) {
  // mazeroute.tcl:576-625.
  if (select_net(host, first_pin(net)).empty()) return false;
  const std::vector<std::string> labels = selected_labels(host.run({"what", "-list"}));
  std::vector<std::string> pins;
  for (const std::string& p : net.pins) pins.push_back(angle_brackets(p));
  std::size_t errors = 0;
  for (const std::string& label : labels) {
    if (std::find(pins.begin(), pins.end(), label) != pins.end()) continue;
    if (verbose) host.print("ERROR:  Net entry " + label + " in layout is not in the netlist!", true);
    ++errors;
  }
  for (const std::string& pin : pins) {
    if (std::find(labels.begin(), labels.end(), pin) != labels.end()) continue;
    if (verbose) host.print("ERROR:  Net entry " + pin + " in netlist is not in the layout!", true);
    ++errors;
  }
  if (errors == 0 && verbose) host.print("VERIFIED", false);
  return errors == 0;
}

void MazeHelperModel::verify(MazeHelperHost& host, MazeList column, bool verbose) {
  std::optional<std::size_t> start = first_selected(column);
  if (!start || running_) return;
  const MazeList other = column == MazeList::routed ? MazeList::unrouted : MazeList::routed;
  // A routed net that fails moves left; an unrouted one that passes moves right.
  const bool move_when_ok = column == MazeList::unrouted;
  while (const std::optional<std::size_t> at = first_selected(column)) {
    std::vector<MazeNet>& from = list(column);
    const bool ok = verify_net(host, from[*at], verbose);
    if (ok == move_when_ok) {
      MazeNet net = from[*at];
      net.selected = false;
      from.erase(from.begin() + static_cast<std::ptrdiff_t>(*at));
      list(other).push_back(std::move(net));
    } else {
      from[*at].selected = false;
      ++*start;
    }
  }
  select_at(column, *start);
}

// --- sort, fence ---------------------------------------------------------------------------

void MazeHelperModel::sort(MazeHelperHost& host) {
  // mazeroute.tcl:309-350: more pins first, then the leftmost pin. Q-LEGACY-141:
  // magic-compat ON runs routecomp in Tcl's merge order, so the `goto`s and
  // the final box are Magic's; OFF looks each tied net up once and keeps the box.
  if (running_) return;
  const std::vector<std::size_t> order =
      magic_compat_
          ? TclMergeSort(unrouted_.size(),
                         [&](std::size_t a, std::size_t b) { return routecomp(host, unrouted_[a], unrouted_[b]); })
                .run()
          : native_sort_order(host, unrouted_);
  std::vector<MazeNet> sorted;
  sorted.reserve(order.size());
  for (const std::size_t i : order) sorted.push_back(std::move(unrouted_[i]));
  unrouted_ = std::move(sorted);
}

void MazeHelperModel::fence(MazeHelperHost& host) {
  // mazeroute.tcl:373-407.
  if (running_) return;
  (void)host.run({"pushbox"});
  (void)host.run({"select", "top", "cell"});
  if (fenced_) {
    (void)host.run({"box", "grow", "c", "12i"});
    (void)host.run({"erase", "fence"});
    fenced_ = false;
    (void)host.run({"popbox"});
    return;
  }
  (void)host.run({"box", "grow", "c", "1i"});
  const std::vector<std::string> in = elements(host.run({"box", "values"}).value);
  (void)host.run({"box", "grow", "c", "10i"});
  const std::vector<std::string> out = elements(host.run({"box", "values"}).value);
  if (in.size() == 4 && out.size() == 4) {
    const auto i = [](const std::string& v) { return v + "i"; };
    const std::vector<Words> sides = {{i(out[0]), i(in[3]), i(out[2]), i(out[3])},
                                      {i(out[0]), i(out[1]), i(out[2]), i(in[1])},
                                      {i(out[0]), i(out[1]), i(in[0]), i(out[3])},
                                      {i(in[2]), i(out[1]), i(out[2]), i(out[3])}};
    for (const Words& side : sides) {
      (void)host.run({"box", "values", side[0], side[1], side[2], side[3]});
      (void)host.run({"paint", "fence"});
    }
  }
  fenced_ = true;
  (void)host.run({"popbox"});
}

}  // namespace hefesto::shell
