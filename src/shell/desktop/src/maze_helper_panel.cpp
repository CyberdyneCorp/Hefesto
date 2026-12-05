// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors

#include "maze_helper_panel.hpp"

#include <utility>

#include "hefesto/editor/editor_state.hpp"
#include "hefesto/shell/manager_views.hpp"
#include "hefesto/ui/state.hpp"

namespace hefesto::shell {

namespace {

constexpr int kPanelWidth = 640;
constexpr int kPanelHeight = 520;
constexpr float kPad = 12.0F;
constexpr float kTextSize = 12.0F;

std::string list_title(std::string_view name, std::size_t count) {
  return std::string{name} + "  " + std::to_string(count);
}

/// A list's rows: "▲ {A B}  ●" (one-pin mark, selection) and the pin count.
void fill_list(ui::Table& table, const std::vector<MazeRow>& rows) {
  table.set_rows(static_cast<int>(rows.size()), [&rows](int row, int col) {
    const auto i = static_cast<std::size_t>(row);
    if (i >= rows.size()) return std::string{};
    if (col == 1) return std::to_string(rows[i].pins);
    return (rows[i].warning ? "▲ " : "") + rows[i].text + (rows[i].selected ? "  ●" : "");
  });
}

}  // namespace

MazeHelperPanel::MazeHelperPanel(ScreenContext& ctx, Run run, Print print, Pump pump)
    : ctx_(ctx),
      run_(std::move(run)),
      print_(std::move(print)),
      jobs_(::hefesto::ui::state(ctx.editor()).interrupt_pending, &ctx.core.dispatcher()),
      host_(std::make_unique<JobMazeHost>(
          jobs_, [this](const std::string& line) { return run_(line); },
          [this](const std::string& text, bool error) { print_(text, error); })) {
  jobs_.set_pump(std::move(pump));
  host_->before = [this] {
    if (model_.running()) refresh();  // the footer names the pair being routed
  };
}

MazeHelperPanel::~MazeHelperPanel() {
  if (window_) window_->destroy();
}

bool MazeHelperPanel::toggle() {
  if (window_) {
    request_close();
    (void)sync();
    return window_ != nullptr;
  }
  build();
  refresh();
  return true;
}

void MazeHelperPanel::request_close() {
  // Closing during a run interrupts it; the panel closes once it ended.
  close_requested_ = true;
  (void)jobs_.request_cancel();
  refresh();
}

bool MazeHelperPanel::sync() {
  if (!close_requested_ || model_.running()) return false;
  close_requested_ = false;
  close();
  return true;
}

void MazeHelperPanel::close() {
  if (window_) {
    const ui::WidgetId closed = window_->id();
    window_->destroy();
    ctx_.closed(closed);  // the layout window gets the keyboard back
  }
  window_.reset();
  buttons_.clear();
  unrouted_.reset();
  routed_.reset();
  route_.reset();
  interrupt_.reset();
  rip_up_.reset();
  verify_.reset();
}

void MazeHelperPanel::build() {
  window_ = std::make_unique<ui::Window>("Maze Router", kPanelWidth, kPanelHeight);
  window_->set_min_size(480, 360);
  window_->set_clear_color(ctx_.tokens().surface1);
  window_->on_close_request([this] { request_close(); });
  if (!ctx_.opened(*window_)) window_->set_topmost(true);  // owned by the main window where possible
  ui::Box column = ui::Box::vertical();
  column.set_padding(kPad, kPad, kPad, kPad);
  column.set_spacing(8.0F);
  add_toolbar(column);
  add_lists(column);
  add_footer(column);
  column.set_accessible_name("Maze Router");
  window_->set_content(column);
}

void MazeHelperPanel::add_toolbar(ui::Box& column) {
  ui::Box bar = ui::Box::horizontal();
  bar.set_spacing(8.0F);
  auto load = ui::Button::create("Load netlist…", false);
  load->on_click([this] { load_netlist(); });
  bar.add(*load);
  netlist_.emplace(ui::Label::create({}));
  netlist_->set_font(ctx_.runtime.mono_font());
  netlist_->set_font_size(kTextSize);
  bar.add_centered(*netlist_);
  ui::Box fill = ui::Box::horizontal();
  bar.add(fill, 1.0F);
  auto fence = ui::Button::create("Fence", false);
  fence->set_tooltip("buildfence: paint a fence around the top cell, or erase it");
  fence->on_click([this] {
    model_.fence(*host_);
    refresh();
  });
  auto sort = ui::Button::create("Sort", false);
  sort->set_tooltip("sortnets: nets with more pins first, then by their leftmost pin");
  sort->on_click([this] {
    model_.sort(*host_);
    refresh();
  });
  bar.add(*fence);
  bar.add(*sort);
  buttons_.push_back(std::move(load));
  buttons_.push_back(std::move(fence));
  buttons_.push_back(std::move(sort));
  column.add(bar);
}

std::unique_ptr<ui::Table> MazeHelperPanel::make_list(MazeList which, std::string_view name) {
  auto table = ui::Table::create();
  table->add_column("Net", 180.0F, 1.0F, false);
  table->add_column("Pins", 44.0F, 0.0F, false);
  table->set_accessible_name(name);
  table->on_select([this, which](int row) {
    if (row >= 0) model_.select_only(which, static_cast<std::size_t>(row));
    refresh();
  });
  return table;
}

void MazeHelperPanel::add_lists(ui::Box& column) {
  ui::Box lists = ui::Box::horizontal();
  lists.set_spacing(8.0F);
  const auto side = [this](ui::Box& parent, MazeList which, std::optional<ui::Label>& title,
                           std::optional<ui::Label>& empty, std::unique_ptr<ui::Table>& table) {
    ui::Box box = ui::Box::vertical();
    box.set_spacing(4.0F);
    title.emplace(ui::Label::create({}));
    box.add(*title);
    table = make_list(which, which == MazeList::routed ? "Routed nets" : "Unrouted nets");
    box.add(*table, 1.0F);
    empty.emplace(ui::Label::create({}));
    empty->set_color(ctx_.tokens().text_tertiary);
    box.add(*empty);
    auto all = ui::Button::create("Select all", false);
    all->on_click([this, which] {
      model_.select_all(which);
      refresh();
    });
    box.add(*all);
    buttons_.push_back(std::move(all));
    parent.add(box, 1.0F);
  };
  side(lists, MazeList::unrouted, unrouted_title_, unrouted_empty_, unrouted_);
  ui::Box transfer = ui::Box::vertical();
  transfer.set_spacing(8.0F);
  route_ = ui::Button::create("Route →", true);
  route_->on_click([this] { route_or_interrupt(); });
  interrupt_ = ui::Button::create("Interrupt", false);
  interrupt_->set_accessible_name("Interrupt the routing");
  interrupt_->on_click([this] { route_or_interrupt(); });
  rip_up_ = ui::Button::create("← Rip up", false);
  rip_up_->on_click([this] {
    model_.rip_up(*host_);
    refresh();
  });
  verify_ = ui::Button::create("Verify", false);
  verify_->on_click([this] {
    model_.verify(*host_);
    refresh();
  });
  transfer.add(*route_);
  transfer.add(*interrupt_);
  transfer.add(*rip_up_);
  transfer.add(*verify_);
  lists.add(transfer);
  side(lists, MazeList::routed, routed_title_, routed_empty_, routed_);
  column.add(lists, 1.0F);
}

void MazeHelperPanel::add_footer(ui::Box& column) {
  ui::Box footer = ui::Box::horizontal();
  footer.set_spacing(8.0F);
  footer_.emplace(ui::Label::create({}));
  footer_->set_font_size(kTextSize);
  footer.add_centered(*footer_);
  ui::Box fill = ui::Box::horizontal();
  footer.add(fill, 1.0F);
  auto load = ui::Button::create("Load failed…", false);
  load->on_click([this] { load_failed(); });
  auto save = ui::Button::create("Save failed…", false);
  save->on_click([this] { save_failed(); });
  footer.add(*load);
  footer.add(*save);
  buttons_.push_back(std::move(load));
  buttons_.push_back(std::move(save));
  column.add(footer);
}

void MazeHelperPanel::refresh() {
  if (!window_) return;
  model_.set_magic_compat(ctx_.core.project().compat.magic_compat);
  view_ = model_.view();
  netlist_->set_text(view_.netlist);
  netlist_->set_tooltip(view_.netlist_full);
  netlist_->set_accessible_name("Netlist " + view_.netlist_full);
  unrouted_title_->set_text(list_title("Unrouted", view_.unrouted.size()));
  routed_title_->set_text(list_title("Routed", view_.routed.size()));
  fill_list(*unrouted_, view_.unrouted);
  fill_list(*routed_, view_.routed);
  unrouted_empty_->set_text(view_.unrouted_empty);
  unrouted_empty_->set_visible(!view_.unrouted_empty.empty());
  routed_empty_->set_text(view_.routed_empty);
  routed_empty_->set_visible(!view_.routed_empty.empty());
  refresh_controls();
}

void MazeHelperPanel::refresh_controls() {
  route_->set_visible(!view_.running);
  route_->set_enabled(view_.can_route);
  interrupt_->set_visible(view_.running);
  interrupt_->set_enabled(!jobs_.cancel_requested() || !view_.running);
  rip_up_->set_enabled(view_.can_rip_up);
  verify_->set_enabled(view_.can_verify);
  // The run's selection and lists stay as they are until it ends.
  for (const std::unique_ptr<ui::Button>& button : buttons_) button->set_enabled(!view_.running);
  unrouted_->set_enabled(!view_.running);
  routed_->set_enabled(!view_.running);
  footer_->set_text(view_.running && jobs_.cancel_requested() ? "Stopping after the current route" : view_.footer);
}

void MazeHelperPanel::route_or_interrupt() {
  if (model_.running()) {
    // Board note 2: Interrupt stops the running route (the interrupt token,
    // while a command runs) and the run ends after it (Q-LEGACY-139).
    (void)jobs_.request_cancel();
    refresh();
    return;
  }
  refresh();
  (void)model_.route_job(jobs_, *host_);
  refresh();
}

void MazeHelperPanel::load_netlist() {
  ui::FileDialogOptions options;
  options.title = "Load netlist";
  options.filters = {{"NET", "*.net"}, {"All files", "*"}};
  if (const std::optional<std::string> path = ui::file_dialog(window_->id(), options)) {
    (void)model_.load_netlist(*path, *host_);
  }
  refresh();
}

void MazeHelperPanel::load_failed() {
  ui::FileDialogOptions options;
  options.title = "Load failed routes";
  options.filters = {{"FAILED", "*.failed"}, {"All files", "*"}};
  if (const std::optional<std::string> path = ui::file_dialog(window_->id(), options)) {
    (void)model_.load_failed(*path, *host_);
  }
  refresh();
}

void MazeHelperPanel::save_failed() {
  ui::FileDialogOptions options;
  options.save = true;
  options.title = "Save failed routes";
  options.file_name = model_.default_failed_file();
  options.filters = {{"FAILED", "*.failed"}, {"All files", "*"}};
  options.default_extension = "failed";
  if (const std::optional<std::string> path = ui::file_dialog(window_->id(), options)) {
    (void)model_.save_failed(*path, *host_);
  }
  refresh();
}

}  // namespace hefesto::shell
