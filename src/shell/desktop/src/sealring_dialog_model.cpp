// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The Seal Ring dialog's view model (see sealring_dialog_model.hpp). Every
// rule comes from the core (parse_decimal, validate, preview, the
// generators' output lists), so the dialog and `sealring generate` agree.
// Owner: SHELL.

#include "sealring_dialog_model.hpp"

#include <utility>

#include "hefesto/tapeout/sealring/codes.hpp"
#include "hefesto/tapeout/sealring/gf180/gf180.hpp"
#include "hefesto/tapeout/sealring/ihp/ihp.hpp"
#include "hefesto/tapeout/sealring/recipe/limits.hpp"
#include "hefesto/tapeout/sealring/sky130/sky130.hpp"

namespace hefesto::shell {

namespace {

namespace sr = tapeout::sealring;

// A word for a Tcl command line: braced when it holds a space or a brace.
std::string tcl_word(const std::string& text) {
  if (text.find_first_of(" \t{}\"$[]\\;") == std::string::npos && !text.empty()) {
    return text;
  }
  return "{" + text + "}";
}

SealRingFieldError field_error(const diag::Diagnostic& d) {
  return SealRingFieldError{d.code, d.text, std::nullopt};
}

// The largest chip side under the 50 000 µm die limit (the nearest valid
// size offered with TAPEOUT-SEALRING-040): the limit less the ring on both
// sides (none with `outer`). ihp-sg13g2 has none: its limit depends on the
// separation, and the text states it.
std::optional<std::string> largest_side(const sr::Recipe& recipe, const sr::RingRequest& request) {
  if (recipe.kind == sr::Kind::ihp_side_corner) {
    return std::nullopt;
  }
  const std::int64_t ring = request.outer ? 0 : 2 * std::int64_t{recipe.ring_per_side_nm} * 1000;
  return sr::Decimal{sr::limits::kMaxSide.micro - ring}.to_string();
}

}  // namespace

diag::Outcome<sr::RingGeometry> SealRingPreviewJob::run() const {
  return sr::preview(recipe, request, sr::CancelToken{cancel.get()});
}

void SealRingPreviewSlot::offer(std::uint64_t edit, sr::RingGeometry geometry) {
  const std::lock_guard lock{mutex_};
  if (edit < done_) {
    return;  // a newer edit's preview already finished
  }
  geometry_ = std::move(geometry);
  done_ = edit;
}

std::optional<sr::RingGeometry> SealRingPreviewSlot::take(std::uint64_t current) {
  const std::lock_guard lock{mutex_};
  if (done_ != current) {
    if (done_ < current) {
      geometry_.reset();  // an older edit's: the current one may still finish
    }
    return std::nullopt;
  }
  std::optional<sr::RingGeometry> out = std::move(geometry_);
  geometry_.reset();
  return out;
}

SealRingDialogModel::SealRingDialogModel(SealRingDialogInput input)
    : input_{std::move(input)}, folder_{input_.folder}, preview_cancel_{std::make_shared<std::atomic<bool>>(false)} {
  if (boundary_available()) {
    width_ = input_.boundary_width->to_string();
    height_ = input_.boundary_height->to_string();
  }
  revalidate();
}

const sr::Recipe* SealRingDialogModel::current() const {
  return recipe_ < input_.recipes.size() ? &input_.recipes[recipe_] : nullptr;
}

bool SealRingDialogModel::boundary_available() const noexcept {
  return input_.boundary_width.has_value() && input_.boundary_height.has_value();
}

bool SealRingDialogModel::outer_applies() const {
  const sr::Recipe* r = current();
  return r != nullptr && r->kind != sr::Kind::ihp_side_corner && !wrap_;
}

bool SealRingDialogModel::separation_applies() const {
  const sr::Recipe* r = current();
  return r != nullptr && r->kind == sr::Kind::ihp_side_corner && !wrap_;
}

void SealRingDialogModel::edited() {
  ++edits_;
  preview_cancel_->store(true);
  preview_cancel_ = std::make_shared<std::atomic<bool>>(false);
  revalidate();
}

void SealRingDialogModel::set_recipe(std::size_t index) {
  if (index < input_.recipes.size()) {
    recipe_ = index;
    edited();
  }
}

void SealRingDialogModel::set_width(std::string text) {
  width_ = std::move(text);
  edited();
}

void SealRingDialogModel::set_height(std::string text) {
  height_ = std::move(text);
  edited();
}

void SealRingDialogModel::set_outer(bool on) {
  outer_ = on;
  edited();
}

void SealRingDialogModel::set_separation(std::string text) {
  separation_ = std::move(text);
  edited();
}

void SealRingDialogModel::set_folder(std::string folder) {
  folder_ = std::move(folder);
  edited();
}

void SealRingDialogModel::set_magic(bool on) {
  magic_ = on;
  edited();
}

bool SealRingDialogModel::magic_applies() const {
  // Round 3 (task 6.4): Q-TAPEOUT-13 made IHP's PCell the default ring, so
  // the dialog offers "Magic cell assembly" (D10) for ihp-sg13g2.
  return current() != nullptr && current()->kind == sr::Kind::ihp_side_corner;
}

void SealRingDialogModel::set_wrap(bool on) {
  wrap_ = on;
  if (on) {
    use_chip_boundary();
    return;
  }
  edited();
}

void SealRingDialogModel::use_chip_boundary() {
  if (boundary_available()) {
    width_ = input_.boundary_width->to_string();
    height_ = input_.boundary_height->to_string();
    outer_ = false;
  }
  edited();
}

void SealRingDialogModel::accept_nearest_width() {
  if (width_error_ && width_error_->nearest) {
    set_width(*width_error_->nearest);
  }
}

void SealRingDialogModel::accept_nearest_height() {
  if (height_error_ && height_error_->nearest) {
    set_height(*height_error_->nearest);
  }
}

bool SealRingDialogModel::generation_offered() const noexcept {
  return !input_.policy.supplied_by_program && !input_.recipes.empty();
}

std::string SealRingDialogModel::program_statement() const {
  if (!input_.policy.supplied_by_program) {
    return {};
  }
  return "The " + input_.policy.program + " program supplies the seal ring (" + std::string{sr::codes::kProgramRing} +
         "); no ring is generated.";
}

void SealRingDialogModel::revalidate() {
  width_error_.reset();
  height_error_.reset();
  separation_error_.reset();
  request_.reset();
  if (const sr::Recipe* recipe = current(); recipe != nullptr) {
    validate_sizes(*recipe);
  }
}

// Each field parsed on its own, then the request checked as the command
// checks it; an off-grid size is valid but offers its snapped value.
void SealRingDialogModel::validate_sizes(const sr::Recipe& recipe) {
  const auto w = sr::parse_decimal(width_);
  const auto h = sr::parse_decimal(height_);
  const auto e = separation_applies() ? sr::parse_decimal(separation_, sr::Quantity::separation)
                                      : diag::Outcome<sr::Decimal>{sr::Decimal{}};
  if (!w || !h || !e) {
    width_error_ = w ? std::nullopt : std::optional{field_error(w.error())};
    height_error_ = h ? std::nullopt : std::optional{field_error(h.error())};
    separation_error_ = e ? std::nullopt : std::optional{field_error(e.error())};
    return;
  }
  sr::RingRequest r;
  r.recipe = recipe.name;
  r.width = w.value();
  r.height = h.value();
  r.outer = outer_applies() && outer_;
  r.separation = e.value();
  auto checked = sr::validate(recipe, r);
  if (checked) {
    request_ = checked.value();
    return;
  }
  if (checked.error().text.starts_with("separation")) {  // checked first: it holds for both sides
    separation_error_ = field_error(checked.error());
    return;
  }
  width_error_ = side_error(recipe, r, r.width);
  height_error_ = side_error(recipe, r, r.height);
}

// One side checked on its own (a square request of that side), so the
// error is shown next to its field.
std::optional<SealRingFieldError> SealRingDialogModel::side_error(const sr::Recipe& recipe, sr::RingRequest r,
                                                                  const sr::Decimal& side) {
  r.width = side;
  r.height = side;
  auto checked = sr::validate(recipe, r);
  if (checked) {
    return std::nullopt;
  }
  SealRingFieldError error = field_error(checked.error());
  if (error.code == sr::codes::kLimit) {
    error.nearest = largest_side(recipe, r);
  }
  return error;
}

bool SealRingDialogModel::generate_enabled() const noexcept {
  return generation_offered() && request_.has_value();
}

std::string SealRingDialogModel::size_words() const {
  const sr::RingRequest& r = *request_;
  std::string words = r.width.to_string();
  if (r.height != r.width) {
    words += " " + r.height.to_string();
  }
  if (r.outer) {
    words += " -outer";
  }
  if (r.separation.micro != 0) {
    words += " -separation " + r.separation.to_string();
  }
  if (magic_ && magic_applies()) {
    words += " -magic";
  }
  return words;
}

std::string SealRingDialogModel::command_line(bool force) const {
  if (!generate_enabled()) {
    return {};
  }
  const std::string recipe = current()->name;
  const std::string tail = force ? " -force" : "";
  if (wrap_) {
    return "sealring wrap " + recipe + tail;
  }
  const std::string dir = folder_.empty() ? std::string{} : " -dir " + tcl_word(folder_);
  return "sealring generate " + recipe + " " + size_words() + dir + tail;
}

std::vector<platform::Path> SealRingDialogModel::existing_outputs(platform::FileSystem& fs) const {
  std::vector<platform::Path> found;
  if (!generate_enabled()) {
    return found;
  }
  sr::RingRequest r = *request_;
  r.dir = wrap_ ? platform::Path{} : platform::Path{folder_};
  std::vector<platform::Path> targets;
  if (current()->kind == sr::Kind::sky130_quadrant) {
    const auto files = sr::sky130::output_files(r);
    targets.assign(files.begin(), files.end());
  } else if (current()->kind == sr::Kind::ihp_side_corner && magic_) {
    targets = sr::ihp::output_files(r);
  } else if (current()->kind == sr::Kind::ihp_side_corner) {
    const auto files = sr::ihp::pcell_output_files(r);  // the default PCell ring (task 6.4)
    targets.assign(files.begin(), files.end());
  } else {
    const auto files = sr::gf180::output_files(r);
    targets.assign(files.begin(), files.end());
  }
  for (const platform::Path& path : targets) {
    if (fs.exists(path)) {
      found.push_back(path);
    }
  }
  return found;
}

std::optional<SealRingPreviewJob> SealRingDialogModel::start_preview() {
  preview_cancel_->store(true);
  preview_cancel_ = std::make_shared<std::atomic<bool>>(false);
  if (!request_ || current() == nullptr) {
    return std::nullopt;
  }
  return SealRingPreviewJob{*current(), *request_, preview_cancel_};
}

}  // namespace hefesto::shell
