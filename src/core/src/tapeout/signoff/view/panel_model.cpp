// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The Sign-off panel's view model (see
// hefesto/tapeout/signoff/view/panel_model.hpp; design D15, Q-TAPEOUT-54, -68).
//
// Owner: SHELL.

#include "hefesto/tapeout/signoff/view/panel_model.hpp"

#include <algorithm>
#include <string>

#include "hefesto/tapeout/signoff/session/session.hpp"

namespace hefesto::tapeout::signoff {

namespace {

constexpr std::string_view kNeedsKlayoutCode = "TAPEOUT-SIGNOFF-301";
constexpr std::string_view kNoProviderCode = "TAPEOUT-SIGNOFF-401";

bool has_code(const ItemResult& item, std::string_view code) {
  return std::any_of(item.messages.begin(), item.messages.end(), [code](const Message& m) { return m.code == code; });
}

std::string note_for(const ItemResult& item, const WaiverEvaluation& waivers, const std::vector<std::string>& lapsed_items) {
  if (std::find(lapsed_items.begin(), lapsed_items.end(), item.id) != lapsed_items.end() && !waivers.covers(item.id)) {
    return "waiver lapsed";
  }
  if (has_code(item, kNeedsKlayoutCode)) {
    return "needs KLayout";
  }
  if (has_code(item, kNoProviderCode)) {
    return "no provider";
  }
  const std::uint64_t n = item.markers.size() + item.unlisted_markers;
  return n == 0 ? std::string{} : std::to_string(n) + (n == 1 ? " marker" : " markers");
}



}  // namespace

Chip chip_for(Result result) noexcept {
  switch (result) {
    case Result::pass:
      return {"●", "pass"};
    case Result::fail:
      return {"■", "fail"};
    case Result::warning:
      return {"▲", "warning"};
    case Result::waived:
      return {"◆", "waived"};
    case Result::not_applicable:
      return {"–", "n/a"};
    case Result::external:
      return {"◇", "external"};
    case Result::not_run:
      break;
  }
  return {"○", "not run"};
}

void SignoffPanelModel::load(const RunResult& run, const ChecklistProfile& profile, const WaiverEvaluation& waivers,
                             std::span<const Staleness> staleness, PanelContext context) {
  run_ = run;
  profile_ = profile;
  context_ = std::move(context);
  rows_.clear();
  needs_klayout_.clear();
  progress_.reset();
  const auto& lapsed = waivers.lapsed_items;
  for (std::size_t i = 0; i < run.items.size(); ++i) {
    const ItemResult& item = run.items[i];
    PanelRow row;
    row.item = item.id;
    row.title = item.title;
    row.result = item.result;
    row.severity = item.severity;
    row.stale = i < staleness.size() && staleness[i] != Staleness::fresh;
    row.waived = waivers.covers(item.id);
    row.chip = chip_for(row.waived ? Result::waived : item.result);
    row.severity_letter = item.severity == Severity::blocking ? "B" : "W";
    row.note = note_for(item, waivers, lapsed);
    if (row.note == "needs KLayout") {
      needs_klayout_.push_back(item.id);
    }
    rows_.push_back(std::move(row));
  }
  readiness_ = evaluate_ready(run, profile, waivers, staleness);
}

void SignoffPanelModel::set_progress(std::string item, std::size_t index, std::size_t count) {
  progress_ = "Item " + std::to_string(index) + " of " + std::to_string(count) + " · " + item;
}

RunSummary SignoffPanelModel::summary() const {
  RunSummary s;
  s.run_id = run_.run_id;
  s.blocking = readiness_.blocking.size();
  s.stale = static_cast<std::size_t>(std::count_if(rows_.begin(), rows_.end(), [](const PanelRow& r) { return r.stale; }));
  if (run_.state != RunState::complete) {
    s.chip = {"○", "Incomplete"};
  } else {
    s.chip = readiness_.ready ? Chip{"●", "Ready"} : Chip{"■", "Not ready"};
  }
  return s;
}

std::optional<std::string> SignoffPanelModel::banner() const {
  if (!context_.layout_differs) {
    return std::nullopt;
  }
  return std::string{"The open layout differs from the signed-off file"};
}

std::optional<std::string> SignoffPanelModel::klayout_banner() const {
  if (needs_klayout_.empty()) {
    return std::nullopt;
  }
  std::string text = "klayout not found. " + std::to_string(needs_klayout_.size()) +
                     (needs_klayout_.size() == 1 ? " deck item needs" : " deck items need") +
                     " a desktop with KLayout:";
  for (const auto& id : needs_klayout_) {
    text += " " + id;
  }
  return text + ". Set signoff.klayout_path, or attach a report produced elsewhere.";
}

std::optional<std::string> SignoffPanelModel::progress() const { return progress_; }

const ItemResult* SignoffPanelModel::find(std::string_view item) const noexcept {
  const auto it = std::find_if(run_.items.begin(), run_.items.end(), [item](const ItemResult& r) { return r.id == item; });
  return it == run_.items.end() ? nullptr : &*it;
}

std::size_t SignoffPanelModel::marker_count(std::string_view item) const noexcept {
  const ItemResult* found = find(item);
  return found == nullptr ? 0 : found->markers.size();
}

std::span<const Marker> SignoffPanelModel::markers(std::string_view item, std::size_t first, std::size_t count) const {
  const ItemResult* found = find(item);
  if (found == nullptr || first >= found->markers.size()) {
    return {};
  }
  return std::span<const Marker>{found->markers}.subspan(first, std::min(count, found->markers.size() - first));
}

std::vector<PanelAction> SignoffPanelModel::actions() const {
  const std::string out = context_.out.empty() ? std::string{} : " -out " + quote_word(context_.out);
  std::vector<PanelAction> list;
  if (progress_) {
    list.push_back(PanelAction{"Cancel", "", true, ""});  // the panel sets the run's cancel flag
  } else {
    list.push_back(PanelAction{"Run", "signoff run -profile " + quote_word(profile_.id) + out + " " + quote_word(context_.input),
                               !context_.input.empty(), context_.input.empty() ? "no file to check" : ""});
  }
  const ItemResult* item = selected_ ? find(*selected_) : nullptr;
  if (item == nullptr) {
    return list;
  }
  const auto spec = std::find_if(profile_.checks.begin(), profile_.checks.end(),
                                 [item](const ItemSpec& s) { return s.id == item->id; });
  const bool waivable = spec != profile_.checks.end() ? spec->waivable : item->waivable;
  const std::string refused = waivable ? "" : item->id + " cannot be waived: the program's precheck enforces it";
  list.push_back(PanelAction{"Waive item…", "", waivable, refused});
  list.push_back(PanelAction{"Waive marker…", "", waivable && !item->markers.empty(),
                             waivable ? (item->markers.empty() ? "no marker" : "") : refused});
  const bool deck = spec != profile_.checks.end() && spec->deck.has_value();
  list.push_back(PanelAction{"Attach…", "", deck, deck ? "" : "only KLayout deck items take a report"});
  return list;
}

}  // namespace hefesto::tapeout::signoff
