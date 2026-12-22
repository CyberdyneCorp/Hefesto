// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The schematic editor's panels (schematic_panels.hpp). Owner: SHELL.

#include "hefesto/shell/schematic_panels.hpp"

#include <algorithm>
#include <cctype>
#include <charconv>
#include <functional>
#include <set>
#include <system_error>
#include <utility>

#include "hefesto/diag/format.hpp"
#include "hefesto/editor/editor_state.hpp"
#include "hefesto/pcell/framework/tcl_list.hpp"
#include "hefesto/schem/file/properties.hpp"
#include "hefesto/schem/session.hpp"
#include "hefesto/script/interp.hpp"
#include "hefesto/shell/manager_views.hpp"
#include "hefesto/ui/state.hpp"

namespace hefesto::shell {

namespace {

std::string schematic(std::vector<std::string> words) {
  words.insert(words.begin(), "schematic");
  return command_line(words);
}

// The place of the first dot at or after `from` that is outside brackets
// ("x1.xinv[2.1]": brackets keep their dots), or path.size().
std::size_t top_level_dot(std::string_view path, std::size_t from) {
  int brackets = 0;
  for (std::size_t i = from; i < path.size(); ++i) {
    const char c = path[i];
    if (c == '.' && brackets == 0) return i;
    if (c == '[') ++brackets;
    if (c == ']' && brackets > 0) --brackets;
  }
  return path.size();
}

std::string plural(std::size_t n, std::string_view noun) {
  return std::to_string(n) + " " + std::string{noun} + (n == 1 ? "" : "s");
}

// A diagnostic code: letters, digits and dashes with at least one dash
// ("SCHEM-NET-004", "CORE-NOTIMPL-007").
bool is_code(std::string_view word) {
  if (word.empty() || word.find('-') == std::string_view::npos) return false;
  return std::all_of(word.begin(), word.end(), [](char c) {
    return std::isupper(static_cast<unsigned char>(c)) != 0 || std::isdigit(static_cast<unsigned char>(c)) != 0 ||
           c == '-';
  });
}

// A key the field view writes: not empty, no blank, `=`, quote or
// backslash (they would end or escape the key in the property string).
bool is_field_key(std::string_view key) {
  if (key.empty()) return false;
  return std::none_of(key.begin(), key.end(), [](char c) {
    return std::isspace(static_cast<unsigned char>(c)) != 0 || c == '=' || c == '"' || c == '\\';
  });
}

std::size_t line_count(std::string_view text) {
  if (text.empty()) return 0;
  const auto lf = static_cast<std::size_t>(std::count(text.begin(), text.end(), '\n'));
  return text.back() == '\n' ? lf : lf + 1;
}

struct HighlightEntry {
  std::string name;
  bool instance = false;
  int colour = 0;
};

// One element of `hilight list`: `{net OUT 0}`, `{instance R1 1}`; anything
// else is a net name with colour 0.
HighlightEntry highlight_entry(const std::string& element) {
  const auto words = pcell::split_tcl_list(element);
  if (words && words.value().size() == 3) {
    const std::vector<std::string>& w = words.value();
    int colour = 0;
    const auto [end, ec] = std::from_chars(w[2].data(), w[2].data() + w[2].size(), colour);
    const bool number = ec == std::errc{} && end == w[2].data() + w[2].size();
    if (number && (w[0] == "net" || w[0] == "instance")) return HighlightEntry{w[1], w[0] == "instance", colour};
  }
  return HighlightEntry{element, false, 0};
}

}  // namespace

// --- properties ----------------------------------------------------------------------------

void PropertiesPanel::show_instance(std::string name) {
  target_ = PropertyTarget::instance;
  name_ = std::move(name);
  rows_.clear();
}

void PropertiesPanel::show_wire(std::size_t index) {
  target_ = PropertyTarget::wire;
  name_ = std::to_string(index);
  rows_.clear();
}

void PropertiesPanel::show_schematic() {
  target_ = PropertyTarget::schematic;
  name_.clear();
  rows_.clear();
}

void PropertiesPanel::clear() {
  target_ = PropertyTarget::none;
  name_.clear();
  rows_.clear();
}

std::string PropertiesPanel::title() const {
  switch (target_) {
    case PropertyTarget::instance: return name_;
    case PropertyTarget::wire: return "Wire " + name_;
    case PropertyTarget::schematic: return "Schematic";
    case PropertyTarget::none: break;
  }
  return {};
}

std::vector<std::string> PropertiesPanel::target_words() const {
  switch (target_) {
    case PropertyTarget::instance: return {"instance", name_};
    case PropertyTarget::wire: return {"wire", name_};
    case PropertyTarget::schematic: return {"schematic", "K"};
    case PropertyTarget::none: break;
  }
  return {};
}

std::optional<std::string> PropertiesPanel::load_command() const {
  if (target_ == PropertyTarget::none) return std::nullopt;
  std::vector<std::string> words{"getprop"};
  for (std::string& word : target_words()) words.push_back(std::move(word));
  return schematic(std::move(words));
}

void PropertiesPanel::set_properties(std::string_view property_string) {
  rows_.clear();
  std::set<std::string, std::less<>> seen;
  for (const schem::Property& p : schem::parse_properties(property_string)) {
    if (!seen.insert(p.key).second) continue;  // getprop returns the first one
    rows_.push_back(PropertyRow{p.key, schem::decode_value(p.raw_value), p.has_value});
  }
}

std::optional<std::string> PropertiesPanel::field_command(std::string_view key, std::string_view value,
                                                          bool all_selected) const {
  if (!editable() || !is_field_key(key)) return std::nullopt;
  std::vector<std::string> words{"setprop"};
  if (all_selected) {
    words.emplace_back("selection");
  } else {
    for (std::string& word : target_words()) words.push_back(std::move(word));
  }
  words.emplace_back(key);
  if (!value.empty()) words.emplace_back(value);
  return schematic(std::move(words));
}

bool PropertiesPanel::renames(std::string_view key, std::string_view value, bool all_selected) const noexcept {
  return target_ == PropertyTarget::instance && !all_selected && key == "name" && !value.empty();
}

bool PropertiesPanel::follow_select(const std::vector<std::string>& args) {
  if (args.empty() || args[0] != "select") return false;
  if (args.size() == 2 && args[1] == "clear") return follow_target(PropertyTarget::none, {});
  if (args.size() != 3) return false;
  if (args[1] == "instance") return follow_target(PropertyTarget::instance, args[2]);
  const bool index = !args[2].empty() && std::all_of(args[2].begin(), args[2].end(),
                                                     [](char c) { return c >= '0' && c <= '9'; });
  return args[1] == "wire" && index && follow_target(PropertyTarget::wire, args[2]);
}

bool PropertiesPanel::follow_sole_selection(const std::set<std::string>& instances,
                                            const std::set<std::size_t>& wires) {
  if (instances.size() + wires.size() != 1) return false;
  if (!instances.empty()) return follow_target(PropertyTarget::instance, *instances.begin());
  return follow_target(PropertyTarget::wire, std::to_string(*wires.begin()));
}

// Shows `target` named `name`; none (a cleared selection) empties a panel
// that shows an instance or a wire. False when nothing changes.
bool PropertiesPanel::follow_target(PropertyTarget target, const std::string& name) {
  if (target == PropertyTarget::none && !editable()) return false;
  if (target == target_ && name == name_) return false;
  target_ = target;
  name_ = name;
  rows_.clear();
  return true;
}

void PropertiesPanel::follow_rename(std::string name) {
  if (target_ != PropertyTarget::instance || name.empty()) return;
  name_ = std::move(name);
  rows_.clear();
}

std::optional<std::string> PropertiesPanel::set_command(std::string_view key, std::string_view value) const {
  if (key.empty() || (target_ != PropertyTarget::instance && target_ != PropertyTarget::wire)) return std::nullopt;
  std::vector<std::string> words{"setprop"};
  for (std::string& word : target_words()) words.push_back(std::move(word));
  words.emplace_back(key);
  words.emplace_back(value);
  return schematic(std::move(words));
}

std::optional<std::string> PropertiesPanel::remove_command(std::string_view key) const {
  if (key.empty() || (target_ != PropertyTarget::instance && target_ != PropertyTarget::wire)) return std::nullopt;
  std::vector<std::string> words{"setprop"};
  for (std::string& word : target_words()) words.push_back(std::move(word));
  words.emplace_back(key);
  return schematic(std::move(words));
}

// --- hierarchy breadcrumb ------------------------------------------------------------------

void HierarchyBreadcrumb::set_top(std::string label) {
  top_ = std::move(label);
}

void HierarchyBreadcrumb::set_path(std::string_view path) {
  elements_.clear();
  std::size_t start = 0;
  while (start <= path.size()) {
    const std::size_t end = top_level_dot(path, start);
    if (end > start) elements_.emplace_back(path.substr(start, end - start));
    start = end + 1;
  }
}

std::optional<std::size_t> crumb_at(const std::vector<CrumbSpan>& spans, float x) noexcept {
  for (std::size_t i = 0; i < spans.size(); ++i) {
    if (x >= spans[i].x0 && x <= spans[i].x1) return i;
  }
  return std::nullopt;
}

namespace {

// The top schematic of the session's hierarchy (the parent of the first
// descent), else the active document; null with no document.
const schem::OpenDocument* top_document(const schem::Session& session) {
  if (session.documents.empty()) return nullptr;
  const schem::OpenDocument* top = &session.documents.back();  // the active one is last
  if (!session.edit.hierarchy.empty()) {
    const schem::DocumentId id = session.edit.hierarchy.front().parent;
    const auto it = std::find_if(session.documents.begin(), session.documents.end(),
                                 [id](const schem::OpenDocument& d) { return d.id == id; });
    if (it != session.documents.end()) top = &*it;
  }
  return top;
}

}  // namespace

std::string breadcrumb_top_label(const schem::Session& session) {
  const schem::OpenDocument* top = top_document(session);
  if (top == nullptr) return "No schematic open";
  return top->document.path.empty() ? std::string{"untitled.sch"} : top->document.path.filename().string();
}

platform::Path top_schematic_path(const schem::Session& session) {
  const schem::OpenDocument* top = top_document(session);
  return top == nullptr ? platform::Path{} : top->document.path;
}

std::vector<Crumb> HierarchyBreadcrumb::crumbs() const {
  std::vector<Crumb> out;
  out.push_back(Crumb{top_, elements_.size()});
  for (std::size_t i = 0; i < elements_.size(); ++i) out.push_back(Crumb{elements_[i], elements_.size() - i - 1});
  return out;
}

std::string HierarchyBreadcrumb::text() const {
  std::string out = top_;
  for (const std::string& element : elements_) out += " › " + element;
  return out;
}

std::string HierarchyBreadcrumb::token_path() const {
  std::string out;
  for (const std::string& element : elements_) out += element + ".";
  return out;
}

std::string HierarchyBreadcrumb::path_command() {
  return schematic({"hierarchy", "path"});
}

std::string HierarchyBreadcrumb::descend_command(std::string_view instance) {
  return schematic({"descend", std::string{instance}});
}

std::string HierarchyBreadcrumb::ascend_command() {
  return schematic({"ascend"});
}

std::vector<std::string> HierarchyBreadcrumb::click_commands(std::size_t index) const {
  const std::vector<Crumb> all = crumbs();
  if (index >= all.size()) return {};
  return std::vector<std::string>(all[index].ascents, ascend_command());
}

// --- net highlighting ----------------------------------------------------------------------

std::string NetHighlight::net_command(std::string_view net) {
  return schematic({"hilight", "net", std::string{net}});
}

std::string NetHighlight::instance_command(std::string_view instance) {
  return schematic({"hilight", "instance", std::string{instance}});
}

std::string NetHighlight::selection_command() {
  return schematic({"hilight", "selection"});
}

std::string NetHighlight::clear_command(bool all) {
  return all ? schematic({"hilight", "clear", "all"}) : schematic({"hilight", "clear"});
}

std::string NetHighlight::list_command() {
  return schematic({"hilight", "list"});
}

void NetHighlight::set_list(std::string_view output) {
  nets_.clear();
  instances_.clear();
  colours_.clear();
  const auto elements = pcell::split_tcl_list(output);
  if (!elements) return;
  for (const std::string& element : elements.value()) {
    const HighlightEntry entry = highlight_entry(element);
    (entry.instance ? instances_ : nets_).insert(entry.name);
    colours_.try_emplace({entry.instance, entry.name}, entry.colour);
  }
}

std::optional<int> NetHighlight::colour(std::string_view name, bool instance) const {
  const auto it = colours_.find(std::pair<bool, std::string>{instance, std::string{name}});
  return it == colours_.end() ? std::nullopt : std::optional<int>{it->second};
}

// --- canvas selection ----------------------------------------------------------------------

std::string CanvasSelection::list_command() {
  return schematic({"selection"});
}

void CanvasSelection::set_list(std::string_view output) {
  instances_.clear();
  wires_.clear();
  const auto elements = pcell::split_tcl_list(output);
  if (!elements) return;
  for (const std::string& element : elements.value()) {
    const auto words = pcell::split_tcl_list(element);
    if (!words || words.value().size() != 2) continue;
    const std::string& kind = words.value()[0];
    const std::string& id = words.value()[1];
    if (kind == "instance") instances_.insert(id);
    std::size_t index = 0;
    const auto [end, ec] = std::from_chars(id.data(), id.data() + id.size(), index);
    if (kind == "wire" && ec == std::errc{} && end == id.data() + id.size()) wires_.insert(index);
  }
}

std::string CanvasSelection::summary() const {
  return "selected " + std::to_string(instances_.size()) + " instances " + std::to_string(wires_.size()) + " wires";
}

// --- messages ------------------------------------------------------------------------------

Message parse_message(std::string_view line) {
  Message m;
  std::string_view rest = line;
  const std::size_t colon = rest.find(": ");
  const std::string_view head = colon == std::string_view::npos ? std::string_view{} : rest.substr(0, colon);
  if (head == "error" || head == "warning" || head == "info" || head == "note") {
    m.severity = head == "error"     ? MessageSeverity::error
                 : head == "warning" ? MessageSeverity::warning
                                     : MessageSeverity::info;
    rest.remove_prefix(colon + 2);
  }
  const std::size_t code_end = rest.find(": ");
  if (code_end != std::string_view::npos && is_code(rest.substr(0, code_end))) {
    m.code = std::string{rest.substr(0, code_end)};
    rest.remove_prefix(code_end + 2);
  }
  m.text = std::string{rest};
  return m;
}

std::string_view message_shape(MessageSeverity severity) noexcept {
  switch (severity) {
    case MessageSeverity::error: return "■";
    case MessageSeverity::warning: return "▲";
    case MessageSeverity::info: break;
  }
  return "◆";
}

CommandOutcome outcome_of(const cmd::CommandResult& result) {
  CommandOutcome out;
  out.status = result.ok() ? OutcomeStatus::ok : OutcomeStatus::failed;
  for (const diag::Diagnostic& d : result.diagnostics) {
    if (d.severity == diag::Severity::debug) continue;
    out.diagnostics.push_back(diag::format_text(d));
    if (out.message.empty() && d.severity == diag::Severity::error) out.message = d.text;
  }
  out.output = result.value.to_string();
  return out;
}

void MessagesPanel::add(const CommandOutcome& outcome) {
  for (const std::string& line : outcome.diagnostics) messages_.push_back(parse_message(line));
  if (!outcome.ok() && outcome.diagnostics.empty() && !outcome.message.empty()) {
    messages_.push_back(Message{MessageSeverity::error, {}, outcome.message});
  }
  if (messages_.size() > kMaxMessages) {
    const auto excess = static_cast<std::ptrdiff_t>(messages_.size() - kMaxMessages);
    messages_.erase(messages_.begin(), messages_.begin() + excess);
  }
}

std::size_t MessagesPanel::count(MessageSeverity severity) const noexcept {
  return static_cast<std::size_t>(std::count_if(messages_.begin(), messages_.end(),
                                                [severity](const Message& m) { return m.severity == severity; }));
}

std::string MessagesPanel::summary() const {
  const std::size_t errors = count(MessageSeverity::error);
  const std::size_t warnings = count(MessageSeverity::warning);
  if (errors == 0 && warnings == 0) return messages_.empty() ? "No messages" : plural(messages_.size(), "message");
  if (warnings == 0) return plural(errors, "error");
  if (errors == 0) return plural(warnings, "warning");
  return plural(errors, "error") + " · " + plural(warnings, "warning");
}

// --- netlist action ------------------------------------------------------------------------

std::string netlist_command(const NetlistRequest& request) {
  std::vector<std::string> words{"netlist"};
  if (!request.file.empty()) words.push_back(request.file);
  switch (request.mode) {
    case NetlistMode::hier: words.emplace_back("-hier"); break;
    case NetlistMode::top: words.emplace_back("-top"); break;
    case NetlistMode::flat: words.emplace_back("-flat"); break;
  }
  if (request.lvs) words.emplace_back("-lvs");
  return schematic(std::move(words));
}

std::optional<std::string> NetlistAction::start(const NetlistRequest& request, std::string label,
                                                Clock::time_point now) {
  if (state_ == State::running) return std::nullopt;
  state_ = State::running;
  request_ = request;
  label_ = std::move(label);
  started_ = now;
  cancel_requested_ = false;
  status_.clear();
  text_.clear();
  return netlist_command(request);
}

void NetlistAction::finish(const CommandOutcome& outcome, MessagesPanel& messages) {
  if (state_ != State::running) return;
  duration_ = Clock::now() - started_;
  messages.add(outcome);
  if (!outcome.ok()) {
    state_ = State::failed;
    status_ = "Netlist failed: " + (outcome.message.empty() ? std::string{"see Messages"} : outcome.message);
    return;
  }
  state_ = State::done;
  if (!request_.file.empty()) {
    status_ = "Netlist written: " + request_.file;
    return;
  }
  text_ = outcome.output;
  status_ = "Netlist ready (" + plural(line_count(text_), "line") + ")";
}

bool NetlistAction::request_cancel() noexcept {
  if (state_ != State::running || cancel_requested_) return false;
  cancel_requested_ = true;
  return true;
}

NetlistProgressRepaint::NetlistProgressRepaint(script::ProgressReporting& progress, std::function<void()> repaint)
    : progress_(progress), saved_(progress.handler) {
  if (!saved_ || !repaint) return;
  progress_.handler = [saved = saved_, repaint = std::move(repaint)](const script::ScriptProgress& report) {
    if (!report.done) repaint();  // before the saved handler draws the frame
    saved(report);
  };
}

NetlistProgressRepaint::~NetlistProgressRepaint() {
  progress_.handler = std::move(saved_);
}

NetlistButtonView netlist_button(const NetlistAction& action, bool has_document) {
  NetlistButtonView view;
  view.label = "Netlist";
  view.enabled = has_document && action.enabled();
  view.tooltip = !has_document          ? "Netlist the active schematic: no schematic open (schematic open <file.sch>)"
                 : action.enabled() ? "Netlist the active schematic (n): schematic netlist -hier"
                                    : "A netlist run is going on: Interrupt (Ctrl-C) stops it";
  return view;
}

NetlistBarLayout netlist_bar_layout(float bar_width, float pad, float netlist_width, float hint_width,
                                    float text_width, float interrupt_width) noexcept {
  NetlistBarLayout out;
  const float start = pad + netlist_width + pad;
  const float end = interrupt_width > 0.0F ? bar_width - pad - interrupt_width : bar_width;
  out.interrupt_x = interrupt_width > 0.0F ? end : -1.0F;
  // The hint stays while the hint and the whole text fit before the end.
  out.simulate_hint = start + hint_width + 2.0F * pad + text_width + pad <= end;
  out.text_x = out.simulate_hint ? start + hint_width + 2.0F * pad : start;
  out.text_max = std::max(0.0F, end - pad - out.text_x);
  return out;
}

bool run_netlist(NetlistAction& action, bool has_document, std::string label,
                 const std::function<void(const std::string&)>& run, MessagesPanel& messages) {
  if (!has_document) {
    CommandOutcome none;
    none.status = OutcomeStatus::failed;
    none.message = "netlist: no schematic open";
    messages.add(none);
    return false;
  }
  const auto line = action.start(NetlistRequest{}, std::move(label), NetlistAction::Clock::now());
  if (!line) return false;
  if (run) run(*line);  // the observer finishes the action with the result
  if (action.state() == NetlistAction::State::running) {
    CommandOutcome failed;
    failed.status = OutcomeStatus::failed;
    failed.message = "the netlist command did not run";
    action.finish(failed, messages);
  }
  return true;
}

bool interrupt_schematic(NetlistAction& action, editor::EditorState& editor) {
  if (action.request_cancel()) {
    (void)::hefesto::ui::request_interrupt(editor);
    if (script::Interpreter* interp = editor.script.interp.get()) interp->request_interrupt();
    return true;
  }
  if (action.state() != NetlistAction::State::running) (void)::hefesto::ui::request_interrupt(editor);
  return false;
}

std::optional<InterruptCardView> NetlistAction::card(Clock::time_point now) const {
  if (state_ != State::running || now - started_ < kLongRunning) return std::nullopt;
  const auto seconds = std::chrono::duration_cast<std::chrono::seconds>(now - started_).count();
  InterruptCardView view;
  view.title = "Netlisting " + label_ + " · " + std::to_string(seconds) + " s";
  view.detail = cancel_requested_ ? "Stopping: no file is written" : netlist_command(request_);
  return view;
}

TabRequest parse_tab_command(const std::vector<std::string>& args) {
  if (args.empty()) return TabRequest{true, std::nullopt};
  if (args.size() > 1) return {};
  for (const EditorTab tab : {EditorTab::layout, EditorTab::schematic, EditorTab::view3d, EditorTab::waveforms}) {
    if (args[0] == editor_tab_name(tab)) return TabRequest{true, tab};
  }
  return {};
}

std::string_view editor_tab_name(EditorTab tab) noexcept {
  switch (tab) {
    case EditorTab::schematic: return "schematic";
    case EditorTab::view3d: return "3d";
    case EditorTab::waveforms: return "waveforms";
    case EditorTab::layout: break;
  }
  return "layout";
}

}  // namespace hefesto::shell
