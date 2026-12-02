// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Embedded graphs (capability schematic-simulation-integration "Embedded
// graphs"): the model a view draws for a graph box (a box on layer 2 whose
// `flags` contain `graph`) from the loaded results (schem/sim/raw_data.hpp).
// The box's attributes are never changed here: they are kept byte for byte
// by the document (capability schematic-file-format).
//
// The keys read: `node` (vectors, LF- or blank-separated, each optionally
// `"label;expr"`), `color` (layer numbers, one per node), `x1` `x2` `y1`
// `y2`, `divx` `divy` `subdivx` `subdivy`, `unitx` `unity`, `logx` `logy`,
// `dataset` (-1 all), `sim_type`, `rawfile`, `autoload`. Every other key is
// a display option kept as written (`digital`, `cursor1_x`, ...).
//
// Hefesto's rules where the spec names no result (the same in both modes
// of `xschem-compat` until the task 3.9 captures pin xschem's; proposed row
// R7-SCHEMSIM-3): a graph whose `sim_type` names another analysis than the
// loaded results', or whose `rawfile` names other results (compared by file
// name, case-sensitively), shows no data; a node expression is one vector
// matched as `xschem raw` matches names (arithmetic over vectors is pending
// with SCHEM-SIM-02 and gives a trace without data); a missing `color`
// entry takes the layer of the previous node, else 4; a dataset outside
// the results shows no data.
//
// Added in M9 R7 (SCHEMSIM, task 16.2). Owner: SCHEMSIM.

#pragma once

#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "hefesto/schem/sim/raw_data.hpp"

namespace hefesto::schem {

/// One trace of a graph.
struct GraphTrace {
  std::string label;  // the node's label (the expression when none)
  std::string expr;   // the expression
  int color = 4;      // the layer number
  bool found = false; // the expression names a vector of the loaded results
  std::vector<double> x;
  std::vector<double> y;
};

struct GraphModel {
  std::string sim_type;
  std::string rawfile;
  bool autoload = false;
  int dataset = -1;
  std::optional<double> x1, x2, y1, y2;
  bool logx = false;
  bool logy = false;
  std::string unitx;
  std::string unity;
  /// The results match the graph's `sim_type` and `rawfile` (when set).
  bool shows_results = false;
  std::vector<GraphTrace> traces;
};

/// True when a box of `layer` with properties `props` is a graph box.
[[nodiscard]] bool is_graph_box(int layer, std::string_view props);

/// The graph of a box with properties `props`, its traces drawn from
/// `loaded` (nullptr or nothing loaded: traces without data).
[[nodiscard]] GraphModel graph_model(std::string_view props, const RawResults* loaded);

/// The node entries of a `node` value: blank- or LF-separated, a `"..."`
/// entry kept whole without its quotes.
[[nodiscard]] std::vector<std::string> graph_nodes(std::string_view node);

}  // namespace hefesto::schem
