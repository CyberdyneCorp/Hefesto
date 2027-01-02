// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Analysis networks (capability reliability-ir-drop, "Power-grid network
// extraction"; openspec/changes/m10-reliability design D4, D6): the
// extresist network construction of one net with the analysis
// configuration (no construction-time reductions, no reduce(), hook R1's
// resistor rectangles), converted to Ω and µm, with load points from device
// annotation and black-box ports (Q-RELIABILITY-7), and the session cache
// keyed by (cell, net, staleness digest, extract style). This module is the
// only part of the area that reads the database (design "Area contracts").
//
// Owner: NETWORK.

#pragma once

#include <cstddef>
#include <cstdint>
#include <map>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <string_view>
#include <tuple>
#include <vector>

#include "hefesto/db/cell.hpp"
#include "hefesto/db/geometry.hpp"
#include "hefesto/diag/outcome.hpp"
#include "hefesto/extresist/network/network.hpp"
#include "hefesto/reliability/common.hpp"
#include "hefesto/tech/types.hpp"

namespace hefesto::extract {
class ExtStyle;
}
namespace hefesto::mask {
class OutputStyle;
}
namespace hefesto::tech {
class Technology;
}

namespace hefesto::reliability {

struct RectUm {
  double x1 = 0.0;
  double y1 = 0.0;
  double x2 = 0.0;
  double y2 = 0.0;

  friend bool operator==(const RectUm&, const RectUm&) = default;
};

struct AnalysisNode {
  std::string name;  // `<net>.n<k>`, k in construction order
  double x_um = 0.0;
  double y_um = 0.0;
  /// Added in R4: the node's share of BuildOptions::net_cap_f, by its
  /// conductor area (extresist-network, "Path resistance and capacitance
  /// distribution": each node's area times C / sum of the areas).
  double cap_f = 0.0;
};

struct AnalysisResistor {
  std::size_t a = 0;
  std::size_t b = 0;
  double ohms = 0.0;  // (double) r_mΩ / 1000
  tech::TileType type = 0;
  bool cut = false;      // a contact resistor
  double width_um = 0;   // wires: the tile width across the current
  std::int32_t cuts_x = 0;  // cuts: nx and ny
  std::int32_t cuts_y = 0;
  std::optional<RectUm> rect;  // the source rectangle (hook R1)
};

/// A load attachment point: a device terminal on the net, or a black-box
/// subcell port.
struct LoadPoint {
  std::string device;  // device instance name, or `<subcell use>/<port>`
  std::size_t node = 0;
  bool black_box = false;
  /// Added in R2: the device's model (empty for a black box), its gate
  /// width in µm when it is a MOSFET (0 otherwise; `estimate` loads), and
  /// the terminals on this node (`s`, `d`, `t<k>` for further S/D classes:
  /// the device-current map's terminal names).
  std::string model{};
  double width_um = 0.0;
  std::vector<std::string> terminals{};
};

struct AnalysisNetwork {
  std::string net;
  std::vector<AnalysisNode> nodes;
  std::vector<AnalysisResistor> resistors;
  std::vector<LoadPoint> loads;
};

/// A black-box subcell port on the net (Q-RELIABILITY-7).
struct BlackBoxPort {
  std::string name;  // `<use>/<port>`
  db::Rect rect;
  tech::TileType type = 0;
};

/// Where the net starts: a point on a layer of the net.
struct NetStart {
  std::string net;
  db::Point at;
  tech::TileType type = 0;
};

struct BuildOptions {
  const tech::Technology* technology = nullptr;
  const extract::ExtStyle* style = nullptr;
  const mask::OutputStyle* cif = nullptr;  // contact cut sizes
  double um_per_unit = 1.0;                // the cell's scale
  /// The devices of the cell from the `.ext` input model, named (each
  /// NetDevice's `name` the instance name, `model` its model, `width` the
  /// gate width in internal units for a MOSFET and 0 otherwise).
  extresist::DeviceAnnotations devices;
  std::vector<BlackBoxPort> black_boxes;
  /// Added in R2: the supply source points (ports or placed points), passed
  /// to the construction as ports so that each gets a node (no load).
  std::vector<BlackBoxPort> source_ports;
  Limits limits;
  bool magic_compat = true;
  CancelToken cancel;
  /// Added in R4: the net's capacitance (F), distributed over the nodes; 0:
  /// the nodes have none.
  double net_cap_f = 0.0;
};

/// Builds the analysis network of one net. REL-NET-001 when the net has no
/// geometry at the start or the construction fails; REL-LIMIT-006 above the
/// network limits.
[[nodiscard]] diag::Outcome<AnalysisNetwork> build_network(const db::CellDef& cell, const NetStart& start,
                                                           const BuildOptions& options);

/// The conversion of build_network() from an extresist network built with
/// `geometry` and `record_rectangles` set (exposed for tests).
[[nodiscard]] diag::Outcome<AnalysisNetwork> to_analysis(const extresist::Network& network, std::string_view net,
                                                         const BuildOptions& options);

/// Added in R2: the node of a source point: the first node inside `rect`
/// (µm, edges included), else the node nearest to its centre; nullopt for
/// an empty network.
[[nodiscard]] std::optional<std::size_t> find_node(const AnalysisNetwork& network, const RectUm& rect);

/// The cache key of "Power-grid network extraction".
struct NetworkKey {
  std::string cell;
  std::string net;
  std::string digest;  // the cell's staleness digest (design D11)
  std::string style;   // the extract style

  friend auto operator<=>(const NetworkKey&, const NetworkKey&) = default;
};

/// The session's network cache (design D6; reliability::Session::networks).
/// Thread-safe; any edit of a cell of the hierarchy drops that cell's
/// networks (invalidate_cell) or all of them (clear).
class NetworkCache {
 public:
  /// The network of `key`; nullptr on a miss. Counts hits (hits()).
  [[nodiscard]] std::shared_ptr<const AnalysisNetwork> find(const NetworkKey& key) const;
  /// Stores `network` under `key`. Added in R3: an entry of the same cell,
  /// net and style under another digest (an older state of the cell) is
  /// dropped, so the cache holds one network per (cell, net, style).
  void put(const NetworkKey& key, std::shared_ptr<const AnalysisNetwork> network);
  void invalidate_cell(std::string_view cell);
  void clear();
  [[nodiscard]] std::size_t size() const;
  /// Added in R3: how many find() calls found a network.
  [[nodiscard]] std::size_t hits() const;

 private:
  mutable std::mutex mutex_;
  std::map<NetworkKey, std::shared_ptr<const AnalysisNetwork>> entries_;
  mutable std::size_t hits_ = 0;
};

}  // namespace hefesto::reliability
