// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Supply definitions of an IR-drop run (capability reliability-ir-drop,
// "Supply definitions"; design D8): from the analysed cell's ports (`use
// power` / `use ground`), the cell's setup file and the command options,
// in that order of increasing precedence. REL-IR-001 for a supply with no
// source point. Pure: no session, no files.
//
// Owner: IR.

#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "hefesto/db/geometry.hpp"
#include "hefesto/db/label.hpp"
#include "hefesto/diag/outcome.hpp"
#include "hefesto/tech/types.hpp"

namespace hefesto::db {
class CellDef;
}

namespace hefesto::reliability {

enum class Polarity : std::uint8_t { power, ground };

[[nodiscard]] std::string_view to_string(Polarity polarity) noexcept;

/// A source point: a port of the net, or a point the user placed on a layer
/// of the net (rect is then the point), with its series resistance R_s.
struct SourcePoint {
  std::string name;  // the port name, or `x,y` of a placed point
  db::Rect rect;     // internal units
  tech::TileType type = 0;
  double series_ohms = 0.0;
};

/// A port label of the analysed cell.
struct PortInfo {
  std::string net;
  db::PortUse use = db::PortUse::default_use;
  db::Rect rect;
  tech::TileType type = 0;
};

/// The port labels of `cell`, in label order.
[[nodiscard]] std::vector<PortInfo> cell_ports(const db::CellDef& cell);

/// One supply as the setup file or the command options give it; unset
/// members fall back to the lower-precedence source.
struct SupplyRequest {
  std::string net;
  std::optional<double> volts;
  std::optional<Polarity> polarity;
  std::optional<double> budget_v;
  std::vector<SourcePoint> sources;  // empty: the ports of the net
};

struct Supply {
  std::string net;
  Polarity polarity = Polarity::power;
  double volts = 0.0;
  std::vector<SourcePoint> sources;
  std::optional<double> budget_v;  // nullopt: the default of "Drop budget and violations"
};

/// "Supply definitions". The nets are those of `options` when
/// `options_select` (`irdrop -net`), else those of `setup`, else every port
/// net with `use power` or `use ground`; requests for other nets only
/// override values. Nets are in code-point order. Polarity: option, setup,
/// then the port's use; none fails with REL-CMD-001 (the user must
/// choose). V_nom: option, setup, 0 for ground; a power supply without one
/// fails with REL-CMD-001. Sources: option or setup points, else the ports
/// of the net; none fails with REL-IR-001 naming the net.
[[nodiscard]] diag::Outcome<std::vector<Supply>> resolve_supplies(const std::vector<PortInfo>& ports,
                                                                  const std::vector<SupplyRequest>& setup,
                                                                  const std::vector<SupplyRequest>& options,
                                                                  bool options_select);

}  // namespace hefesto::reliability
