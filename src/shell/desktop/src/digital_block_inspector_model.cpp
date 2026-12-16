// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The Block Inspector's view model (digital_block_inspector_model.hpp). Owner: SHELL.

#include "hefesto/shell/digital_block_inspector_model.hpp"

#include <array>
#include <cstdio>
#include <string_view>

namespace hefesto::shell::digital {

namespace {

// Spec "Attached views": the views Hefesto does not interpret for layout,
// and the secondary GDS variants of a run's final/.
constexpr std::array<std::string_view, 11> kAttachmentViews{"lib", "spef",    "sdf",     "sdc",        "odb", "json_h",
                                                            "nl",  "vh", "metrics", "mag_gds", "klayout_gds"};

std::string source_text(const BlockDetail& d) {
  std::string s = d.source_kind;
  if (!d.run_tag.empty()) s += " " + d.run_tag;
  else if (!d.source_origin.empty()) s += " " + d.source_origin;
  return s;
}

std::vector<InspectorField> detail_fields(const BlockDetail& d) {
  std::string pdk = d.summary.pdk;
  if (!d.summary.pdk_version.empty()) pdk += " · " + d.summary.pdk_version;
  if (!d.scl.empty()) pdk += " · " + d.scl;
  std::vector<InspectorField> out{{"PDK", pdk}, {"Source", source_text(d)}};
  if (!d.librelane_version.empty()) out.push_back({"LibreLane", d.librelane_version});
  out.push_back({"Halo", d.halo + " µm"});
  out.push_back({"Extraction", d.extraction});
  return out;
}

InspectorViewRow view_row(const ViewFile& f) {
  InspectorViewRow row;
  row.view = f.view;
  row.corner = f.corner.empty() ? "–" : f.corner;
  row.size = size_text(f.bytes);
  row.hash = (f.hash_mismatch ? "▲ " : "") + short_hash(f.sha256);
  row.path = f.path;
  row.attachment = is_attachment(f.view);
  row.hash_mismatch = f.hash_mismatch;
  return row;
}

bool is_supply(const BlockPin& p) { return p.use == "power" || p.use == "ground"; }

std::string check_line(const BlockCheck& c) {
  const std::string mark = c.severity == Severity::info ? "●" : severity_mark(c.severity);
  return mark + " " + std::to_string(c.check) + " " + c.message;
}

}  // namespace

std::string size_text(std::uint64_t bytes) {
  constexpr std::array<std::string_view, 4> kUnits{"B", "KiB", "MiB", "GiB"};
  double value = static_cast<double>(bytes);
  std::size_t unit = 0;
  while (value >= 1024.0 && unit + 1 < kUnits.size()) {
    value /= 1024.0;
    ++unit;
  }
  std::array<char, 32> buf{};
  const int decimals = (unit == 0 || value >= 10.0) ? 0 : 1;
  std::snprintf(buf.data(), buf.size(), "%.*f %s", decimals, value, kUnits[unit].data());
  return buf.data();
}

std::string short_hash(const std::string& sha256) {
  if (sha256.size() <= 8) return sha256;
  return sha256.substr(0, 4) + "…" + sha256.substr(sha256.size() - 4);
}

bool is_attachment(const std::string& view) {
  for (const std::string_view v : kAttachmentViews) {
    if (v == view) return true;
  }
  return false;
}

InspectorView inspector_view(const BlockDetail& detail) {
  InspectorView v;
  v.title = "Block " + detail.summary.name;
  v.chip = block_chip(detail.summary);
  v.fields = detail_fields(detail);
  for (const ViewFile& f : detail.views) {
    v.views.push_back(view_row(f));
    if (f.view == "def") v.has_def = true;
    if (f.hash_mismatch) {
      v.warnings.push_back(finding_line(
          {"DIGITAL-BLOCK-009", Severity::warning, f.path + ": hash no longer matches the manifest"}));
    }
  }
  for (const BlockPin& p : detail.pins) {
    (is_supply(p) ? v.supply_pins : v.pins).push_back({p.name, p.direction, p.use});
  }
  for (const BlockCheck& c : detail.checks) v.checks.push_back(check_line(c));
  for (const BlockMetric& m : detail.metrics) v.metrics.push_back({m.name, m.value});
  for (const Finding& f : detail.findings) v.warnings.push_back(finding_line(f));
  return v;
}

bool DigitalBlockInspectorModel::show(const std::optional<std::string>& block) {
  view_.reset();
  block_.reset();
  if (!block) return true;
  const std::optional<BlockDetail> detail = service_.block_info(*block);
  if (!detail) return false;
  view_ = inspector_view(*detail);
  block_ = block;
  return true;
}

std::string DigitalBlockInspectorModel::reveal_path(std::size_t row) const {
  if (!view_ || !block_ || row >= view_->views.size()) return {};
  return service_.stored_path(*block_, view_->views[row].path);
}

ServiceResult DigitalBlockInspectorModel::open_def() {
  if (!view_ || !block_ || !view_->has_def) {
    return ServiceResult{false, {Finding{"DIGITAL-BLOCK-002", Severity::error,
                                         "Block " + block_.value_or("") + " has no def view."}}};
  }
  return service_.open_def_view(*block_);
}

}  // namespace hefesto::shell::digital
