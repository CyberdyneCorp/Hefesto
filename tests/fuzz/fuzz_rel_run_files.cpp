// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// libFuzzer target for stored reliability runs (capabilities
// reliability-ir-drop "Reliability run storage", "Reliability input limits",
// reliability-visualization "Overlay datasets", "Violation browser";
// hefesto-testing-strategy "Parser fuzzing"; m10-reliability design D16, task
// 15.1). The input is one file of a run folder: it is read as `run.json` and
// as each CSV file (the header line selects one), and the rows that parse go
// through the views.
//
// Owner: VIS (reader).

#include <cstddef>
#include <cstdint>
#include <string_view>
#include <utility>
#include <vector>

#include "fuzz_common.hpp"
#include "hefesto/platform/file_system.hpp"
#include "hefesto/reliability/store/store.hpp"
#include "hefesto/reliability/vis/browser.hpp"
#include "hefesto/reliability/vis/heat_map.hpp"
#include "hefesto/reliability/vis/run_files.hpp"
#include "hefesto/reliability/vis/time_cursor.hpp"
#include "hefesto/reliability/vis/vis.hpp"

namespace {

namespace rel = hefesto::reliability;

void read_run(std::string_view text) {
  hefesto::platform::MemoryFileSystem fs;
  if (!fs.write_atomic("/run/run.json", text).ok()) {
    return;
  }
  auto run = rel::read_run(fs, "/run");
  if (!run.ok()) {
    return;
  }
  (void)rel::to_json(run.value().staleness);
  (void)rel::is_stale(run.value().staleness, rel::StalenessRecord{}, false);
  (void)rel::drop_budget_mv(run.value());
  rel::RunData data;
  data.run = std::move(run).value();
  (void)rel::datasets(data);
  rel::TimeCursor cursor(data);
  cursor.move_to(1e-9);
}

template <typename Row>
bool take(hefesto::diag::Outcome<rel::Rows<Row>> parsed, std::vector<Row>& into) {
  if (parsed.ok()) {
    into = std::move(parsed.value().rows);
  }
  return !into.empty();
}

void show(const rel::RunData& data) {
  rel::DatasetOptions options;
  options.time_s = 1e-9;
  for (const rel::VisDataset& set : rel::datasets(data, options)) {
    (void)rel::heat_map_scene(set, rel::HeatView{0.0, 0.0, 10.0, 200, 200});
    (void)rel::region_at(set, 0.0, 0.0);
  }
  rel::ViolationBrowser browser(data);
  browser.sort(rel::BrowserColumn::location);
  (void)browser.next();
}

void read_csv(std::string_view text) {
  rel::Limits limits;
  limits.run_file_rows = 4096;
  rel::RunData ir;
  bool rows = take(rel::parse_nodes_csv(text, limits), ir.nodes);
  rows = take(rel::parse_devices_csv(text, limits), ir.devices) || rows;
  rows = take(rel::parse_geometry_csv(text, limits), ir.geometry) || rows;
  if (auto branches = rel::parse_branches_csv(text, limits); branches.ok()) {
    ir.branches = std::move(branches.value().rows);
  }
  if (auto series = rel::parse_series_csv(text, limits); series.ok()) {
    ir.series = std::move(series.value().rows);
  }
  rows = rows || ir.branches || ir.series;
  rel::RunData em;
  em.run.kind = rel::RunKind::em;
  em.geometry = ir.geometry;
  if (take(rel::parse_em_items_csv(text, limits), em.em) || !em.geometry.empty()) {
    show(em);
  }
  if (rows) {
    show(ir);
  }
}

}  // namespace

extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t* data, std::size_t size) {
  const auto text = hefesto::fuzz::as_text(data, size);
  read_run(text);
  read_csv(text);
  return 0;
}
