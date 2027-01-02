// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The desktop Sign-off panel (see signoff_panel.hpp; design D15).
//
// Owner: SHELL (m13-tapeout-signoff round 3).

#include "signoff_panel.hpp"

#include <algorithm>
#include <filesystem>
#include <utility>

#include "hefesto/db/cell.hpp"
#include "hefesto/editor/editor_state.hpp"
#include "hefesto/reliability/signoff/signoff.hpp"
#include "hefesto/tapeout/sealring/place/place.hpp"

namespace hefesto::shell::signoff {

namespace so = ::hefesto::tapeout::signoff;

namespace {

constexpr float kPad = 12.0F;
constexpr float kGap = 8.0F;
constexpr float kTextSize = 12.0F;
constexpr int kWidth = 980;
constexpr int kHeight = 720;

std::string joined(const std::vector<std::string>& lines) {
  std::string out;
  for (const std::string& l : lines) out += (out.empty() ? "" : "\n") + l;
  return out;
}

ui::Box column_box() {
  ui::Box column = ui::Box::vertical();
  column.set_padding(kPad, kPad, kPad, kPad);
  column.set_spacing(kGap);
  return column;
}

ui::Box row_box() {
  ui::Box row = ui::Box::horizontal();
  row.set_spacing(kGap);
  return row;
}

std::unique_ptr<ui::Window> utility_window(ScreenContext& ctx, std::string_view title, int w, int h, bool& close_flag) {
  auto window = std::make_unique<ui::Window>(title, w, h);
  window->set_min_size(w * 2 / 3, h * 2 / 3);
  window->set_clear_color(ctx.tokens().surface1);
  window->on_close_request([&close_flag] { close_flag = true; });
  if (!ctx.opened(*window)) window->set_topmost(true);
  return window;
}

int index_of(const std::vector<std::string>& items, const std::string& value) {
  const auto it = std::find(items.begin(), items.end(), value);
  return it == items.end() ? -1 : static_cast<int>(it - items.begin());
}

std::string marker_where(const so::Marker& m) {
  if (m.geometry.points.empty()) return {};
  const auto& p = m.geometry.points.front();
  std::string text = std::to_string(p.x) + "," + std::to_string(p.y);
  if (m.geometry.points.size() > 1) {
    const auto& q = m.geometry.points.back();
    text += " – " + std::to_string(q.x) + "," + std::to_string(q.y);
  }
  return text;
}

std::string details_text(const so::ItemResult* item) {
  if (item == nullptr) return "Select a check to see its messages and evidence.";
  std::vector<std::string> lines{item->title.empty() ? item->id : item->title};
  for (const so::Message& m : item->messages) lines.push_back(m.code + "  " + m.text);
  for (const std::string& e : item->evidence) lines.push_back("evidence: " + e);
  return joined(lines);
}

std::string summary_text(const so::SignoffPanelModel& model, const std::string& run_id) {
  if (run_id.empty()) return "No sign-off run yet. Choose a profile and a file, then Run.";
  const so::RunSummary s = model.summary();
  std::string text = s.chip.glyph + " " + s.chip.word + " · " + run_id;
  if (s.blocking > 0) text += " · " + std::to_string(s.blocking) + " blocking";
  if (s.stale > 0) text += " · " + std::to_string(s.stale) + " stale";
  return text;
}

}  // namespace

/// One window and the widgets the panel updates.
struct SignoffPanel::Win {
  std::unique_ptr<ui::Window> window;
  bool close_requested = false;
  std::vector<std::unique_ptr<ui::Button>> buttons;
  std::vector<std::unique_ptr<ui::TextInput>> inputs;
  std::vector<std::unique_ptr<ui::ComboBox>> combos;
  std::vector<std::unique_ptr<ui::Table>> tables;
  std::vector<ui::Label> labels;

  ui::Label& add_label(ui::Box& box, bool wrap = true) {
    labels.push_back(ui::Label::create({}));
    ui::Label& l = labels.back();
    l.set_wrap(wrap);
    l.set_font_size(kTextSize);
    box.add(l);
    return l;
  }
  ui::Button& add_button(ui::Box& box, std::string_view text, bool primary, std::function<void()> click) {
    auto b = ui::Button::create(text, primary);
    b->on_click(std::move(click));
    box.add(*b);
    buttons.push_back(std::move(b));
    return *buttons.back();
  }
};

// Widget indices of the main window.
enum MainButton : std::size_t { kRun, kWaiveItem, kWaiveMarker, kAttach, kOpenFolder };
enum MainLabel : std::size_t { kSummary, kBanners, kProgress, kDetails };
enum MainTable : std::size_t { kChecklist, kMarkers, kHistory };

SignoffPanel::SignoffPanel(ScreenContext& ctx, Run run, Print print)
    : ctx_(ctx),
      run_(std::move(run)),
      print_(std::move(print)),
      host_(so::KlayoutSettings{}),
      session_(ctx.core.services(), ctx.core.editor().drc.compat_settings().magic_compat),
      profiles_(so::SignoffPanelSession::profile_ids()) {
  host_.set_open_panel([this] { open(); });
  // The em-ir item: the session's design is copied here, on the UI thread, when a run starts.
  session_.set_session_providers(
      [this] { return ::hefesto::reliability::snapshot_signoff_item(ctx_.editor(), ctx_.core.services().files); });
  overlay_installed_ = overlay_.install(ctx_.editor().highlights);
}

SignoffPanel::~SignoffPanel() {
  session_.cancel();
  session_.wait();
  host_.set_open_panel({});
  redraw_markers(overlay_.clear());
  for (std::unique_ptr<Win>* w : {&dialog_, &main_}) {
    if (*w && (*w)->window) (*w)->window->destroy();
  }
}

void SignoffPanel::open() {
  if (!main_) {
    (void)session_.load();
    build();
  }
  refresh();
}

void SignoffPanel::sync() {
  if (const auto done = session_.poll()) finished(*done);
  if (main_ && session_.busy()) main_->labels.at(kProgress).set_text(session_.model().progress().value_or(""));
  close_requested();
}

// --- building -------------------------------------------------------------------------------

void SignoffPanel::build() {
  main_ = std::make_unique<Win>();
  main_->window = utility_window(ctx_, "Sign-off", kWidth, kHeight, main_->close_requested);
  ui::Box column = column_box();
  build_header(column);
  build_checklist(column);
  build_actions(column);
  column.set_accessible_name("Sign-off");
  main_->window->set_content(column);
}

void SignoffPanel::build_header(ui::Box& column) {
  Win& w = *main_;
  ui::Box top = row_box();
  auto profile = ui::ComboBox::create(profiles_);
  profile->set_selected(std::max(0, index_of(profiles_, session_.settings().profile)));
  profile->set_accessible_name("Profile");
  profile->on_select([this](int i) {
    if (i >= 0 && static_cast<std::size_t>(i) < profiles_.size()) session_.settings().profile = profiles_[static_cast<std::size_t>(i)];
  });
  top.add(*profile);
  auto input = ui::TextInput::create("File to check (.gds, .gds.gz, .oas)");
  input->set_text(session_.settings().input);
  input->set_accessible_name("File to check");
  input->on_change([this](std::string text) { session_.settings().input = std::move(text); });
  top.add(*input, 1.0F);
  w.add_button(top, "Run", true, [this] { run_or_cancel(); });  // kRun
  column.add(top);
  w.combos.push_back(std::move(profile));
  w.inputs.push_back(std::move(input));
  w.add_label(column, false);  // kSummary
  w.add_label(column);         // kBanners
  w.add_label(column, false);  // kProgress
}

void SignoffPanel::build_checklist(ui::Box& column) {
  Win& w = *main_;
  ui::Box body = row_box();
  auto checklist = ui::Table::create();
  checklist->add_column("Result", 90.0F, 0.0F, false);
  checklist->add_column("Sev", 36.0F, 0.0F, false);
  checklist->add_column("Check", 240.0F, 1.0F, false);
  checklist->add_column("Note", 160.0F, 0.6F, false);
  checklist->set_accessible_name("Sign-off checklist");
  checklist->on_select([this](int row) { select_item(row); });
  body.add(*checklist, 1.2F);
  ui::Box right = ui::Box::vertical();
  right.set_spacing(kGap);
  w.add_label(right);  // kDetails
  auto markers = ui::Table::create();
  markers->add_column("Rule", 120.0F, 0.6F, false);
  markers->add_column("Cell", 100.0F, 0.4F, false);
  markers->add_column("Where (dbu)", 160.0F, 1.0F, false);
  markers->set_accessible_name("Markers of the selected check");
  markers->on_select([this](int row) { select_marker(row); });
  right.add(*markers, 1.0F);
  body.add(right, 1.0F);
  column.add(body, 1.0F);
  w.tables.push_back(std::move(checklist));  // kChecklist
  w.tables.push_back(std::move(markers));    // kMarkers
}

void SignoffPanel::build_actions(ui::Box& column) {
  Win& w = *main_;
  ui::Box actions = row_box();
  w.add_button(actions, "Waive item…", false, [this] { open_dialog(false, false); });   // kWaiveItem
  w.add_button(actions, "Waive marker…", false, [this] { open_dialog(false, true); });  // kWaiveMarker
  w.add_button(actions, "Attach…", false, [this] { open_dialog(true, false); });        // kAttach
  w.add_button(actions, "Open report folder", false, [this] { open_folder(); });       // kOpenFolder
  column.add(actions);
  auto history = ui::Table::create();
  history->add_column("Run history (newest first)", 300.0F, 1.0F, false);
  history->set_accessible_name("Run history");
  history->set_size(-1.0F, 110.0F);
  history->on_activate([this](int i) {
    if (i < 0 || static_cast<std::size_t>(i) >= history_.size()) return;
    (void)session_.load(history_[static_cast<std::size_t>(i)]);
    refresh();
  });
  column.add(*history);
  w.tables.push_back(std::move(history));  // kHistory
}

// --- refreshing -----------------------------------------------------------------------------

void SignoffPanel::refresh() {
  if (!main_) return;
  Win& w = *main_;
  const so::SignoffPanelModel& model = session_.model();
  w.labels.at(kSummary).set_text(summary_text(model, session_.run_id()));
  std::vector<std::string> banners;
  if (const auto b = model.banner()) banners.push_back("▲ " + *b);
  if (const auto b = model.klayout_banner()) banners.push_back("▲ " + *b);
  w.labels.at(kBanners).set_text(joined(banners));
  w.labels.at(kProgress).set_text(model.progress().value_or(""));
  refresh_rows();
  refresh_details();
  refresh_actions();
}

void SignoffPanel::refresh_rows() {
  const auto& rows = session_.model().rows();
  main_->tables.at(kChecklist)->set_rows(static_cast<int>(rows.size()), [&rows](int row, int col) {
    const auto i = static_cast<std::size_t>(row);
    if (i >= rows.size()) return std::string{};
    const so::PanelRow& r = rows[i];
    const std::string cells[4] = {r.chip.glyph + " " + r.chip.word + (r.stale ? " (stale)" : ""), r.severity_letter,
                                  r.title, r.note};
    return col >= 0 && col < 4 ? cells[col] : std::string{};
  });
  history_ = session_.history();
  main_->tables.at(kHistory)->set_rows(static_cast<int>(history_.size()), [this](int row, int) {
    const auto i = static_cast<std::size_t>(row);
    if (i >= history_.size()) return std::string{};
    return (history_[i] == session_.run_id() ? "● " : "  ") + history_[i];
  });
}

void SignoffPanel::refresh_details() {
  const so::SignoffPanelModel& model = session_.model();
  const auto& selected = model.selected();
  main_->labels.at(kDetails).set_text(details_text(selected ? model.item_result(*selected) : nullptr));
  const std::size_t count = selected ? model.marker_count(*selected) : 0;
  const std::string item = selected.value_or("");
  main_->tables.at(kMarkers)->set_rows(static_cast<int>(count), [this, item](int row, int col) {
    const auto page = session_.model().markers(item, static_cast<std::size_t>(row), 1);  // virtualised
    if (page.empty()) return std::string{};
    const so::Marker& m = page.front();
    const std::string cells[3] = {m.rule, m.cell, marker_where(m)};
    return col >= 0 && col < 3 ? cells[col] : std::string{};
  });
}

void SignoffPanel::refresh_actions() {
  Win& w = *main_;
  const std::vector<so::PanelAction> actions = session_.model().actions();
  w.buttons.at(kRun)->set_enabled(session_.busy() || !session_.settings().input.empty());
  const auto action = [&actions](std::size_t i) { return i < actions.size() ? &actions[i] : nullptr; };
  const MainButton buttons[3] = {kWaiveItem, kWaiveMarker, kAttach};
  for (std::size_t i = 0; i < 3; ++i) {
    const so::PanelAction* a = action(i + 1);
    w.buttons.at(buttons[i])->set_enabled(a != nullptr && a->enabled && !session_.busy());
    w.buttons.at(buttons[i])->set_tooltip(a != nullptr ? a->reason : "Select a check first");
  }
  // Waive marker… needs the marker chosen in the markers table.
  if (!marker_) w.buttons.at(kWaiveMarker)->set_enabled(false);
  w.buttons.at(kOpenFolder)->set_enabled(!session_.run_id().empty());
}

// --- selection and the marker overlay -------------------------------------------------------

void SignoffPanel::select_item(int row) {
  const auto& rows = session_.model().rows();
  if (row < 0 || static_cast<std::size_t>(row) >= rows.size()) return;
  session_.model().select(rows[static_cast<std::size_t>(row)].item);
  marker_.reset();
  show_markers();
  refresh_details();
  refresh_actions();
}

void SignoffPanel::show_markers() {
  const so::SignoffPanelModel& model = session_.model();
  if (!model.selected() || !overlay_installed_) return;
  const std::size_t count = model.marker_count(*model.selected());
  const double um_per_unit = tapeout::sealring::place::nm_per_unit(ctx_.editor()) / 1000.0;
  redraw_markers(overlay_.show(model.run().top, model.markers(*model.selected(), 0, count), um_per_unit, marker_));
}

void SignoffPanel::select_marker(int row) {
  if (row < 0) return;
  marker_ = static_cast<std::size_t>(row);
  redraw_markers(overlay_.select(marker_));
  if (const auto area = overlay_.selected_area()) run_line(so::zoom_command(*area));  // logged in the console
  refresh_actions();
}

void SignoffPanel::redraw_markers(const std::optional<db::Rect>& area) {
  if (!area || overlay_.top().empty()) return;
  editor::EditorState& editor = ctx_.editor();
  db::CellDef* root = editor.cells.find(overlay_.top());
  if (root == nullptr) return;  // the open layout does not have the checked top cell
  editor.highlights.request(root, *area, true);
  editor.highlights.redraw(editor);
}

// --- actions --------------------------------------------------------------------------------

void SignoffPanel::run_or_cancel() {
  if (session_.busy()) {
    session_.cancel();
    print_("signoff: cancel requested", false);
    return;
  }
  if (!session_.start_run(ctx_.editor().written_layouts)) return;
  redraw_markers(overlay_.clear());
  main_->buttons.at(kRun)->set_tooltip("Cancel the running sign-off");
  refresh();
}

void SignoffPanel::finished(const so::FinishedRun& run) {
  print_(run.command, false);
  print_(run.result, !run.ok);
  if (main_) {
    main_->buttons.at(kRun)->set_tooltip({});
    refresh();
  }
}

void SignoffPanel::open_folder() {
  so::ToolRequest request;
#ifdef __APPLE__
  request.program = "open";
#else
  request.program = "xdg-open";
#endif
  request.args = {session_.report_folder().string()};
  const std::atomic<bool> cancel{false};
  auto outcome = host_.runner().run(request, cancel, std::chrono::seconds{10});
  if (!outcome.ok()) print_(outcome.error().code + ": " + outcome.error().text, true);
}

void SignoffPanel::run_line(const std::string& line) {
  const cmd::CommandResult result = run_(line);
  for (const auto& d : result.diagnostics) print_(d.code + ": " + d.text, !result.ok());
}

// --- waive and attach dialogs ---------------------------------------------------------------

void SignoffPanel::open_dialog(bool attach, bool marker) {
  if (dialog_) {
    dialog_->window->destroy();
    ctx_.closed(dialog_->window->id());
    dialog_.reset();
  }
  dialog_attach_ = attach;
  dialog_marker_ = marker;
  dialog_ = std::make_unique<Win>();
  Win& w = *dialog_;
  const std::string title = attach ? "Attach report" : (marker ? "Waive marker" : "Waive item");
  w.window = utility_window(ctx_, title, 520, 200, w.close_requested);
  ui::Box column = column_box();
  w.add_label(column).set_text(attach ? "A .lyrdb report of the selected deck item, produced elsewhere."
                                      : "Reason (stored in signoff/waivers.json and shown in every report).");
  auto input = ui::TextInput::create(attach ? "Report file (.lyrdb)" : "Reason");
  input->set_accessible_name(attach ? "Report file" : "Reason");
  column.add(*input);
  w.inputs.push_back(std::move(input));
  ui::Box buttons = row_box();
  w.add_button(buttons, attach ? "Attach" : "Waive", true, [this] { commit_dialog(); });
  w.add_button(buttons, "Cancel", false, [this] { dialog_->close_requested = true; });
  column.add(buttons);
  w.add_label(column);  // refusal or result
  w.window->set_content(column);
}

void SignoffPanel::commit_dialog() {
  if (!dialog_) return;
  const std::string text = dialog_->inputs.at(0)->text();
  const std::optional<std::size_t> marker = dialog_marker_ && marker_ ? std::optional{*marker_ + 1} : std::nullopt;
  const auto line = dialog_attach_ ? session_.attach_command(text) : session_.waive_command(text, marker);
  if (!line) {
    dialog_->labels.at(1).set_text(dialog_attach_ ? "Give the report file." : "Give a reason.");
    return;
  }
  const cmd::CommandResult result = run_(*line);
  if (!result.ok()) {  // e.g. "cannot be waived: the program's precheck enforces it"
    dialog_->labels.at(1).set_text(result.diagnostics.empty() ? "refused" : result.diagnostics.front().text);
    return;
  }
  dialog_->close_requested = true;
  (void)session_.load(session_.run_id());
  refresh();
}

void SignoffPanel::close_requested() {
  for (std::unique_ptr<Win>* w : {&dialog_, &main_}) {
    if (!*w || !(*w)->close_requested) continue;
    const ui::WidgetId id = (*w)->window->id();
    (*w)->window->destroy();
    ctx_.closed(id);
    w->reset();
  }
}

}  // namespace hefesto::shell::signoff
