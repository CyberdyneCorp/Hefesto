// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The Digital menu's block screens (digital_screens.hpp). Owner: SHELL.

#include "digital_screens.hpp"

#include <algorithm>
#include <filesystem>
#include <utility>

#include "hefesto/shell/digital_halo_overlay.hpp"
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

const std::vector<std::string>& source_labels() {
  static const std::vector<std::string> labels{"Run final/ folder", "MACROS entry", "Loose files"};
  return labels;
}

std::vector<std::string> orientation_labels() { return {kDefOrientations.begin(), kDefOrientations.end()}; }

int index_of(const std::vector<std::string>& items, const std::string& value) {
  for (std::size_t i = 0; i < items.size(); ++i) {
    if (items[i] == value) return static_cast<int>(i);
  }
  return -1;
}

std::vector<std::string> split_files(const std::string& text) {
  std::vector<std::string> out;
  std::size_t at = 0;
  while (at <= text.size()) {
    const std::size_t end = text.find(';', at);
    std::string part = text.substr(at, end == std::string::npos ? std::string::npos : end - at);
    if (!part.empty()) out.push_back(std::move(part));
    if (end == std::string::npos) break;
    at = end + 1;
  }
  return out;
}

}  // namespace

/// One utility window and the widgets the screens update.
struct DigitalScreens::Win {
  std::unique_ptr<ui::Window> window;
  bool close_requested = false;
  std::vector<std::unique_ptr<ui::Button>> buttons;
  std::vector<std::unique_ptr<ui::TextInput>> inputs;
  std::vector<std::unique_ptr<ui::ComboBox>> combos;
  std::vector<std::unique_ptr<ui::Table>> tables;
  std::vector<ui::Label> labels;
  ui::Box picker_host = ui::Box::horizontal();  // the Supply panel's rebuilt pickers

  ui::Button& button(std::size_t i) { return *buttons.at(i); }
  ui::Label& label(std::size_t i) { return labels.at(i); }
  ui::Table& table(std::size_t i) { return *tables.at(i); }
};

namespace {

ui::Label& add_label(std::vector<ui::Label>& labels, ui::Box& box, const ScreenContext& ctx, bool mono = false) {
  labels.push_back(ui::Label::create({}));
  ui::Label& l = labels.back();
  l.set_wrap(true);
  l.set_font_size(kTextSize);
  if (mono) l.set_font(ctx.runtime.mono_font());
  box.add(l);
  return l;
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

}  // namespace

DigitalScreens::DigitalScreens(ScreenContext& ctx, Run run, Print print)
    : ctx_(ctx),
      run_(std::move(run)),
      print_(std::move(print)),
      service_(ctx.editor(), [this](const std::string& line) { return run_(line); }),
      blocks_model_(service_),
      inspector_model_(service_),
      import_model_(service_, jobs_),
      place_model_(service_),
      supply_model_(service_),
      flow_(ctx, [this](const std::string& line) { return run_(line); },
            [this](const std::string& text, bool error) { print_(text, error); }) {
  set_halo_provider(core_halo_provider(ctx.editor()));
}

DigitalScreens::~DigitalScreens() {
  set_halo_provider({});
  (void)jobs_.request_cancel();
  jobs_.wait();
  for (std::unique_ptr<Win>* w : {&blocks_, &import_, &place_, &supply_}) {
    if (*w && (*w)->window) (*w)->window->destroy();
  }
}

bool DigitalScreens::choose(std::string_view script) {
  if (script == kBlocksPanelScript) {
    open_blocks();
  } else if (script == kImportBlockScript) {
    open_import();
  } else if (script == kPlaceBlockScript) {
    open_place();
  } else if (script == kSupplyPanelScript) {
    open_supply();
  } else {
    return flow_.choose(script);
  }
  return true;
}

// --- project open and the attachment hash check ------------------------------------------------

void DigitalScreens::open_project() {
  project_opened_ = true;
  std::error_code ec;
  const std::filesystem::path project = std::filesystem::current_path(ec);
  for (const Finding& f : service_.open_project(project)) print_(finding_line(f), f.severity != Severity::info);
  auto result = std::make_shared<std::vector<HashMismatch>>();
  hash_result_ = result;
  (void)jobs_.start(
      "Checking block attachments",
      [project, result](const ProgressSink& progress, const std::atomic<bool>& cancel) {
        *result = check_attachment_hashes(project, progress, cancel);
      },
      {}, [this](bool cancelled) { hash_check_ended(cancelled); });
}

void DigitalScreens::hash_check_ended(bool cancelled) {
  if (cancelled || !hash_result_) return;
  for (const HashMismatch& m : *hash_result_) print_(finding_line(m.finding), true);
  service_.set_hash_findings(std::move(*hash_result_));
  hash_result_.reset();
  if (blocks_) refresh_blocks();
}

void DigitalScreens::sync() {
  if (!project_opened_) open_project();
  jobs_.poll();
  close_requested();
  if (import_ && import_model_.phase() == ImportPhase::planning) refresh_import();
  flow_.sync();
}

void DigitalScreens::close_requested() {
  for (std::unique_ptr<Win>* w : {&blocks_, &import_, &place_, &supply_}) {
    if (!*w || !(*w)->close_requested) continue;
    if (w == &import_ && import_model_.phase() == ImportPhase::planning) {
      (void)import_model_.cancel();
      continue;  // closes once the plan has stopped
    }
    const ui::WidgetId id = (*w)->window->id();
    (*w)->window->destroy();
    ctx_.closed(id);
    w->reset();
  }
}

void DigitalScreens::report(const ServiceResult& result) {
  for (const Finding& f : result.findings) print_(finding_line(f), f.severity != Severity::info);
}

// --- Blocks window (pins 1-2) ------------------------------------------------------------------

namespace {

std::unique_ptr<ui::Window> utility_window(ScreenContext& ctx, std::string_view title, int w, int h,
                                           bool& close_flag) {
  auto window = std::make_unique<ui::Window>(title, w, h);
  window->set_min_size(w * 2 / 3, h * 2 / 3);
  window->set_clear_color(ctx.tokens().surface1);
  window->on_close_request([&close_flag] { close_flag = true; });
  if (!ctx.opened(*window)) window->set_topmost(true);
  return window;
}

void fill_block_rows(ui::Table& table, const std::vector<BlockRow>& rows) {
  table.set_rows(static_cast<int>(rows.size()), [&rows](int row, int col) {
    const auto i = static_cast<std::size_t>(row);
    if (i >= rows.size()) return std::string{};
    switch (col) {
      case 0:
        return rows[i].name;
      case 1:
        return rows[i].chip.text;
      case 2:
        return rows[i].pdk;
      default:
        return rows[i].warnings;
    }
  });
}

void fill_view_rows(ui::Table& table, const std::vector<InspectorViewRow>& rows) {
  table.set_rows(static_cast<int>(rows.size()), [&rows](int row, int col) {
    const auto i = static_cast<std::size_t>(row);
    if (i >= rows.size()) return std::string{};
    const InspectorViewRow& r = rows[i];
    const std::string cells[4] = {r.view, r.corner, r.size, r.hash};
    return col >= 0 && col < 4 ? cells[col] : std::string{};
  });
}

void fill_pin_rows(ui::Table& table, const std::vector<InspectorPinRow>& signal,
                   const std::vector<InspectorPinRow>& supply) {
  const std::size_t n = signal.size() + supply.size();
  table.set_rows(static_cast<int>(n), [&signal, &supply](int row, int col) {
    const auto i = static_cast<std::size_t>(row);
    const InspectorPinRow& r = i < signal.size() ? signal[i] : supply[i - signal.size()];
    const std::string cells[3] = {r.name, r.direction, r.use};
    return col >= 0 && col < 3 ? cells[col] : std::string{};
  });
}

std::string inspector_text(const InspectorView& v) {
  std::vector<std::string> lines{v.title + "  [" + v.chip.text + "]"};
  for (const InspectorField& f : v.fields) lines.push_back(f.label + ": " + f.value);
  for (const std::string& c : v.checks) lines.push_back(c);
  for (const InspectorField& m : v.metrics) lines.push_back(m.label + " = " + m.value);
  for (const std::string& w : v.warnings) lines.push_back(w);
  return joined(lines);
}

}  // namespace

void DigitalScreens::open_blocks() {
  if (!blocks_) build_blocks();
  refresh_blocks();
}

void DigitalScreens::build_blocks() {
  blocks_ = std::make_unique<Win>();
  Win& w = *blocks_;
  w.window = utility_window(ctx_, "Blocks", 860, 560, w.close_requested);
  ui::Box root = ui::Box::horizontal();
  root.set_padding(kPad, kPad, kPad, kPad);
  root.set_spacing(kPad);
  ui::Box left = ui::Box::vertical();
  left.set_spacing(kGap);
  auto list = ui::Table::create();
  list->add_column("Block", 120.0F, 1.0F, false);
  list->add_column("View", 90.0F, 0.0F, false);
  list->add_column("PDK", 70.0F, 0.0F, false);
  list->add_column("", 40.0F, 0.0F, false);
  list->on_select([this](int row) {
    const auto& rows = blocks_model_.rows();
    if (row >= 0 && static_cast<std::size_t>(row) < rows.size()) blocks_model_.select(rows[static_cast<std::size_t>(row)].name);
    refresh_inspector();
  });
  left.add(*list, 1.0F);
  add_label(w.labels, left, ctx_);  // 0: banners
  ui::Box actions = row_box();
  const auto add_button = [&](std::string_view text, std::function<void()> click) {
    auto b = ui::Button::create(text, false);
    b->on_click(std::move(click));
    actions.add(*b);
    w.buttons.push_back(std::move(b));
  };
  add_button("Import Block…", [this] { open_import(); });            // 0
  add_button("Place…", [this] { open_place(); });                     // 1
  add_button("Show full", [this] {  // 2
    report(blocks_model_.switch_representation(Representation::full));
    refresh_blocks();
  });
  add_button("Show abstract", [this] {  // 3
    report(blocks_model_.switch_representation(Representation::abstract));
    refresh_blocks();
  });
  left.add(actions);
  ui::Box right = ui::Box::vertical();
  right.set_spacing(kGap);
  add_label(w.labels, right, ctx_);  // 1: inspector fields
  auto views = ui::Table::create();
  for (const char* h : {"View", "Corner", "Size", "SHA-256"}) views->add_column(h, 80.0F, h[0] == 'S' ? 1.0F : 0.0F, false);
  views->on_select([this](int row) { view_row_ = row < 0 ? std::nullopt : std::optional<std::size_t>(row); });
  right.add(*views, 1.0F);
  auto pins = ui::Table::create();
  for (const char* h : {"Pin", "Direction", "Use"}) pins->add_column(h, 100.0F, 1.0F, false);
  right.add(*pins, 1.0F);
  root.add(left, 1.0F);
  root.add(right, 1.4F);
  root.set_accessible_name("Blocks");
  w.tables.push_back(std::move(list));   // 0
  w.tables.push_back(std::move(views));  // 1
  w.tables.push_back(std::move(pins));   // 2
  build_inspector_buttons(right);        // buttons 4, 5
  w.window->set_content(root);
}

void DigitalScreens::build_inspector_buttons(ui::Box& column) {
  Win& w = *blocks_;
  ui::Box inspect = row_box();
  auto reveal = ui::Button::create("Reveal file", false);  // 4: path to the console and the clipboard (Q-DIGITAL-106)
  reveal->on_click([this] { reveal_view_file(); });
  auto def = ui::Button::create("Open DEF view", false);  // 5
  def->on_click([this] { report(inspector_model_.open_def()); });
  inspect.add(*reveal);
  inspect.add(*def);
  column.add(inspect);
  w.buttons.push_back(std::move(reveal));
  w.buttons.push_back(std::move(def));
}

void DigitalScreens::reveal_view_file() {
  const std::string path = view_row_ ? inspector_model_.reveal_path(*view_row_) : std::string{};
  if (path.empty()) {
    print_("Select a view row in the inspector, then Reveal file.", false);
    return;
  }
  ui::set_clipboard_text(path);
  print_("Stored file (path copied): " + path, false);
}

void DigitalScreens::refresh_blocks() {
  if (!blocks_) return;
  blocks_model_.refresh();
  Win& w = *blocks_;
  fill_block_rows(w.table(0), blocks_model_.rows());
  w.label(0).set_text(blocks_model_.banners().empty() ? std::string{blocks_model_.title() + " · " +
                                                                    std::to_string(blocks_model_.count())}
                                                      : joined(blocks_model_.banners()));
  refresh_inspector();
}

void DigitalScreens::refresh_inspector() {
  if (!blocks_) return;
  Win& w = *blocks_;
  (void)inspector_model_.show(blocks_model_.selected());
  const auto& view = inspector_model_.view();
  w.label(1).set_text(view ? inspector_text(*view) : "Select a block to inspect it.");
  static const std::vector<InspectorViewRow> kNoViews;
  static const std::vector<InspectorPinRow> kNoPins;
  fill_view_rows(w.table(1), view ? view->views : kNoViews);
  fill_pin_rows(w.table(2), view ? view->pins : kNoPins, view ? view->supply_pins : kNoPins);
  const auto choices = blocks_model_.representation_choices();
  w.button(1).set_enabled(blocks_model_.can_place());
  const auto offers = [&choices](Representation r) {
    return std::find(choices.begin(), choices.end(), r) != choices.end();
  };
  w.button(2).set_visible(offers(Representation::full));
  w.button(3).set_visible(offers(Representation::abstract));
  w.button(4).set_enabled(view.has_value() && !view->views.empty());
  w.button(5).set_enabled(view.has_value() && view->has_def);
}

// --- Import Block sheet (pins 3-6) -------------------------------------------------------------

void DigitalScreens::open_import() {
  if (!import_) build_import();
  refresh_import();
}

void DigitalScreens::build_import() {
  service_.refresh_project();
  import_ = std::make_unique<Win>();
  Win& w = *import_;
  w.window = utility_window(ctx_, "Import Block", 760, 560, w.close_requested);
  w.window->on_files_dropped([this](std::vector<std::string> files) {
    import_model_.set_source(ImportSourceKind::files);
    import_model_.set_files(std::move(files));
    refresh_import();
  });
  ui::Box column = column_box();
  build_import_source(column);
  build_import_views(column);
  add_label(w.labels, column, ctx_);  // 1: progress, checks and findings
  build_import_footer(column);
  column.set_accessible_name("Import Block");
  w.window->set_content(column);
}

void DigitalScreens::build_import_source(ui::Box& column) {
  Win& w = *import_;
  ui::Box source = row_box();
  auto kind = ui::ComboBox::create(source_labels());
  kind->on_select([this](int i) {
    import_model_.set_source(static_cast<ImportSourceKind>(i < 0 ? 0 : i));
    refresh_import();
  });
  source.add(*kind);
  auto path = ui::TextInput::create("Folder, configuration file, or files separated by ;");
  path->on_change([this](std::string text) {
    if (import_model_.request().kind == ImportSourceKind::files) {
      import_model_.set_files(split_files(text));
    } else {
      import_model_.set_path(std::move(text));
    }
  });
  source.add(*path, 1.0F);
  column.add(source);
  ui::Box names = row_box();
  auto key = ui::TextInput::create("MACROS key");
  key->on_change([this](std::string text) { import_model_.set_macro_key(std::move(text)); });
  auto name = ui::TextInput::create("Block name (from the source)");
  name->on_change([this](std::string text) { import_model_.set_name(std::move(text)); });
  names.add(*key, 1.0F);
  names.add(*name, 1.0F);
  column.add(names);
  w.combos.push_back(std::move(kind));  // 0
  w.inputs.push_back(std::move(path));
  w.inputs.push_back(std::move(key));
  w.inputs.push_back(std::move(name));
}

void DigitalScreens::build_import_views(ui::Box& column) {
  Win& w = *import_;
  auto table = ui::Table::create();
  for (const char* h : {"File", "Inferred", "View", "Corner"}) table->add_column(h, 90.0F, h[0] == 'F' ? 1.0F : 0.0F, false);
  table->on_select([this](int row) { import_row_ = row < 0 ? std::nullopt : std::optional<std::size_t>(row); });
  column.add(*table, 1.0F);
  ui::Box correct = row_box();
  auto view = ui::ComboBox::create(view_choices());
  view->on_select([this](int i) {
    const auto rows = import_model_.view_rows();
    if (!import_row_ || *import_row_ >= rows.size() || i < 0) return;
    (void)import_model_.correct_view(rows[*import_row_].file, view_choices()[static_cast<std::size_t>(i)]);
    refresh_import();
  });
  correct.add(*view);
  add_label(w.labels, correct, ctx_, true);  // 0: the command line
  column.add(correct);
  w.combos.push_back(std::move(view));  // 1
  w.tables.push_back(std::move(table));
}

void DigitalScreens::build_import_footer(ui::Box& column) {
  Win& w = *import_;
  ui::Box footer = row_box();
  const auto add_button = [&](std::string_view text, bool primary, std::function<void()> click) {
    auto b = ui::Button::create(text, primary);
    b->on_click(std::move(click));
    footer.add(*b);
    w.buttons.push_back(std::move(b));
  };
  add_button("Check", false, [this] {  // 0
    service_.refresh_project();
    (void)import_model_.plan();
    refresh_import();
  });
  add_button("Cancel", false, [this] {  // 1
    if (!import_model_.cancel()) import_->close_requested = true;
  });
  add_button("Import", true, [this] { commit_import(); });  // 2
  column.add(footer);
}

namespace {

void fill_import_rows(ui::Table& table, const std::vector<ImportViewRow>& rows) {
  table.set_rows(static_cast<int>(rows.size()), [rows](int row, int col) {
    const auto i = static_cast<std::size_t>(row);
    if (i >= rows.size()) return std::string{};
    const std::string cells[4] = {rows[i].file, rows[i].inferred, (rows[i].corrected ? "✎ " : "") + rows[i].view,
                                  rows[i].corner};
    return col >= 0 && col < 4 ? cells[col] : std::string{};
  });
}

/// The sheet's status lines: unavailability, progress, checks, findings, readiness.
std::vector<std::string> import_lines(const DigitalImportModel& m) {
  std::vector<std::string> lines;
  if (!m.available()) lines.push_back(m.unavailable_text());
  if (const std::string p = m.progress_line(); !p.empty()) lines.push_back(p);
  for (const std::string& c : m.check_lines()) lines.push_back(c);
  for (const std::string& f : m.finding_lines()) lines.push_back(f);
  if (m.can_import()) lines.push_back(m.import_label() + " ready");
  return lines;
}

}  // namespace

void DigitalScreens::refresh_import() {
  if (!import_) return;
  Win& w = *import_;
  fill_import_rows(w.table(0), import_model_.view_rows());
  w.label(0).set_text(import_model_.command());
  w.label(1).set_text(joined(import_lines(import_model_)));
  w.button(0).set_enabled(import_model_.phase() != ImportPhase::planning);
  w.button(2).set_enabled(import_model_.can_import());
  w.button(2).set_tooltip(import_model_.import_label());
}

void DigitalScreens::commit_import() {
  const std::string line = import_model_.command();
  const ServiceResult result = import_model_.commit();
  if (ctx_.echo) ctx_.echo(line, result.ok ? "" : "import refused");
  report(result);
  if (result.ok && import_) import_->close_requested = true;
  refresh_blocks();
  refresh_import();
}

// --- Place Block dialog (pins 7-8) -------------------------------------------------------------

void DigitalScreens::open_place() {
  const auto block = blocks_model_.selected();
  if (!block) {
    open_blocks();
    print_("Select a block in the Blocks window, then Place….", false);
    return;
  }
  if (!place_) build_place();
  place_model_.open(*block);
  place_->inputs.at(2)->set_text(place_model_.request().instance);
  refresh_place();
}

void DigitalScreens::build_place() {
  place_ = std::make_unique<Win>();
  Win& w = *place_;
  w.window = utility_window(ctx_, "Place Block", 520, 360, w.close_requested);
  ui::Box column = column_box();
  ui::Box position = row_box();
  auto x = ui::TextInput::create("x (µm)");
  x->on_change([this](std::string t) {
    place_model_.set_x(std::move(t));
    refresh_place();
  });
  auto y = ui::TextInput::create("y (µm)");
  y->on_change([this](std::string t) {
    place_model_.set_y(std::move(t));
    refresh_place();
  });
  auto orientation = ui::ComboBox::create(orientation_labels());
  orientation->on_select([this](int i) {
    if (i >= 0) (void)place_model_.set_orientation(kDefOrientations[static_cast<std::size_t>(i)]);
    refresh_place();
  });
  position.add(*x, 1.0F);
  position.add(*y, 1.0F);
  position.add(*orientation);
  column.add(position);
  auto instance = ui::TextInput::create("Instance name");
  instance->on_change([this](std::string t) {
    place_model_.set_instance(std::move(t));
    refresh_place();
  });
  column.add(*instance);
  add_label(w.labels, column, ctx_, true);  // 0: the command line
  add_label(w.labels, column, ctx_);        // 1: field error or refusal
  ui::Box nearest = row_box();
  ui::Box footer = row_box();
  for (std::size_t i = 0; i < 2; ++i) {
    auto b = ui::Button::create(i == 0 ? "Use nearest below" : "Use nearest above", false);
    b->on_click([this, i] {
      if (!place_model_.use_nearest(i)) return;
      place_->inputs.at(0)->set_text(place_model_.request().x_um);
      place_->inputs.at(1)->set_text(place_model_.request().y_um);
      refresh_place();
    });
    nearest.add(*b);
    w.buttons.push_back(std::move(b));  // 0, 1
  }
  column.add(nearest);
  auto place = ui::Button::create("Place", true);
  place->on_click([this] {
    const ServiceResult r = place_model_.place();
    report(r);
    if (r.ok) place_->close_requested = true;
    refresh_place();
    refresh_blocks();
  });
  auto cancel = ui::Button::create("Cancel", false);
  cancel->on_click([this] { place_->close_requested = true; });
  footer.add(*cancel);
  footer.add(*place);
  column.add(footer);
  column.set_accessible_name("Place Block");
  w.buttons.push_back(std::move(place));   // 2
  w.buttons.push_back(std::move(cancel));  // 3
  w.inputs.push_back(std::move(x));
  w.inputs.push_back(std::move(y));
  w.inputs.push_back(std::move(instance));
  w.combos.push_back(std::move(orientation));
  w.window->set_content(column);
}

void DigitalScreens::refresh_place() {
  if (!place_) return;
  Win& w = *place_;
  w.label(0).set_text(place_model_.command());
  const std::string error = place_model_.field_error();
  w.label(1).set_text(error.empty() ? place_model_.refusal() : "▲ " + error);
  const auto& nearest = place_model_.nearest();
  for (std::size_t i = 0; i < 2; ++i) {
    w.button(i).set_visible(i < nearest.size());
    if (i < nearest.size()) w.button(i).set_tooltip(nearest[i].label);
  }
  w.button(2).set_enabled(place_model_.can_place());
  const int at = index_of(orientation_labels(), place_model_.request().orientation);
  if (at >= 0) w.combos.at(0)->set_selected(at);
}

// --- Supply panel (pin 9) ----------------------------------------------------------------------

void DigitalScreens::open_supply() {
  if (!supply_) build_supply();
  supply_model_.refresh();
  if (!supply_model_.instance() && !supply_model_.instances().empty()) {
    supply_model_.select_instance(supply_model_.instances().front());
  }
  rebuild_supply_pickers();
  refresh_supply();
}

void DigitalScreens::build_supply() {
  supply_ = std::make_unique<Win>();
  Win& w = *supply_;
  w.window = utility_window(ctx_, "Supply", 640, 520, w.close_requested);
  ui::Box column = column_box();
  w.picker_host.set_spacing(kGap);
  column.add(w.picker_host);
  auto table = ui::Table::create();
  for (const char* h : {"Pin", "Use", "Net"}) table->add_column(h, 120.0F, h[0] == 'N' ? 1.0F : 0.0F, false);
  table->on_select([this](int row) {
    supply_row_ = row < 0 ? std::nullopt : std::optional<std::size_t>(row);
    const auto rows = supply_model_.rows();
    if (supply_row_ && *supply_row_ < rows.size()) supply_model_.set_strap_pin(rows[*supply_row_].pin);
    refresh_supply();
  });
  column.add(*table, 1.0F);
  add_label(w.labels, column, ctx_, true);  // 0: map command
  add_label(w.labels, column, ctx_);        // 1: check lines
  ui::Box strap = row_box();
  auto layer = ui::TextInput::create("Layer");
  layer->on_change([this](std::string t) {
    supply_model_.set_strap_layer(std::move(t));
    refresh_supply();
  });
  auto point = ui::TextInput::create("x y (µm)");
  point->on_change([this](const std::string& t) {
    const std::size_t space = t.find(' ');
    supply_model_.set_strap_point(t.substr(0, space), space == std::string::npos ? "" : t.substr(space + 1));
    refresh_supply();
  });
  strap.add(*layer, 1.0F);
  strap.add(*point, 1.0F);
  column.add(strap);
  add_label(w.labels, column, ctx_);  // 2: strap lines
  add_label(w.labels, column, ctx_);  // 3: PDN and canvas pick lines
  ui::Box footer = row_box();
  const auto add_button = [&](std::string_view text, bool primary, std::function<void()> click) {
    auto b = ui::Button::create(text, primary);
    b->on_click(std::move(click));
    footer.add(*b);
    w.buttons.push_back(std::move(b));
  };
  add_button("Check", false, [this] {  // 0
    supply_model_.run_check();
    refresh_supply();
  });
  add_button("Draw strap", false, [this] {  // 1
    report(supply_model_.draw_strap());
    refresh_supply();
  });
  add_button("Apply", true, [this] {  // 2
    report(supply_model_.apply());
    refresh_supply();
  });
  build_supply_picks(footer);  // buttons 3-5
  column.add(footer);
  column.set_accessible_name("Supply");
  w.inputs.push_back(std::move(layer));
  w.inputs.push_back(std::move(point));
  w.tables.push_back(std::move(table));
  w.window->set_content(column);
}

void DigitalScreens::build_supply_picks(ui::Box& footer) {
  Win& w = *supply_;
  const auto add = [&](std::string_view text, std::function<void()> click) {
    auto b = ui::Button::create(text, false);
    b->on_click(std::move(click));
    footer.add(*b);
    w.buttons.push_back(std::move(b));
  };
  add("Copy PDN entries", [this] {  // 3
    const std::string text = supply_model_.pdn_text();
    if (!text.empty()) ui::set_clipboard_text(text);
    refresh_supply();
  });
  add("Use selection", [this] {  // 4: the canvas pick of the instance (the selected block instance)
    if (supply_model_.use_selection()) rebuild_supply_pickers();
    refresh_supply();
  });
  add("Use box centre", [this] {  // 5: the canvas pick of the rail point
    if (supply_model_.use_box_point()) {
      supply_->inputs.at(1)->set_text(supply_model_.strap().x_um + " " + supply_model_.strap().y_um);
    }
    refresh_supply();
  });
}

void DigitalScreens::rebuild_supply_pickers() {
  Win& w = *supply_;
  w.picker_host.clear();
  w.combos.clear();
  std::vector<std::string> instances = supply_model_.instances();
  if (instances.empty()) instances.push_back("(no block instances in the edit cell)");
  auto instance = ui::ComboBox::create(instances);
  instance->on_select([this](int i) {
    const auto& all = supply_model_.instances();
    if (i < 0 || static_cast<std::size_t>(i) >= all.size()) return;
    supply_model_.select_instance(all[static_cast<std::size_t>(i)]);
    supply_row_.reset();
    refresh_supply();
  });
  if (supply_model_.instance()) instance->set_selected(index_of(instances, *supply_model_.instance()));
  std::vector<std::string> nets = supply_model_.nets();
  if (nets.empty()) nets.push_back("(no nets)");
  auto net = ui::ComboBox::create(nets);
  net->on_select([this](int i) {
    const auto rows = supply_model_.rows();
    const auto& all = supply_model_.nets();
    if (!supply_row_ || *supply_row_ >= rows.size() || i < 0 || static_cast<std::size_t>(i) >= all.size()) return;
    (void)supply_model_.edit(rows[*supply_row_].pin, all[static_cast<std::size_t>(i)]);
    refresh_supply();
  });
  w.picker_host.add(*instance, 1.0F);
  w.picker_host.add(*net, 1.0F);
  w.combos.push_back(std::move(instance));
  w.combos.push_back(std::move(net));
}

void DigitalScreens::refresh_supply() {
  if (!supply_) return;
  Win& w = *supply_;
  const auto rows = supply_model_.rows();
  w.table(0).set_rows(static_cast<int>(rows.size()), [rows](int row, int col) {
    const auto i = static_cast<std::size_t>(row);
    if (i >= rows.size()) return std::string{};
    const std::string net = (rows[i].edited ? "✎ " : "") + rows[i].net + (rows[i].is_default ? "" : "  (mapped)");
    const std::string cells[3] = {rows[i].pin, rows[i].use, net};
    return col >= 0 && col < 3 ? cells[col] : std::string{};
  });
  w.label(0).set_text(supply_model_.has_edits() ? supply_model_.map_command() : supply_model_.strap_command());
  w.label(1).set_text(joined(supply_model_.check_lines()));
  w.label(2).set_text(joined(supply_model_.strap_lines()));
  w.label(3).set_text(joined(supply_model_.pdn_lines()));
  w.button(1).set_enabled(supply_model_.can_draw_strap());
  w.button(2).set_enabled(supply_model_.has_edits());
}

}  // namespace hefesto::shell::digital
