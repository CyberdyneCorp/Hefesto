// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The session's layout as files for the tiled fill (see export.hpp).
// The writer gets a context of its own (a scratch library, a copy of the
// grid, its own time-stamp log and file host on the store), so the user's
// session is only read.
//
// Owner: SKYFILL.

#include "tapeout/fill/sky130/export.hpp"

#include <memory>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include "hefesto/cell/host.hpp"
#include "hefesto/cell/mag_io.hpp"
#include "hefesto/cell/timestamps.hpp"
#include "hefesto/diag/sink.hpp"
#include "hefesto/platform/clock.hpp"
#include "hefesto/tapeout/fill/cell/fill_cell.hpp"
#include "tapeout/fill/sky130/session.hpp"

namespace hefesto::tapeout::fill::sky130_detail {

namespace {

// `top` and the cells below it, each once, the fill cell left out.
std::vector<const db::CellDef*> hierarchy(const db::CellDef& top) {
  std::vector<const db::CellDef*> order{&top};
  std::set<const db::CellDef*> seen{&top};
  for (std::size_t i = 0; i < order.size(); ++i) {
    for (const auto& use : order[i]->uses()) {
      const db::CellDef* child = use->def;
      if (child != nullptr && !is_fill_cell(top, *child) && seen.insert(child).second) {
        order.push_back(child);
      }
    }
  }
  return order;
}

}  // namespace

diag::Outcome<std::vector<platform::Path>> export_hierarchy(const editor::EditorState& session,
                                                            const db::CellDef& top, TileStore& store) {
  platform::FixedClock clock;
  diag::CollectingSink sink;
  db::CellLibrary scratch;
  tech::GridScale grid = session.grid;
  cell::TimestampLog stamps;
  const std::unique_ptr<cell::FileHost> host = cell::make_memory_file_host(store, store.folder());
  cell::CellIoContext ctx{store,
                          clock,
                          scratch,
                          session.technology.get(),
                          grid,
                          session.search_paths,
                          session.path_variables,
                          sink,
                          *host,
                          stamps,
                          nullptr,
                          &session.fonts,
                          session.drc.compat_settings().magic_compat,
                          session.property_compat,
                          nullptr,
                          {},
                          {},
                          {}};
  std::vector<platform::Path> files;
  for (const db::CellDef* def : hierarchy(top)) {
    const platform::Path file = store.folder() / (def->name() + ".mag");
    cell::WriteOptions options;
    options.target_file = file.string();
    if (diag::Status written = store.write_atomic(file, cell::write_mag(ctx, *def, options)); !written.ok()) {
      return written.error();
    }
    files.push_back(file);
  }
  return files;
}

diag::Outcome<platform::Path> export_stream(const FillRequest& request, TileStore& store) {
  const editor::EditorState& user = *request.session;
  diag::Outcome<std::vector<platform::Path>> cells = export_hierarchy(user, *request.top, store);
  if (!cells.ok()) {
    return cells.error();
  }
  const platform::Path stream = store.folder() / (request.top->name() + ".gds");
  FillSession writer(request.host, store);
  if (diag::Status ok = writer.load_technology(user.technology->file_name()); !ok.ok()) {
    return ok.error();
  }
  // Where the vendor GDS of an abstract is looked for.
  writer.editor().search_paths = user.search_paths;
  writer.editor().path_variables = user.path_variables;
  const std::string top = (store.folder() / request.top->name()).string();
  const std::vector<std::pair<std::string, std::vector<std::string>>> steps{
      {"drc", {"off"}}, {"crashbackups", {"stop"}}, {"load", {top, "-dereference"}}, {"gds", {"write", stream.string()}}};
  for (const auto& [name, args] : steps) {
    if (diag::Status ok = writer.run(name, args); !ok.ok()) {
      return ok.error();
    }
  }
  for (const platform::Path& file : cells.value()) {
    (void)store.remove(file);
  }
  return stream;
}

}  // namespace hefesto::tapeout::fill::sky130_detail
