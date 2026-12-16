// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The Raven screens of the M11 MCP server (mcp_screens.hpp). Owner: SHELL.

#include "mcp_screens.hpp"

#include <array>
#include <string_view>
#include <utility>

#include "hefesto/mcp/json/json.hpp"
#include "hefesto/shell/mcp_highlight.hpp"
#include "hefesto/shell/theme_tokens.hpp"

namespace hefesto::shell::mcp {

namespace {

constexpr float kPad = 16.0F;
constexpr float kCardWidth = 520.0F;
constexpr float kCardTop = 40.0F;  // below the ruler (board pin 5)
constexpr float kHighlightStroke = 2.0F;
constexpr int kSheetWidth = 560;
constexpr int kSheetHeight = 640;
constexpr int kActivityWidth = 820;
constexpr int kActivityHeight = 620;
constexpr int kScratchWidth = 640;
constexpr int kScratchHeight = 460;

/// The sheet's switch rows in their order on the board; Read has no toggle (always on).
constexpr std::array<std::optional<SheetToggle>, 7> kSheetToggles = {
    SheetToggle::enabled, std::nullopt, SheetToggle::edit, SheetToggle::run, SheetToggle::approve_without_asking,
    SheetToggle::scratch, SheetToggle::confidential_ack};

constexpr std::array<std::string_view, 7> kSheetLabels = {"Enable for this project",
                                                          "Read (always granted)",
                                                          "Edit",
                                                          "Run",
                                                          "Approve without asking",
                                                          "Scratch mode",
                                                          "I understand this project is confidential"};

/// The class filter's entries: All, then the classes.
constexpr std::array<std::string_view, 4> kClassFilter = {"All classes", "read", "edit", "run"};

ui::Box padded_column() {
  ui::Box column = ui::Box::vertical();
  column.set_padding(kPad, kPad, kPad, kPad);
  column.set_spacing(10.0F);
  return column;
}

ui::Label mono_label(const ScreenContext& ctx, std::string_view text) {
  ui::Label label = ui::Label::create(text);
  label.set_font(ctx.runtime.mono_font());
  label.set_font_size(11.5F);
  label.set_selectable(true);
  label.set_wrap(true);
  return label;
}

std::string join_lines(const std::vector<std::string>& lines) {
  std::string out;
  for (const std::string& line : lines) {
    if (!out.empty()) out += '\n';
    out += line;
  }
  return out;
}

/// One call's detail as text: title, fields, arguments, codes, cells.
std::string detail_text(const ActivityDetail& d) {
  std::string out = d.title + '\n';
  for (const auto& [label, value] : d.fields) out += label + ": " + value + '\n';
  if (!d.arguments.empty()) out += "\nArguments\n" + d.arguments + '\n';
  if (!d.diagnostics.empty()) out += "\nDiagnostics\n" + join_lines(d.diagnostics) + '\n';
  if (!d.cells_changed.empty()) out += "\nCells changed\n" + join_lines(d.cells_changed) + '\n';
  return out;
}

std::string activity_cell(const ActivityRow& r, int column) {
  switch (column) {
    case 0: return r.time;
    case 1: return r.client;
    case 2: return r.tool;
    case 3: return r.cls;
    case 4: return r.approval;
    case 5: return r.outcome;
    default: return r.duration;
  }
}

std::string scratch_cell(const ScratchRow& r, int column) {
  switch (column) {
    case 0: return r.checked ? "✓" : "—";
    case 1: return r.name;
    case 2: return r.change;
    default: return r.bbox;
  }
}

}  // namespace

McpScreens::McpScreens(ScreenContext& ctx, McpWindowWiring& wiring, CanvasViewSource canvas)
    : ctx_(ctx),
      wiring_(wiring),
      canvas_(std::move(canvas)),
      card_(ui::Panel::create(ctx.tokens().surface1)),
      sheet_(wiring.port(), wiring.store()),
      sheet_window_(ctx),
      activity_window_(ctx),
      scratch_window_(ctx) {
  build_card();
  highlight_ = ui::Painted::create(ctx_.runtime, [this](ui::Painter& p, float w, float h) {
    const std::optional<CanvasView> view = canvas_ ? canvas_(w, h) : std::nullopt;
    if (!view) return;
    const Rgba color = canvas_overlay_tokens(ctx_.mode).accent;  // ember outline on the dark canvas
    for (const PixelRect& r : wiring_.highlight().pixels(view->camera, view->pixel_ratio, wiring_.now())) {
      p.stroke(static_cast<float>(r.x), static_cast<float>(r.y), static_cast<float>(r.w), static_cast<float>(r.h),
               0.0F, kHighlightStroke, color);
    }
  });
  highlight_->set_hit_testable(false);
  highlight_->set_accessible_hidden(true);
  highlight_->place_fill();
}

McpScreens::~McpScreens() = default;

// --- approval card (pin 5) ------------------------------------------------------------

void McpScreens::build_card() {
  const ThemeTokens& t = ctx_.tokens();
  card_.set_padding(kPad, 12.0F, kPad, 12.0F);
  card_.set_size(kCardWidth, -1.0F);
  card_column_.set_spacing(6.0F);
  card_title_.emplace(ui::Label::create({}));
  card_title_->set_font(ctx_.runtime.font(FontFace{FontFamily::ui, 600}));
  card_title_->set_color(t.text_primary);
  card_meta_.emplace(ui::Label::create({}));
  card_meta_->set_font_size(12.0F);
  card_summary_.emplace(mono_label(ctx_, {}));
  card_summary_->set_color(t.text_secondary);
  card_column_.add(*card_title_);
  card_column_.add(*card_meta_);
  card_column_.add(*card_summary_);
  ui::Box row = operations::button_row();
  constexpr std::array<std::pair<std::string_view, ApprovalChoice>, 3> kActions = {
      std::pair{std::string_view{"Allow once"}, ApprovalChoice::allow_once},
      std::pair{std::string_view{"Allow for this connection"}, ApprovalChoice::allow_for_connection},
      std::pair{std::string_view{"Deny"}, ApprovalChoice::deny}};
  for (const auto& [label, choice] : kActions) {
    auto button = ui::Button::create(label, choice == ApprovalChoice::allow_once);
    button->on_click([this, c = choice] { choose(c); });
    row.add(*button);
    card_buttons_.push_back(std::move(button));
  }
  card_column_.add(row);
  card_.set_child(card_column_);
  ui::set_container_role(card_, ui::Role::group);
  card_.place_top_center(kCardTop);
  card_.set_visible(false);
}

void McpScreens::sync_card() {
  const std::optional<ApprovalCardView> view = wiring_.approvals().view(wiring_.now());
  if (view.has_value() != card_shown_) {
    card_shown_ = view.has_value();
    card_.set_visible(card_shown_);
    if (card_shown_) ui::announce(view->accessible, true);
  }
  if (!view) return;
  const ThemeTokens& t = ctx_.tokens();
  std::string meta = view->class_text + " · " + view->countdown;
  if (!view->waiting_text.empty()) meta += " · " + view->waiting_text;
  card_title_->set_text(view->title);
  card_meta_->set_text(meta);
  card_meta_->set_color(view->countdown_kind == StatusKind::warning ? t.warning_text : t.text_tertiary);
  card_summary_->set_text(view->summary);
  card_.set_accessible_name(view->accessible);
}

void McpScreens::choose(ApprovalChoice choice) {
  (void)wiring_.approvals().choose(choice, wiring_.now());
  sync_card();
}

// --- per frame --------------------------------------------------------------------------

McpScreens::Synced McpScreens::sync() {
  Synced out;
  const bool card_was = card_shown_;
  sync_card();
  const bool lit = wiring_.highlight().active(wiring_.now());
  if (lit || highlight_shown_) highlight_->invalidate();  // drawn, then cleared once expired
  highlight_shown_ = lit;
  out.status_changed = card_was != card_shown_;
  if (wiring_.generation() != seen_generation_) {
    seen_generation_ = wiring_.generation();
    out.status_changed = true;
    if (sheet_window_.is_open()) refresh_sheet();
  }
  (void)sheet_window_.sync();
  (void)activity_window_.sync();
  if (scratch_window_.sync()) {
    scratch_.reset();
    scratch_port_.reset();
  }
  out.animate = card_shown_ || lit;
  return out;
}

// --- MCP Server sheet (pins 2-4) --------------------------------------------------------

void McpScreens::open_sheet() {
  sheet_.open(wiring_.sheet_inputs());
  if (sheet_window_.open("MCP Server", kSheetWidth, kSheetHeight, [this] { sheet_window_.request_close(); })) {
    build_sheet();
  }
  refresh_sheet();
}

void McpScreens::build_sheet() {
  sheet_checks_.clear();
  sheet_buttons_.clear();
  ui::Box column = padded_column();
  sheet_state_.emplace(operations::body_label(ctx_, {}));
  column.add(*sheet_state_);
  add_sheet_rows(column);
  sheet_notes_.emplace(operations::body_label(ctx_, {}));
  column.add(*sheet_notes_);
  add_sheet_footer(column);
  sheet_window_.window()->set_content(column);
}

void McpScreens::add_sheet_rows(ui::Box& column) {
  for (std::size_t i = 0; i < kSheetToggles.size(); ++i) {
    auto check = ui::CheckBox::create(kSheetLabels.at(i));
    if (const auto toggle = kSheetToggles.at(i)) {
      check->on_toggle([this, toggle = *toggle](bool on) {
        sheet_.set(toggle, on);
        refresh_sheet();
      });
    }
    column.add(*check);
    sheet_checks_.push_back(std::move(check));
  }
}

void McpScreens::add_sheet_footer(ui::Box& column) {
  column.add(operations::caption_label(ctx_, "ATTACH AN MCP CLIENT"));
  ui::Box attach = operations::button_row();
  sheet_attach_.emplace(mono_label(ctx_, {}));
  attach.add(*sheet_attach_, 1.0F);
  auto copy = ui::Button::create("Copy", false);
  copy->on_click([this] { ui::set_clipboard_text(sheet_.view().attach_line); });
  attach.add(*copy);
  column.add(attach);
  column.add(operations::caption_label(ctx_, "CONNECTED CLIENTS"));
  sheet_clients_ = ui::Table::create();
  sheet_clients_->add_column("Client", 240.0F, 1.0F, false);
  sheet_clients_->add_column("Session", 160.0F, 0.0F, false);
  sheet_clients_->on_select([this](int row) { client_selected_ = row; });
  sheet_clients_->set_min_size(-1.0F, 96.0F);
  column.add(*sheet_clients_, 1.0F);
  ui::Box rows = operations::button_row();
  auto disconnect = ui::Button::create("Disconnect", false);
  disconnect->on_click([this] {
    if (client_selected_ >= 0) sheet_.disconnect(static_cast<std::size_t>(client_selected_));
    wiring_.touch();
    refresh_sheet();
  });
  auto review = ui::Button::create("Review scratch…", false);
  review->on_click([this] {
    if (client_selected_ >= 0) open_scratch(static_cast<std::size_t>(client_selected_));
  });
  rows.add(*disconnect);
  rows.add(*review);
  column.add(rows);
  sheet_error_.emplace(operations::body_label(ctx_, {}));
  sheet_error_->set_color(ctx_.tokens().danger_text);
  column.add(*sheet_error_);
  ui::Box footer = operations::button_row();
  auto close = ui::Button::create("Close", false);
  close->on_click([this] { sheet_window_.request_close(); });
  sheet_apply_ = ui::Button::create("Apply", true);
  sheet_apply_->on_click([this] { apply_sheet(); });
  footer.add(*close, 1.0F);
  footer.add(*sheet_apply_);
  column.add(footer);
  sheet_buttons_.push_back(std::move(copy));
  sheet_buttons_.push_back(std::move(disconnect));
  sheet_buttons_.push_back(std::move(review));
  sheet_buttons_.push_back(std::move(close));
}

void McpScreens::refresh_sheet() {
  if (!sheet_window_.is_open() || !sheet_state_) return;
  const McpSheetView v = sheet_.view();
  sheet_state_->set_text(v.state_line);
  refresh_sheet_rows(v);
  std::string notes;
  if (!v.data_categories.empty()) notes = "A connected client can read:\n" + join_lines(v.data_categories);
  sheet_notes_->set_text(notes);
  sheet_attach_->set_text(v.attach_line);
  sheet_error_->set_text(v.error.empty() ? v.unavailable : v.error);
  client_rows_ = v.clients;
  sheet_clients_->set_rows(static_cast<int>(client_rows_.size()), [rows = client_rows_](int row, int column) {
    const SheetClientRow& r = rows.at(static_cast<std::size_t>(row));
    return column == 0 ? r.label : r.note;
  });
  if (client_selected_ >= static_cast<int>(client_rows_.size())) client_selected_ = -1;
  sheet_apply_->set_enabled(v.can_apply);
}

void McpScreens::refresh_sheet_rows(const McpSheetView& v) {
  const std::array<const SheetRow*, 7> rows = {&v.enable,  &v.read,    &v.edit,
                                               &v.run,     &v.approve, &v.scratch,
                                               v.confidential ? &*v.confidential : nullptr};
  for (std::size_t i = 0; i < rows.size() && i < sheet_checks_.size(); ++i) {
    ui::CheckBox& check = *sheet_checks_[i];
    check.set_visible(rows.at(i) != nullptr);
    if (rows.at(i) == nullptr) continue;
    check.set_checked(rows.at(i)->on);
    check.set_enabled(rows.at(i)->enabled && kSheetToggles.at(i).has_value());
    check.set_tooltip(rows.at(i)->note);
  }
}

void McpScreens::apply_sheet() {
  (void)sheet_.apply();  // an error is shown in the view
  wiring_.touch();       // the status chip follows
  refresh_sheet();
}

// --- MCP Activity panel (pins 7-9) -------------------------------------------------------

void McpScreens::toggle_activity() {
  if (activity_window_.is_open()) {
    activity_window_.request_close();
    return;
  }
  if (activity_window_.open("MCP Activity", kActivityWidth, kActivityHeight,
                            [this] { activity_window_.request_close(); })) {
    build_activity();
  }
  reload_activity();
}

void McpScreens::build_activity() {
  activity_buttons_.clear();
  activity_record_.reset();
  class_index_ = 0;
  problems_only_ = false;
  ui::Box column = padded_column();
  add_activity_filters(column);
  activity_table_ = ui::Table::create();
  for (const auto& [header, width] : std::array<std::pair<std::string_view, float>, 7>{
           {{"Time (UTC)", 80.0F}, {"Client", 110.0F}, {"Tool", 110.0F}, {"Class", 50.0F},
            {"Approval", 150.0F}, {"Outcome", 170.0F}, {"Duration", 70.0F}}}) {
    activity_table_->add_column(header, width, header == "Outcome" ? 1.0F : 0.0F, false);
  }
  activity_table_->on_select([this](int row) {
    if (row >= 0 && static_cast<std::size_t>(row) < activity_rows_.size()) {
      activity_record_ = activity_rows_[static_cast<std::size_t>(row)].record;
    }
    refresh_detail();
  });
  activity_table_->set_min_size(-1.0F, 220.0F);
  column.add(*activity_table_, 1.0F);
  activity_detail_.emplace(mono_label(ctx_, {}));
  ui::ScrollBox detail = ui::ScrollBox::create();
  detail.add(*activity_detail_);
  detail.set_min_size(-1.0F, 140.0F);
  column.add(detail);
  add_activity_export(column);
  activity_window_.window()->set_content(column);
}

void McpScreens::add_activity_filters(ui::Box& column) {
  ui::Box row = operations::button_row();
  activity_search_ = ui::TextInput::create("Search client, tool or code");
  activity_search_->on_change([this](const std::string&) { refresh_activity(); });
  std::vector<std::string> classes(kClassFilter.begin(), kClassFilter.end());
  activity_class_ = ui::ComboBox::create(classes);
  activity_class_->on_select([this](int index) {
    class_index_ = index;
    refresh_activity();
  });
  activity_problems_ = ui::CheckBox::create("Problems only");
  activity_problems_->on_toggle([this](bool on) {
    problems_only_ = on;
    refresh_activity();
  });
  auto reload = ui::Button::create("Reload", false);
  reload->on_click([this] { reload_activity(); });
  row.add(*activity_search_, 1.0F);
  row.add(*activity_class_);
  row.add(*activity_problems_);
  row.add(*reload);
  column.add(row);
  activity_buttons_.push_back(std::move(reload));
}

void McpScreens::add_activity_export(ui::Box& column) {
  ui::Box row = operations::button_row();
  auto region = ui::Button::create("Show region", false);
  region->on_click([this] { show_region(); });
  activity_footer_.emplace(operations::caption_label(ctx_, {}));
  export_from_ = ui::TextInput::create("From (UTC) 2026-12-05T00:00:00Z");
  export_to_ = ui::TextInput::create("To (UTC)");
  auto export_button = ui::Button::create("Export…", false);
  export_button->on_click([this] { export_range(); });
  row.add(*region);
  row.add(*activity_footer_, 1.0F);
  row.add(*export_from_);
  row.add(*export_to_);
  row.add(*export_button);
  column.add(row);
  activity_buttons_.push_back(std::move(region));
  activity_buttons_.push_back(std::move(export_button));
}

void McpScreens::reload_activity() {
  activity_.set_records(wiring_.load_activity_records());
  refresh_activity();
}

void McpScreens::refresh_activity() {
  if (!activity_window_.is_open() || !activity_table_) return;
  ActivityFilter filter;
  filter.text = activity_search_->text();
  if (class_index_ > 0 && static_cast<std::size_t>(class_index_) < kClassFilter.size()) {
    filter.cls = std::string{kClassFilter.at(static_cast<std::size_t>(class_index_))};
  }
  filter.problems_only = problems_only_;
  activity_.set_filter(filter);
  activity_rows_ = activity_.rows();
  activity_table_->set_rows(static_cast<int>(activity_rows_.size()), [rows = activity_rows_](int row, int column) {
    return activity_cell(rows.at(static_cast<std::size_t>(row)), column);
  });
  activity_footer_->set_text(activity_.footer());
  refresh_detail();
}

void McpScreens::refresh_detail() {
  if (!activity_detail_) return;
  const std::optional<ActivityDetail> detail =
      activity_record_ ? activity_.detail(*activity_record_) : std::optional<ActivityDetail>{};
  activity_detail_->set_text(detail ? detail_text(*detail) : std::string{"Select a call to see its detail."});
}

// Highlights the selected call's regions on the canvas as an edit does (pin 8).
void McpScreens::show_region() {
  if (!activity_record_ || *activity_record_ >= activity_.records().size()) return;
  const auto arguments = hefesto::mcp::parse_json(activity_.records()[*activity_record_].arguments);
  if (!arguments.ok()) return;
  wiring_.highlight().add(touched_regions(arguments.value(), wiring_.units_per_micron()), wiring_.now());
}

void McpScreens::export_range() {
  if (!activity_window_.is_open()) return;
  ui::FileDialogOptions options;
  options.save = true;
  options.title = "Export MCP activity";
  options.file_name = "mcp-activity.jsonl";
  options.filters = {{"JSON Lines", "*.jsonl"}};
  options.default_extension = "jsonl";
  const auto path = ui::file_dialog(activity_window_.window()->id(), options);
  if (!path) return;
  platform::LocalFileSystem disk;
  const auto written = disk.write_atomic(*path, activity_.export_range(export_from_->text(), export_to_->text()));
  activity_footer_->set_text(written.ok() ? "Exported to " + *path : "■ " + written.error().text);
}

// --- scratch review (pin 10) -------------------------------------------------------------

void McpScreens::open_scratch(std::size_t client_row) {
  if (client_row >= client_rows_.size()) return;
  const SheetClientRow& row = client_rows_[client_row];
  scratch_port_ = wiring_.scratch_port(row.connection_id, row.label);
  if (!scratch_port_) return;
  const double upm = wiring_.units_per_micron();
  scratch_ = std::make_unique<McpScratchModel>(scratch_port_.get(), upm > 0.0 ? 1.0 / upm : 1.0);
  scratch_->refresh();
  if (scratch_window_.open("Scratch session", kScratchWidth, kScratchHeight,
                           [this] { scratch_window_.request_close(); })) {
    build_scratch();
  }
  refresh_scratch();
}

void McpScreens::build_scratch() {
  scratch_buttons_.clear();
  ui::Box column = padded_column();
  scratch_table_ = ui::Table::create();
  scratch_table_->add_column("Include", 60.0F, 0.0F, false);
  scratch_table_->add_column("Cell", 180.0F, 1.0F, false);
  scratch_table_->add_column("Change", 80.0F, 0.0F, false);
  scratch_table_->add_column("Bounding box", 220.0F, 0.0F, false);
  scratch_table_->on_select([this](int row) {
    if (scratch_ && row >= 0) scratch_->select(static_cast<std::size_t>(row));
    refresh_scratch();
  });
  scratch_table_->on_activate([this](int row) {  // Enter or a double click toggles Include
    if (!scratch_ || row < 0) return;
    const auto rows = scratch_->view().rows;
    const auto i = static_cast<std::size_t>(row);
    if (i < rows.size()) scratch_->set_checked(i, !rows[i].checked);
    refresh_scratch();
  });
  column.add(*scratch_table_, 1.0F);
  scratch_side_.emplace(mono_label(ctx_, {}));
  column.add(*scratch_side_);
  scratch_message_.emplace(operations::body_label(ctx_, {}));
  column.add(*scratch_message_);
  ui::Box footer = operations::button_row();
  auto discard = ui::Button::create("Discard", false);
  discard->on_click([this] {
    if (scratch_) scratch_->discard();
    refresh_scratch();
  });
  scratch_apply_ = ui::Button::create("Apply to my layout", true);
  scratch_apply_->on_click([this] {
    if (scratch_) (void)scratch_->apply();  // the message shows the result
    refresh_scratch();
  });
  footer.add(*discard, 1.0F);
  footer.add(*scratch_apply_);
  column.add(footer);
  scratch_buttons_.push_back(std::move(discard));
  scratch_window_.window()->set_content(column);
}

void McpScreens::refresh_scratch() {
  if (!scratch_ || !scratch_table_) return;
  const ScratchReviewView v = scratch_->view();
  scratch_window_.window()->set_title(v.title);
  scratch_table_->set_rows(static_cast<int>(v.rows.size()), [rows = v.rows](int row, int column) {
    return scratch_cell(rows.at(static_cast<std::size_t>(row)), column);
  });
  std::string side = v.empty_text;
  if (v.side_by_side) {
    const double upm = wiring_.units_per_micron();
    const double mpu = upm > 0.0 ? 1.0 / upm : 1.0;
    const ScratchSideBySide& s = *v.side_by_side;
    side = s.left_title + (s.left_bbox ? "  " + bbox_text(*s.left_bbox, mpu) : std::string{}) + '\n' +
           s.right_title + "  " + bbox_text(s.right_bbox, mpu);
  }
  scratch_side_->set_text(side);
  scratch_message_->set_text(v.message);
  scratch_apply_->set_enabled(v.can_apply);
}

}  // namespace hefesto::shell::mcp
