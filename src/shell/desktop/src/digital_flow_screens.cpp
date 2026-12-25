// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The Digital menu's flow and results screens (digital_flow_screens.hpp).
// Owner: SHELL.

#include "digital_flow_screens.hpp"

#include <algorithm>
#include <filesystem>
#include <utility>

#include "hefesto/shell/digital_menu.hpp"

namespace hefesto::shell::digital {

namespace {

constexpr float kPad = 12.0F;
constexpr float kGap = 8.0F;
constexpr float kTextSize = 12.0F;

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

std::string project_dir() {
  std::error_code ec;
  return std::filesystem::current_path(ec).string();
}

std::optional<std::size_t> row_index(int row, std::size_t size) {
  if (row < 0 || static_cast<std::size_t>(row) >= size) return std::nullopt;
  return static_cast<std::size_t>(row);
}

/// A table's cells from a row-major vector of rows.
void fill_table(ui::Table& table, std::vector<std::vector<std::string>> rows) {
  const auto n = static_cast<int>(rows.size());
  table.set_rows(n, [rows = std::move(rows)](int row, int col) {
    const auto r = static_cast<std::size_t>(row);
    const auto c = static_cast<std::size_t>(col);
    return r < rows.size() && c < rows[r].size() ? rows[r][c] : std::string{};
  });
}

}  // namespace

/// One utility window and the widgets the screens update (by index).
struct DigitalFlowScreens::Win {
  std::unique_ptr<ui::Window> window;
  bool close_requested = false;
  std::vector<std::unique_ptr<ui::Button>> buttons;
  std::vector<std::unique_ptr<ui::TextInput>> inputs;
  std::vector<std::unique_ptr<ui::ComboBox>> combos;
  std::vector<std::unique_ptr<ui::CheckBox>> checks;
  std::vector<std::unique_ptr<ui::Table>> tables;
  std::vector<ui::Label> labels;
  std::optional<ui::Tabs> tabs;
  ui::Box picker_host = ui::Box::horizontal();  // rebuilt pickers (launch, logs, reports)

  ui::Button& button(std::size_t i) { return *buttons.at(i); }
  ui::Label& label(std::size_t i) { return labels.at(i); }
  ui::Table& table(std::size_t i) { return *tables.at(i); }

  ui::Label& add_label(ui::Box& box, const ScreenContext& ctx, bool mono = false) {
    labels.push_back(ui::Label::create({}));
    ui::Label& l = labels.back();
    l.set_wrap(true);
    l.set_font_size(kTextSize);
    if (mono) l.set_font(ctx.runtime.mono_font());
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
  ui::TextInput& add_input(ui::Box& box, std::string_view placeholder, std::function<void(std::string)> change,
                           float fill = 1.0F) {
    auto in = ui::TextInput::create(placeholder);
    in->on_change(std::move(change));
    box.add(*in, fill);
    inputs.push_back(std::move(in));
    return *inputs.back();
  }
  ui::Table& add_table(ui::Box& box, const std::vector<std::string>& headers, std::function<void(int)> select) {
    auto t = ui::Table::create();
    for (std::size_t i = 0; i < headers.size(); ++i) t->add_column(headers[i], 90.0F, i == 0 ? 1.0F : 0.5F, false);
    t->on_select(std::move(select));
    box.add(*t, 1.0F);
    tables.push_back(std::move(t));
    return *tables.back();
  }
  ui::CheckBox& add_check(ui::Box& box, std::string_view text, std::function<void(bool)> toggle) {
    auto c = ui::CheckBox::create(text);
    c->on_toggle(std::move(toggle));
    box.add(*c);
    checks.push_back(std::move(c));
    return *checks.back();
  }
};

namespace {

std::unique_ptr<ui::Window> utility_window(ScreenContext& ctx, std::string_view title, int w, int h, bool& close_flag) {
  auto window = std::make_unique<ui::Window>(title, w, h);
  window->set_min_size(w * 2 / 3, h * 2 / 3);
  window->set_clear_color(ctx.tokens().surface1);
  window->on_close_request([&close_flag] { close_flag = true; });
  if (!ctx.opened(*window)) window->set_topmost(true);
  return window;
}

}  // namespace

DigitalFlowScreens::DigitalFlowScreens(ScreenContext& ctx, Run run, Print print)
    : ctx_(ctx),
      run_(std::move(run)),
      print_(std::move(print)),
      config_service_(ctx.core.files(), project_dir()),
      run_service_(ctx.editor(), ctx.core.files(), ctx.core.services().clock),
      results_service_(ctx.core.files()),
      export_service_(ctx.editor(), ctx.core.files(), [this](const std::string& line) { return run_(line); }),
      designs_model_(config_service_),
      config_model_(config_service_),
      installations_model_(run_service_, install_jobs_),
      launch_model_(run_service_, launch_jobs_),
      progress_model_(run_service_, watcher_),
      runs_model_(results_service_, runs_jobs_),
      log_model_(results_service_, log_jobs_),
      violations_model_(results_service_, violation_jobs_),
      compare_model_(results_service_, compare_jobs_),
      export_model_(export_service_) {}

DigitalFlowScreens::~DigitalFlowScreens() {
  watcher_.stop();  // a running flow keeps going (it is re-attached later)
  for (DigitalJobHost* host : {&install_jobs_, &runs_jobs_, &log_jobs_, &violation_jobs_, &compare_jobs_}) {
    (void)host->request_cancel();
    host->wait();
  }
  launch_jobs_.wait();  // a start is not cancelled half-way
  for (std::unique_ptr<Win>* w : {&designs_, &installations_, &launch_, &progress_, &runs_, &export_}) {
    if (*w && (*w)->window) (*w)->window->destroy();
  }
}

bool DigitalFlowScreens::choose(std::string_view script) {
  if (script == kFlowDesignsScript) {
    open_designs();
  } else if (script == kFlowInstallationsScript) {
    open_installations();
  } else if (script == kFlowRunScript) {
    open_launch();
  } else if (script == kRunsWindowScript) {
    open_runs(0);
  } else if (script == kCompareRunsScript) {
    open_runs(4);
  } else if (script == kExportMacroScript) {
    open_export();
  } else {
    return false;
  }
  return true;
}

bool DigitalFlowScreens::busy() const {
  return watcher_.watching() || install_jobs_.busy() || launch_jobs_.busy() || runs_jobs_.busy() ||
         log_jobs_.busy() || violation_jobs_.busy() || compare_jobs_.busy();
}

void DigitalFlowScreens::poll_jobs() {
  install_jobs_.poll();
  launch_jobs_.poll();
  runs_jobs_.poll();
  log_jobs_.poll();
  violation_jobs_.poll();
  compare_jobs_.poll();
}

void DigitalFlowScreens::sync() {
  const bool was_checking = installations_model_.checking();
  poll_jobs();
  if (was_checking && !installations_model_.checking()) refresh_installations();
  if (launch_starting_ && launch_model_.phase() != LaunchPhase::starting) launch_ended();
  if (runs_loading_ && !runs_model_.loading()) refresh_summary();
  runs_loading_ = runs_model_.loading();
  const bool detail = log_model_.loading() || violations_model_.loading() || compare_model_.loading();
  if (detail_loading_ && !detail) refresh_runs();
  detail_loading_ = detail;
  if (runs_ && log_model_.following()) {
    log_model_.refresh();
    refresh_logs();
  }
  if (progress_model_.run()) {
    progress_model_.pump();
    refresh_progress();
  }
  close_requested();
}

void DigitalFlowScreens::report(const ServiceResult& result) {
  for (const Finding& f : result.findings) print_(finding_line(f), f.severity != Severity::info);
}

void DigitalFlowScreens::close_requested() {
  progress_close_requested();
  for (std::unique_ptr<Win>* w : {&designs_, &installations_, &launch_, &runs_, &export_}) {
    if (!*w || !(*w)->close_requested) continue;
    const ui::WidgetId id = (*w)->window->id();
    (*w)->window->destroy();
    ctx_.closed(id);
    w->reset();
  }
}

std::optional<std::string> DigitalFlowScreens::selected_design_dir() const {
  const FlowDesign* d = designs_model_.selected();
  return d != nullptr ? std::optional{d->dir} : std::nullopt;
}

// --- Flow Designs and the configuration editor (FlowRun pins 1-3) ------------------------------

void DigitalFlowScreens::open_designs() {
  if (!designs_) build_designs();
  designs_model_.refresh();
  refresh_designs();
}

void DigitalFlowScreens::build_designs() {
  designs_ = std::make_unique<Win>();
  Win& w = *designs_;
  w.window = utility_window(ctx_, "Flow Designs", 980, 620, w.close_requested);
  ui::Box root = ui::Box::horizontal();
  root.set_padding(kPad, kPad, kPad, kPad);
  root.set_spacing(kPad);
  ui::Box left = ui::Box::vertical();
  left.set_spacing(kGap);
  build_design_list(w, left);
  ui::Box right = ui::Box::vertical();
  right.set_spacing(kGap);
  build_config_editor(w, right);
  root.add(left, 1.0F);
  root.add(right, 1.6F);
  root.set_accessible_name("Flow Designs");
  w.window->set_content(root);
}

void DigitalFlowScreens::build_design_list(Win& w, ui::Box& column) {
  w.add_table(column, {"Design", "Configuration", "Last run"}, [this](int row) { design_chosen(row); });  // table 0
  ui::Box actions = row_box();
  w.add_button(actions, "Open configuration", false, [this] {  // button 0
    const FlowDesign* d = designs_model_.selected();
    const auto file = designs_model_.config_to_open();
    if (d == nullptr || !file) return;
    if (!config_model_.open(d->dir, *file)) {
      for (const Finding& f : config_model_.findings()) print_(finding_line(f), true);
    }
    refresh_config();
  });
  w.add_button(actions, "Run…", true, [this] { open_launch(); });  // button 1
  w.add_button(actions, "Runs…", false, [this] { open_runs(0); });  // button 2
  column.add(actions);
  w.add_label(column, ctx_);  // label 0: the design line or the configuration choice
  ui::Box fresh = row_box();
  auto request = std::make_shared<NewDesignRequest>();
  w.add_input(fresh, "New design name", [request](std::string t) { request->name = std::move(t); });
  w.add_input(fresh, "src/top.v", [request](std::string t) { request->verilog_file = std::move(t); });
  w.add_input(fresh, "clk", [request](std::string t) { request->clock_port = std::move(t); }, 0.5F);
  w.add_input(fresh, "10 ns", [request](std::string t) { request->clock_period = std::move(t); }, 0.5F);
  column.add(fresh);
  ui::Box create = row_box();
  w.add_button(create, "New design", false, [this, request] {  // button 3
    request->parent_dir = project_dir();
    report(designs_model_.create(*request));
    refresh_designs();
  });
  column.add(create);
}

void DigitalFlowScreens::build_config_editor(Win& w, ui::Box& column) {
  w.add_label(column, ctx_);  // label 1: title, banner, catalogue note
  ui::Box filters = row_box();
  w.add_input(filters, "Filter keys", [this](std::string t) {
    config_model_.set_filter(std::move(t));
    refresh_config();
  });
  w.add_check(filters, "All variables", [this](bool on) {
    config_model_.set_show_catalogue(on);
    refresh_config();
  });
  column.add(filters);
  w.add_table(column, {"Key", "Value", "Type", "Default", ""}, [this](int row) { config_key_chosen(row); });  // table 1
  ui::Box edit = row_box();
  w.add_input(edit, "Value (JSON list or dictionary, number, text, dir::…)", [this](std::string t) {
    const auto rows = config_model_.rows();
    if (!config_row_ || *config_row_ >= rows.size()) return;
    (void)config_model_.edit(rows[*config_row_].key, t);
    refresh_config();
  });  // input 5
  column.add(edit);
  w.add_label(column, ctx_);  // label 2: key detail and findings
  ui::Box footer = row_box();
  w.add_button(footer, "Revert", false, [this] {  // button 4
    config_model_.revert();
    refresh_config();
  });
  w.add_button(footer, "Save", true, [this] {  // button 5
    report(config_model_.save());
    designs_model_.refresh();
    refresh_designs();
  });
  column.add(footer);
}

void DigitalFlowScreens::design_chosen(int row) {
  const auto rows = designs_model_.rows();
  if (const auto i = row_index(row, rows.size())) (void)select_design(rows[*i].name);
}

std::optional<std::string> DigitalFlowScreens::select_design(const std::string& name) {
  if (!designs_) open_designs();
  const auto rows = designs_model_.rows();
  const bool known = std::any_of(rows.begin(), rows.end(), [&](const FlowDesignRow& r) { return r.name == name; });
  if (!known) return std::nullopt;
  designs_model_.select(name);
  std::string reattached;
  // Re-attach at design open (Q-DIGITAL-23): a live run of the design shows its progress.
  if (const auto dir = selected_design_dir(); dir && !progress_model_.active() && progress_model_.reattach(*dir)) {
    print_("Re-attached to the running flow of " + name + ".", false);
    open_progress();
    reattached = progress_model_.run()->tag;
  }
  refresh_designs();
  return reattached;
}

void DigitalFlowScreens::config_key_chosen(int row) {
  const auto rows = config_model_.rows();
  config_row_ = row_index(row, rows.size());
  if (!config_row_) return;
  config_model_.select(rows[*config_row_].key);
  if (designs_) designs_->inputs.at(5)->set_text(rows[*config_row_].value);
  refresh_config();
}

void DigitalFlowScreens::refresh_designs() {
  if (!designs_) return;
  Win& w = *designs_;
  std::vector<std::vector<std::string>> rows;
  for (const FlowDesignRow& r : designs_model_.rows()) rows.push_back({r.name, r.config, r.status});
  fill_table(w.table(0), std::move(rows));
  const FlowDesign* d = designs_model_.selected();
  const std::vector<std::string> choices = designs_model_.config_choices();
  std::string line = d == nullptr ? "Select a design folder." : d->dir;
  if (choices.size() > 1) line += "\n▲ Several configuration files: " + joined(choices) + " (the first is opened)";
  if (choices.size() > 1 && !designs_model_.config_to_open()) (void)designs_model_.choose_config(choices.front());
  w.label(0).set_text(line);
  w.button(0).set_enabled(designs_model_.config_to_open().has_value());
  w.button(1).set_enabled(d != nullptr);
  w.button(2).set_enabled(d != nullptr);
  refresh_config();
}

namespace {

/// The editor's head: title, read-only banner, catalogue note.
std::vector<std::string> config_head(const DigitalFlowConfigModel& m) {
  std::vector<std::string> head{m.is_open() ? m.title() : "No configuration open."};
  if (const std::string b = m.banner(); !b.empty()) head.push_back(b);
  if (m.is_open()) head.push_back(m.catalogue_note());
  return head;
}

/// The selected key's detail, then the findings.
std::vector<std::string> config_detail(const DigitalFlowConfigModel& m) {
  std::vector<std::string> detail;
  if (const auto k = m.detail()) {
    const std::string type = k->type.empty() ? std::string{"type unknown"} : k->type;
    detail.push_back(k->key + " · " + type + (k->default_value.empty() ? "" : " · default " + k->default_value));
    if (!k->documentation.empty()) detail.push_back(k->documentation);
    if (!k->choices.empty()) detail.push_back("One of: " + joined(k->choices));
  }
  for (const Finding& f : m.findings()) detail.push_back(finding_line(f));
  return detail;
}

}  // namespace

void DigitalFlowScreens::refresh_config() {
  if (!designs_) return;
  Win& w = *designs_;
  w.label(1).set_text(joined(config_head(config_model_)));
  std::vector<std::vector<std::string>> rows;
  for (const ConfigRow& r : config_model_.rows()) {
    rows.push_back({(r.edited ? "✎ " : "") + r.key, r.value, r.type, r.default_value, r.mark});
  }
  fill_table(w.table(1), std::move(rows));
  w.label(2).set_text(joined(config_detail(config_model_)));
  w.button(4).set_enabled(config_model_.dirty());
  w.button(5).set_enabled(config_model_.can_save());
}

// --- Installations (FlowRun pin 4) -------------------------------------------------------------

void DigitalFlowScreens::open_installations() {
  if (!installations_) build_installations();
  installations_model_.refresh();
  refresh_installations();
}

void DigitalFlowScreens::build_installations() {
  installations_ = std::make_unique<Win>();
  Win& w = *installations_;
  w.window = utility_window(ctx_, "LibreLane Installations", 760, 380, w.close_requested);
  ui::Box column = column_box();
  w.add_table(column, {"Installation", "Mode", "Location", "Version", "State"}, [this](int row) {
    const auto rows = installations_model_.rows();
    if (const auto i = row_index(row, rows.size())) installations_model_.select(rows[*i].id);
    refresh_installations();
  });
  w.add_label(column, ctx_);  // label 0: findings, how to register
  ui::Box footer = row_box();
  w.add_button(footer, "Check version", true, [this] {  // button 0
    (void)installations_model_.check_version();
    refresh_installations();
  });
  column.add(footer);
  column.set_accessible_name("LibreLane Installations");
  w.window->set_content(column);
}

void DigitalFlowScreens::refresh_installations() {
  if (!installations_) return;
  Win& w = *installations_;
  const auto rows = installations_model_.rows();
  std::vector<std::vector<std::string>> cells;
  for (const InstallationRow& r : rows) cells.push_back({r.id, r.mode, r.location, r.version, r.state});
  fill_table(w.table(0), std::move(cells));
  std::vector<std::string> lines = installations_model_.finding_lines();
  if (rows.empty()) lines.emplace_back("◆ No installation registered: `flow install add <name> native|nix|container <path>`.");
  w.label(0).set_text(joined(lines));
  w.button(0).set_enabled(installations_model_.selected() != nullptr && !installations_model_.checking());
}

// --- Run: launch sheet, untested warning, consent (FlowRun pins 5-6) ---------------------------

void DigitalFlowScreens::open_launch() {
  if (designs_model_.selected() == nullptr) {
    open_designs();
    print_("Select a flow design in the Flow Designs window, then Run….", false);
    return;
  }
  const FlowDesign& d = *designs_model_.selected();
  const auto file = designs_model_.config_to_open();
  if (!file) return;
  if (!launch_) build_launch();
  launch_model_.open(d.dir, *file);
  refresh_launch();
}

void DigitalFlowScreens::build_launch() {
  launch_ = std::make_unique<Win>();
  Win& w = *launch_;
  w.window = utility_window(ctx_, "Run LibreLane", 760, 520, w.close_requested);
  ui::Box column = column_box();
  w.picker_host.set_spacing(kGap);
  column.add(w.picker_host);  // installation, PDK, library pickers (rebuilt)
  ui::Box steps = row_box();
  auto from = std::make_shared<std::string>();
  auto to = std::make_shared<std::string>();
  w.add_input(steps, "From step (id)", [this, from, to](std::string t) {
    *from = std::move(t);
    (void)launch_model_.set_step_range(*from, *to);
    refresh_launch();
  });
  w.add_input(steps, "To step (id)", [this, from, to](std::string t) {
    *to = std::move(t);
    (void)launch_model_.set_step_range(*from, *to);
    refresh_launch();
  });
  w.add_input(steps, "Jobs", [this](const std::string& t) {
    (void)launch_model_.set_jobs(t);
    refresh_launch();
  }, 0.4F);
  column.add(steps);
  w.add_label(column, ctx_, true);  // label 0: argument vector
  w.add_label(column, ctx_);        // label 1: findings, warning, consent
  build_launch_answers(w, column);
  column.set_accessible_name("Run LibreLane");
  w.window->set_content(column);
}

void DigitalFlowScreens::build_launch_answers(Win& w, ui::Box& column) {
  ui::Box footer = row_box();
  w.add_button(footer, "Cancel", false, [this] {  // button 0
    if (launch_model_.phase() == LaunchPhase::untested_warning || launch_model_.phase() == LaunchPhase::consent) {
      launch_model_.decline();
    } else {
      launch_->close_requested = true;
    }
    refresh_launch();
  });
  w.add_button(footer, "Run", true, [this] {  // button 1
    switch (launch_model_.phase()) {
      case LaunchPhase::untested_warning:
        (void)launch_model_.confirm_untested();
        break;
      case LaunchPhase::consent:
        (void)launch_model_.accept_consent();
        break;
      default:
        (void)launch_model_.run();
        break;
    }
    launch_starting_ = launch_model_.phase() == LaunchPhase::starting;
    if (!launch_starting_) launch_ended();
    refresh_launch();
  });
  column.add(footer);
}

namespace {

std::vector<std::string> installation_ids(const DigitalFlowLaunchModel& m) {
  std::vector<std::string> out;
  for (const Installation& i : m.installations()) out.push_back(i.id + (i.version.empty() ? "" : " · " + i.version));
  return out;
}

std::vector<std::string> pdk_names(const DigitalFlowLaunchModel& m) {
  std::vector<std::string> out;
  for (const PdkOption& p : m.pdks()) out.push_back(p.pdk + (p.enabled ? "" : " · not enabled"));
  return out;
}

int position(const std::vector<std::string>& items, const std::string& prefix) {
  for (std::size_t i = 0; i < items.size(); ++i) {
    if (items[i].rfind(prefix, 0) == 0) return static_cast<int>(i);
  }
  return -1;
}

/// The phase's lines: the warning, the consent dialog, the start, the findings.
std::vector<std::string> launch_lines(const DigitalFlowLaunchModel& m) {
  std::vector<std::string> lines = m.finding_lines();
  if (m.phase() == LaunchPhase::untested_warning) lines.push_back(m.untested_text());
  if (const auto d = m.consent_dialog()) {
    lines.push_back(d->title);
    lines.insert(lines.end(), d->facts.begin(), d->facts.end());
    lines.push_back(d->statement);
  }
  if (m.phase() == LaunchPhase::starting) lines.emplace_back("◆ Starting LibreLane…");
  return lines;
}

}  // namespace

namespace {

/// A picker of `items` (one "(none)" item when empty) added to the window's picker row.
void add_picker(DigitalFlowScreens::Win& w, std::vector<std::string> items, int selected, std::function<void(int)> pick);

}  // namespace

void DigitalFlowScreens::rebuild_launch_pickers() {
  Win& w = *launch_;
  w.picker_host.clear();
  w.combos.clear();
  const LaunchRequest& r = launch_model_.request();
  const std::vector<std::string> ids = installation_ids(launch_model_);
  add_picker(w, ids, position(ids, r.installation), [this](int i) {
    const auto& all = launch_model_.installations();
    if (const auto k = row_index(i, all.size())) (void)launch_model_.set_installation(all[*k].id);
    refresh_launch();
  });
  const std::vector<std::string> pdks = pdk_names(launch_model_);
  add_picker(w, pdks, position(pdks, r.pdk), [this](int i) {
    const auto& all = launch_model_.pdks();
    if (const auto k = row_index(i, all.size())) (void)launch_model_.set_pdk(all[*k].pdk);
    refresh_launch();
  });
  const std::vector<std::string> scls = launch_model_.scls();
  add_picker(w, scls, position(scls, r.scl), [this](int i) {
    const auto all = launch_model_.scls();
    if (const auto k = row_index(i, all.size())) (void)launch_model_.set_scl(all[*k]);
    refresh_launch();
  });
}

void DigitalFlowScreens::refresh_launch() {
  if (!launch_) return;
  Win& w = *launch_;
  rebuild_launch_pickers();
  w.label(0).set_text(launch_model_.argv_text());
  w.label(1).set_text(joined(launch_lines(launch_model_)));
  const LaunchPhase phase = launch_model_.phase();
  const bool asking = phase == LaunchPhase::untested_warning || phase == LaunchPhase::consent;
  w.button(1).set_enabled(asking || launch_model_.can_run());
  w.button(1).set_tooltip(asking ? "Confirm and continue" : "Run");
}

void DigitalFlowScreens::launch_ended() {
  launch_starting_ = false;
  refresh_launch();
  if (launch_model_.phase() != LaunchPhase::started || !launch_model_.started()) return;
  progress_model_.attach(*launch_model_.started());
  if (launch_) launch_->close_requested = true;
  open_progress();
}

// --- Progress view (FlowRun pins 7-9) ----------------------------------------------------------

void DigitalFlowScreens::open_progress() {
  if (!progress_) build_progress();
  refresh_progress();
}

void DigitalFlowScreens::build_progress() {
  progress_ = std::make_unique<Win>();
  Win& w = *progress_;
  w.window = utility_window(ctx_, "LibreLane Run", 720, 560, w.close_requested);
  ui::Box column = column_box();
  w.add_label(column, ctx_);        // label 0: step line, fraction, status
  w.add_label(column, ctx_);        // label 1: counts, cancel line
  w.add_label(column, ctx_, true);  // label 2: log tail
  w.add_table(column, {"Metric", "Value"}, [](int) {});
  w.add_label(column, ctx_);        // label 3: the close dialog
  ui::Box footer = row_box();
  w.add_button(footer, "Cancel run", false, [this] {  // button 0
    (void)progress_model_.cancel();
    refresh_progress();
  });
  w.add_button(footer, "Keep running", false, [this] {  // button 1 (close dialog)
    if (progress_model_.close(CloseChoice::keep_running)) progress_->close_requested = true;
  });
  w.add_button(footer, "Cancel and close", false, [this] {  // button 2 (close dialog)
    (void)progress_model_.close(CloseChoice::cancel_run);
    refresh_progress();
  });
  w.add_button(footer, "Don't close", false, [this] {  // button 3 (close dialog)
    progress_->close_requested = false;
    refresh_progress();
  });
  w.add_button(footer, "Results…", true, [this] { open_runs(0); });  // button 4
  column.add(footer);
  column.set_accessible_name("LibreLane Run");
  w.window->set_content(column);
}

void DigitalFlowScreens::refresh_progress() {
  if (!progress_) return;
  Win& w = *progress_;
  const DigitalFlowProgressModel& m = progress_model_;
  const std::optional<double> fraction = m.fraction();
  std::string head = m.step_line() + "\n" + (fraction ? "▮ " + m.fraction_text() : "◆ indeterminate · " + m.fraction_text());
  if (const std::string s = m.status_line(); !s.empty()) head += "\n" + s;
  w.label(0).set_text(head);
  const std::string cancel = m.cancel_line();
  w.label(1).set_text(m.counts_line() + (cancel.empty() ? "" : "\n" + cancel));
  const auto& tail = m.log_tail();
  const std::size_t from = tail.size() > 12 ? tail.size() - 12 : 0;
  w.label(2).set_text(joined(std::vector<std::string>(tail.begin() + static_cast<std::ptrdiff_t>(from), tail.end())));
  std::vector<std::vector<std::string>> metrics;
  for (const auto& [name, value] : m.metrics()) metrics.push_back({name, value});
  fill_table(w.table(0), std::move(metrics));
  const bool asking = w.close_requested && m.active();
  w.label(3).set_text(asking ? m.close_dialog().title + "\n" + m.close_dialog().body : std::string{});
  w.button(0).set_enabled(m.active() && m.cancel_stage() == CancelStage::none);
  for (std::size_t b = 1; b <= 3; ++b) w.button(b).set_visible(asking);
  w.button(4).set_enabled(!m.active());
}

void DigitalFlowScreens::progress_close_requested() {
  if (!progress_ || !progress_->close_requested) return;
  if (!progress_model_.can_close() && !progress_model_.close_due()) {
    refresh_progress();  // the close dialog's three answers (Q-DIGITAL-91)
    return;
  }
  const ui::WidgetId id = progress_->window->id();
  progress_->window->destroy();
  ctx_.closed(id);
  progress_.reset();
}

// --- Runs window (Results pins 1-5) ------------------------------------------------------------

void DigitalFlowScreens::open_runs(int tab) {
  const auto dir = selected_design_dir();
  if (!dir) {
    open_designs();
    print_("Select a flow design in the Flow Designs window, then Runs….", false);
    return;
  }
  if (!runs_) build_runs();
  results_service_.use_scale_of(ctx_.editor());
  runs_model_.open(*dir);
  std::vector<std::string> tags;
  for (const RunListRow& r : runs_model_.runs()) tags.push_back(r.tag);
  compare_model_.set_runs(*dir, std::move(tags));
  runs_run_.reset();
  if (runs_->tabs) runs_->tabs->show(tab);
  refresh_runs();
}

void DigitalFlowScreens::build_runs() {
  runs_ = std::make_unique<Win>();
  Win& w = *runs_;
  w.window = utility_window(ctx_, "Runs", 1100, 680, w.close_requested);
  ui::Box root = ui::Box::horizontal();
  root.set_padding(kPad, kPad, kPad, kPad);
  root.set_spacing(kPad);
  ui::Box left = ui::Box::vertical();
  left.set_spacing(kGap);
  w.add_table(left, {"Run", "Status", "Started", "Version"}, [this](int row) { run_chosen(row); });  // table 0
  ui::Box actions = row_box();
  w.add_button(actions, "Open final layout", false, [this] {  // button 0
    if (runs_run_) (void)run_("flow open " + tcl_word(runs_run_->design_dir + "/runs/" + runs_run_->tag));
  });
  left.add(actions);
  w.tabs = ui::Tabs::create();
  w.tabs->add(build_summary_tab(w), "Summary");
  w.tabs->add(build_logs_tab(w), "Logs");
  w.tabs->add(build_violations_tab(w), "Violations");
  w.tabs->add(build_compare_tab(w), "Compare");
  root.add(left, 1.0F);
  root.add(*w.tabs, 2.4F);
  root.set_accessible_name("Runs");
  w.window->set_content(root);
}

ui::Box DigitalFlowScreens::build_summary_tab(Win& w) {
  ui::Box page = column_box();
  w.add_label(page, ctx_);  // label 0: summary lines, sign-off line, findings
  w.add_table(page, {"Gate", "Value", "Threshold", "Result"}, [](int) {});  // table 1
  w.add_input(page, "Filter metrics", [this](std::string t) {  // input 0
    runs_model_.set_metric_filter(std::move(t));
    refresh_summary();
  });
  w.add_table(page, {"Group", "Metric", "Dimensions", "Value"}, [](int) {});  // table 2
  return page;
}

ui::Box DigitalFlowScreens::build_logs_tab(Win& w) {
  ui::Box page = column_box();
  ui::Box filters = row_box();
  w.add_table(filters, {"Log"}, [this](int row) {  // table 3
    if (const auto i = row_index(row, log_model_.logs().size())) (void)log_model_.open(log_model_.logs()[*i]);
    refresh_logs();
  });
  ui::Box checks = ui::Box::vertical();
  checks.set_spacing(kGap);
  const std::pair<LogLevel, std::string_view> levels[] = {
      {LogLevel::info, "Info"}, {LogLevel::warning, "▲ Warnings"}, {LogLevel::error, "■ Errors"}};
  for (const auto& [level, text] : levels) {
    w.add_check(checks, text, [this, level](bool on) {
       log_model_.set_level(level, on);
       refresh_logs();
     }).set_checked(true);
  }
  w.add_check(checks, "Follow", [this](bool on) { log_model_.set_follow(on); refresh_logs(); });
  filters.add(checks);
  page.add(filters);
  w.add_input(page, "Find text", [this](std::string t) {  // input 1
    log_model_.set_text_filter(std::move(t));
    refresh_logs();
  });
  w.add_label(page, ctx_);        // label 1: position, findings
  w.add_label(page, ctx_, true);  // label 2: the page
  ui::Box paging = row_box();
  w.add_button(paging, "First", false, [this] { log_model_.first_page(); refresh_logs(); });    // button 1
  w.add_button(paging, "Previous", false, [this] { (void)log_model_.previous_page(); refresh_logs(); });  // 2
  w.add_button(paging, "Next", false, [this] { (void)log_model_.next_page(); refresh_logs(); });  // 3
  w.add_button(paging, "Last", false, [this] { log_model_.last_page(); refresh_logs(); });      // 4
  page.add(paging);
  return page;
}

ui::Box DigitalFlowScreens::build_violations_tab(Win& w) {
  ui::Box page = column_box();
  w.add_table(page, {"Report", "Kind", "Step"}, [this](int row) {  // table 4
    if (const auto i = row_index(row, violations_model_.reports().size())) (void)violations_model_.load(*i);
    refresh_violations();
  });
  w.add_table(page, {"Category", "Count", "Shown"}, [this](int row) {  // table 5: a click toggles the category
    const auto cats = violations_model_.categories();
    if (const auto i = row_index(row, cats.size())) (void)violations_model_.set_visible(cats[*i].category, !cats[*i].visible);
    refresh_violations();
  });
  w.add_label(page, ctx_);  // label 3: summary and findings
  w.add_table(page, {"Violation", "Category", "Location"}, [this](int row) {  // table 6
    const auto rows = violations_model_.rows();
    if (const auto i = row_index(row, rows.size())) violations_model_.select(rows[*i].index);
    zoom_to_selected();
  });
  ui::Box stepping = row_box();
  w.add_button(stepping, "Previous", false, [this] { if (violations_model_.previous()) zoom_to_selected(); });  // 5
  w.add_button(stepping, "Next", false, [this] { if (violations_model_.next()) zoom_to_selected(); });  // 6
  page.add(stepping);
  return page;
}

ui::Box DigitalFlowScreens::build_compare_tab(Win& w) {
  ui::Box page = column_box();
  w.add_table(page, {"Run", "Compared"}, [this](int row) {  // table 7: a click adds or removes the run
    if (const auto i = row_index(row, compare_model_.tags().size())) (void)compare_model_.toggle(compare_model_.tags()[*i]);
    refresh_compare();
  });
  ui::Box actions = row_box();
  w.add_button(actions, "Compare", true, [this] { (void)compare_model_.compare(); refresh_compare(); });  // 7
  w.add_check(actions, "Changed only", [this](bool on) { compare_model_.set_changed_only(on); refresh_compare(); });
  w.add_button(actions, "Compare layouts", false, [] {});  // 8: disabled (Q-DIGITAL-29)
  page.add(actions);
  w.add_label(page, ctx_);  // label 4: differences and the layout note
  w.add_table(page, {"Metric", "Runs"}, [](int) {});  // table 8 (columns rebuilt as text)
  return page;
}

void DigitalFlowScreens::run_chosen(int row) {
  const auto rows = runs_model_.runs();
  const auto i = row_index(row, rows.size());
  const auto dir = selected_design_dir();
  if (!i || !dir) return;
  (void)runs_model_.select(rows[*i].tag);
  runs_run_ = RunHandle{*dir, rows[*i].tag};
  log_model_.set_run(*runs_run_);
  violations_model_.set_run(*runs_run_);
  refresh_runs();
}

void DigitalFlowScreens::zoom_to_selected() {
  const std::string line = violations_model_.zoom_line();
  if (!line.empty()) (void)run_(line);  // echoed and logged; the canvas centres on the violation
  refresh_violations();
}

void DigitalFlowScreens::refresh_runs() {
  if (!runs_) return;
  std::vector<std::vector<std::string>> rows;
  for (const RunListRow& r : runs_model_.runs()) rows.push_back({r.tag, r.status, r.started, r.version});
  fill_table(runs_->table(0), std::move(rows));
  runs_->button(0).set_enabled(runs_run_.has_value());
  refresh_summary();
  refresh_logs();
  refresh_violations();
  refresh_compare();
}

void DigitalFlowScreens::refresh_summary() {
  if (!runs_) return;
  Win& w = *runs_;
  std::vector<std::string> lines = runs_model_.summary_lines();
  if (runs_model_.loading()) lines.insert(lines.begin(), "Loading the run…");
  if (!runs_model_.signoff().empty()) lines.push_back(runs_model_.signoff_line());
  for (const std::string& f : runs_model_.finding_lines()) lines.push_back(f);
  w.label(0).set_text(lines.empty() ? std::string{"Select a run."} : joined(lines));
  std::vector<std::vector<std::string>> gates;
  for (const SignoffRow& g : runs_model_.signoff()) gates.push_back({g.name, g.value, g.threshold, g.result});
  fill_table(w.table(1), std::move(gates));
  std::vector<std::vector<std::string>> metrics;
  for (const MetricRow& m : runs_model_.metric_rows()) metrics.push_back({m.group, m.name, m.dimensions, m.value});
  fill_table(w.table(2), std::move(metrics));
}

void DigitalFlowScreens::refresh_logs() {
  if (!runs_) return;
  Win& w = *runs_;
  std::vector<std::vector<std::string>> logs;
  for (const std::string& l : log_model_.logs()) logs.push_back({(l == log_model_.opened() ? "▸ " : "") + l});
  fill_table(w.table(3), std::move(logs));
  std::vector<std::string> head{log_model_.position_text()};
  for (const std::string& f : log_model_.finding_lines()) head.push_back(f);
  w.label(1).set_text(joined(head));
  w.label(2).set_text(joined(log_model_.lines()));
}

void DigitalFlowScreens::refresh_violations() {
  if (!runs_) return;
  Win& w = *runs_;
  std::vector<std::vector<std::string>> reports;
  for (const ReportRow& r : violations_model_.reports()) reports.push_back({r.name, r.kind, r.step});
  fill_table(w.table(4), std::move(reports));
  std::vector<std::vector<std::string>> cats;
  for (const ViolationCategoryRow& c : violations_model_.categories()) {
    cats.push_back({c.category, std::to_string(c.count), c.visible ? "● shown" : "◆ hidden"});
  }
  fill_table(w.table(5), std::move(cats));
  std::vector<std::string> head{violations_model_.summary_line()};
  for (const std::string& f : violations_model_.finding_lines()) head.push_back(f);
  w.label(3).set_text(joined(head));
  std::vector<std::vector<std::string>> rows;
  for (const ViolationRow& v : violations_model_.rows()) {
    rows.push_back({(v.selected ? "▸ " : "") + v.text, v.category, v.located ? "located" : "◆ no location"});
  }
  fill_table(w.table(6), std::move(rows));
}

namespace {

/// The Compare tab's run table: each tag with ★ baseline or ● compared.
std::vector<std::vector<std::string>> compare_run_rows(const DigitalCompareModel& m) {
  std::vector<std::vector<std::string>> runs;
  const auto& chosen = m.chosen();
  for (const std::string& t : m.tags()) {
    const auto at = std::find(chosen.begin(), chosen.end(), t);
    const std::string mark = at == chosen.end() ? "" : (at == chosen.begin() ? "★ baseline" : "● compared");
    runs.push_back({t, mark});
  }
  return runs;
}

/// The metric table as two columns (Raven tables have fixed columns): the
/// metric, then the runs' cells joined by " | ", under a header row.
std::vector<std::vector<std::string>> compare_metric_rows(const DigitalCompareModel& m) {
  std::vector<std::vector<std::string>> table;
  for (const auto& row : m.rows()) {
    std::string cells;
    for (std::size_t i = 1; i < row.size(); ++i) cells += (i == 1 ? "" : " | ") + row[i];
    table.push_back({row.front(), cells});
  }
  if (table.empty()) return table;
  std::string header;
  for (const std::string& h : m.header()) header += (header.empty() ? "" : " | ") + h;
  table.insert(table.begin(), {"", header});
  return table;
}

}  // namespace

void DigitalFlowScreens::refresh_compare() {
  if (!runs_) return;
  Win& w = *runs_;
  fill_table(w.table(7), compare_run_rows(compare_model_));
  w.button(7).set_enabled(compare_model_.can_compare());
  w.button(8).set_enabled(compare_model_.layout_enabled());
  w.button(8).set_tooltip(compare_model_.layout_note());
  std::vector<std::string> lines;
  if (compare_model_.loading()) lines.emplace_back("Comparing…");
  for (const std::string& d : compare_model_.difference_lines()) lines.push_back(d);
  lines.push_back("◆ " + compare_model_.layout_note());
  w.label(4).set_text(joined(lines));
  fill_table(w.table(8), compare_metric_rows(compare_model_));
}

namespace {

void add_picker(DigitalFlowScreens::Win& w, std::vector<std::string> items, int selected, std::function<void(int)> pick) {
  if (items.empty()) items.emplace_back("(none)");
  auto c = ui::ComboBox::create(items);
  if (selected >= 0) c->set_selected(selected);
  c->on_select(std::move(pick));
  w.picker_host.add(*c, 1.0F);
  w.combos.push_back(std::move(c));
}

}  // namespace

// --- Export Macro (Results pin 6) --------------------------------------------------------------

void DigitalFlowScreens::open_export() {
  if (!export_) build_export();
  export_model_.open();
  export_->inputs.at(0)->set_text(export_model_.request().cell);
  refresh_export();
}

void DigitalFlowScreens::build_export() {
  export_ = std::make_unique<Win>();
  Win& w = *export_;
  w.window = utility_window(ctx_, "Export Macro", 680, 480, w.close_requested);
  ui::Box column = column_box();
  ui::Box names = row_box();
  w.add_input(names, "Cell", [this](std::string t) { export_model_.set_cell(std::move(t)); refresh_export(); });
  w.add_input(names, "Parent folder (the package is <folder>/<cell>)",
              [this](std::string t) { export_model_.set_folder(std::move(t)); refresh_export(); }, 2.0F);
  column.add(names);
  ui::Box options = row_box();
  auto lef = ui::ComboBox::create({"LEF -hide (default)", "LEF full", "LEF -pinonly"});
  lef->on_select([this](int i) {
    export_model_.set_lef_mode(i == 1 ? LefMode::full : (i == 2 ? LefMode::pin_only : LefMode::hide));
    refresh_export();
  });
  options.add(*lef);
  w.combos.push_back(std::move(lef));
  w.add_input(options, "SPICE file (optional)", [this](std::string t) { export_model_.set_spice_file(std::move(t)); refresh_export(); });
  w.add_input(options, "Supply nets (vccd1 vssd1)", [this](const std::string& t) { export_model_.set_supply_nets(t); refresh_export(); });
  column.add(options);
  w.add_label(column, ctx_, true);  // label 0: the command line
  w.add_label(column, ctx_);        // label 1: findings and the package
  ui::Box footer = row_box();
  w.add_button(footer, "Check", false, [this] { export_model_.check(); refresh_export(); });  // button 0
  w.add_button(footer, "Export", true, [this] {  // button 1
    report(export_model_.export_package());
    refresh_export();
  });
  column.add(footer);
  column.set_accessible_name("Export Macro");
  w.window->set_content(column);
}

void DigitalFlowScreens::refresh_export() {
  if (!export_) return;
  Win& w = *export_;
  w.label(0).set_text(export_model_.command());
  std::vector<std::string> lines = export_model_.finding_lines();
  for (const std::string& p : export_model_.package_lines()) lines.push_back("● " + p);
  if (!export_model_.checked()) lines.emplace_back("◆ Check runs the pre-export pin checks; nothing is written.");
  w.label(1).set_text(joined(lines));
  w.button(0).set_enabled(export_model_.available());
  w.button(1).set_enabled(export_model_.can_export());
  w.button(1).set_tooltip(export_model_.export_label());
}

}  // namespace hefesto::shell::digital
