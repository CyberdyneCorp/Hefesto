// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Preparing a co-simulation (reliability/ir/cosim.hpp).
//
// Owner: COSIM.

#include "reliability/ir/cosim.hpp"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <map>
#include <optional>
#include <set>
#include <sstream>
#include <string_view>

#include <nlohmann/json.hpp>

#include "hefesto/cmd/context.hpp"
#include "hefesto/editor/editor_state.hpp"
#include "hefesto/platform/services.hpp"
#include "hefesto/reliability/codes.hpp"
#include "hefesto/reliability/store/store.hpp"
#include "hefesto/reliability/vis/cross_probe.hpp"
#include "hefesto/sim/cmd/commands.hpp"
#include "hefesto/sim/deck/spice_text.hpp"
#include "reliability/cmd/session.hpp"
#include "reliability/ir/supplies.hpp"

namespace hefesto::reliability::cosim {

namespace {

constexpr double kZeroOhms = 1e-3;
constexpr std::size_t kJobJsonBytes = std::size_t{256} << 20;  // the netMap may be long

diag::Diagnostic refused(const std::string& why) {
  return diag::make_native(codes::kIrCosimBase, "irdrop -source cosim -prepare: " + why);
}

std::string lower(std::string_view text) {
  std::string out{text};
  std::transform(out.begin(), out.end(), out.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
  return out;
}

std::vector<std::string> words_of(const std::string& line) {
  std::istringstream in{line};
  std::vector<std::string> out;
  for (std::string word; in >> word;) {
    out.push_back(std::move(word));
  }
  return out;
}

std::string joined(const std::vector<std::string>& words) {
  std::string out;
  for (const std::string& word : words) {
    out += (out.empty() ? "" : " ") + word;
  }
  return out;
}

/// Whether a node word is net `net` or one of its `extresist` nodes
/// (`<net>.t<n>`, `.n<n>`, `.r<n>`: parasitic mode rc).
bool on_net(const std::string& word, const std::string& net) {
  if (word == net) {
    return true;
  }
  if (!word.starts_with(net + ".") || word.size() < net.size() + 3) {
    return false;
  }
  const char kind = word[net.size() + 1];
  return (kind == 't' || kind == 'n' || kind == 'r') &&
         std::all_of(word.begin() + static_cast<std::ptrdiff_t>(net.size()) + 2, word.end(),
                     [](unsigned char c) { return std::isdigit(c) != 0; });
}

/// The word index of terminal `t` on a device card: a transistor's drain is
/// its first node and its source the third (`M d g s b`), another device's
/// ends are its first two nodes. The other end when the wanted one is not
/// on the net (a single-terminal device), 0 when neither is.
std::size_t terminal_word(const std::vector<std::string>& words, const std::string& t, const std::string& net) {
  const char kind = static_cast<char>(std::tolower(static_cast<unsigned char>(words.front().front())));
  const std::size_t second = kind == 'm' || kind == 'x' ? 3 : 2;
  const auto fits = [&](std::size_t k) { return k < words.size() && on_net(words[k], net); };
  const std::size_t want = t == "d" ? 1 : second;
  const std::size_t other = t == "d" ? second : 1;
  return fits(want) ? want : fits(other) ? other : 0;
}

/// The DUT's own subcircuit: the lines after `.subckt <cell>` to `.ends`.
struct Body {
  std::size_t first = 0;
  std::size_t end = 0;  // the `.ends` line
  std::map<std::string, std::size_t> cards;  // lower-case instance name -> line
};

std::optional<Body> find_body(const std::vector<std::string>& lines, const std::string& cell) {
  Body body;
  bool inside = false;
  for (std::size_t k = 0; k < lines.size(); ++k) {
    const std::vector<std::string> words = words_of(lines[k]);
    const std::string head = words.empty() ? std::string{} : lower(words.front());
    if (head == ".subckt" && words.size() > 1 && lower(words[1]) == lower(cell)) {
      inside = true;
      body.first = k + 1;
    } else if (inside && head == ".ends") {
      body.end = k;
      return body;
    } else if (inside && !head.empty() && head.front() != '+' && head.front() != '*' && head.front() != '.') {
      body.cards.emplace(head, k);
    }
  }
  return std::nullopt;
}

class Writer {
 public:
  Writer(std::vector<std::string> lines, Body body, double um_per_unit)
      : lines_(std::move(lines)), body_(std::move(body)), um_per_unit_(um_per_unit) {}

  diag::Status add(const GridNet& grid) {
    const AnalysisNetwork& n = grid.network;
    const std::vector<std::size_t> rank = canonical_nodes(n);
    const auto node = [&](std::size_t k) { return n.net + ".g" + std::to_string(rank[k]); };
    for (const LoadPoint& load : n.loads) {
      if (diag::Status st = tie(load, n.net, node(load.node)); !st.ok()) {
        return st;
      }
    }
    const std::vector<std::size_t> order = canonical_resistors(n);
    for (std::size_t item = 0; item < order.size(); ++item) {
      const AnalysisResistor& r = n.resistors[order[item]];
      cards_.push_back(grid_card_name(n.net, std::to_string(item)) + " " + node(r.a) + " " + node(r.b) + " " +
                       sim::format_g12(r.ohms > 0.0 ? r.ohms : kZeroOhms));
    }
    add_sources(grid, node);
    for (std::size_t k = 0; k < n.nodes.size(); ++k) {
      const std::string name = node(k);
      entries_.push_back(sim::NetNameEntry{n.net, name, "xdut." + lower(name), point_of(n.nodes[k]), name});
    }
    return diag::Done{};
  }

  sim::DutReplacement finish() {
    lines_.insert(lines_.begin() + static_cast<std::ptrdiff_t>(body_.end), cards_.begin(), cards_.end());
    return sim::DutReplacement{std::move(lines_), std::move(entries_)};
  }

 private:
  /// Moves the terminals of a load from the net to its node.
  diag::Status tie(const LoadPoint& load, const std::string& net, const std::string& node) {
    const auto card = body_.cards.find(lower(load.device));
    if (load.black_box || card == body_.cards.end()) {
      return refused("the DUT netlist has no card for " + load.device + " on net " + net);
    }
    std::vector<std::string> words = words_of(lines_[card->second]);
    for (const std::string& t : load.terminals) {
      const std::size_t at = terminal_word(words, t, net);
      if (at == 0) {
        return refused("terminal " + t + " of " + load.device + " is not on net " + net + " in the DUT netlist");
      }
      words[at] = node;
    }
    lines_[card->second] = joined(words);
    return diag::Done{};
  }

  template <typename NodeName>
  void add_sources(const GridNet& grid, const NodeName& node) {
    const std::string& net = grid.network.net;
    std::set<std::size_t> shorted;  // a second 0 V source on a node would close a loop
    std::size_t j = 0;
    for (const auto& [at, ohms] : grid.sources) {
      const std::string tail = net + "_" + std::to_string(j++) + " " + net + " " + node(at) + " ";
      if (ohms > 0.0) {
        cards_.push_back("Rsrc_" + tail + sim::format_g12(ohms));
      } else if (shorted.insert(at).second) {
        cards_.push_back("Vsrc_" + tail + "0");
      }
    }
  }

  [[nodiscard]] sim::LayoutPoint point_of(const AnalysisNode& n) const {
    const auto unit = [&](double um) { return static_cast<db::Coord>(std::lround(um / um_per_unit_)); };
    return sim::LayoutPoint{{}, db::Point{unit(n.x_um), unit(n.y_um)}};
  }

  std::vector<std::string> lines_;
  Body body_;
  double um_per_unit_;
  std::vector<std::string> cards_;
  std::vector<sim::NetNameEntry> entries_;
};

/// The base job: its testbench and corner.
struct Base {
  std::string job;
  sim::Testbench testbench;
};

/// Why the job's result is not a transient or operating point; empty: it is.
std::string wrong_analysis(const session::JobData& job) {
  if (session::time_vector(job.vectors) != nullptr) {
    return {};
  }
  const bool point = !job.vectors.empty() && std::all_of(job.vectors.begin(), job.vectors.end(), [](const sim::Vector& v) {
    return !v.complex && v.real.size() == 1;
  });
  return point ? "" : "job " + job.id + " is not a transient or operating-point job";
}

diag::Outcome<Base> base_job(platform::FileSystem& files, const editor::EditorState& editor, const IrOptions& o,
                             const std::string& cell) {
  auto job = session::read_job(files, o.project, o.job);
  if (!job.ok()) {
    return job.error();
  }
  const std::string& id = job.value().id;
  if (const std::string why = wrong_analysis(job.value()); !why.empty()) {
    return refused(why);
  }
  auto text = files.read_at_most(o.project / "sim" / id / "job.json", kJobJsonBytes);
  const nlohmann::json doc = text.ok() ? nlohmann::json::parse(text.value(), nullptr, false) : nlohmann::json{};
  const auto member = [&](const char* name) {
    const auto it = doc.is_object() ? doc.find(name) : doc.end();
    return it != doc.end() && it->is_string() ? it->get<std::string>() : std::string{};
  };
  const std::string name = member("testbench");
  const auto tb = std::find_if(editor.sim.testbenches.begin(), editor.sim.testbenches.end(),
                               [&](const sim::Testbench& t) { return t.name == name; });
  if (name.empty() || tb == editor.sim.testbenches.end()) {
    return refused("job " + id + " has no testbench in this session" + (name.empty() ? "" : " (" + name + ")"));
  }
  if (tb->dut.kind != sim::CircuitSource::Kind::layout || tb->dut.name != cell) {
    return refused("testbench " + name + " of job " + id + " does not simulate the layout of " + cell);
  }
  Base base{id, *tb};
  if (const std::string corner = member("corner"); !corner.empty() && corner != "default") {
    base.testbench.corner = corner;
  }
  base.testbench.extra_lines.emplace_back(".save all");  // the run reads every node voltage
  return base;
}

diag::Outcome<std::vector<GridNet>> grids_of(const supplies::Prepared& p, editor::EditorState& editor,
                                             const IrOptions& o) {
  std::vector<GridNet> out;
  for (const Supply& s : p.supplies) {
    auto network = session::net_network(p.cell, editor, s.net, s.sources, o.limits, {});
    if (!network.ok()) {
      return network.error();
    }
    GridNet grid{std::move(network).value(), {}};
    for (const SourcePoint& src : s.sources) {
      if (const auto node = find_node(grid.network, supplies::to_um(src.rect, p.cell.um_per_unit))) {
        grid.sources.emplace_back(*node, src.series_ohms);
      }
    }
    if (grid.sources.empty()) {
      return diag::make_native(codes::kIrNoSource, "supply " + s.net + " has no source point");
    }
    out.push_back(std::move(grid));
  }
  return out;
}

}  // namespace

diag::Outcome<sim::DutReplacement> write_grids(const std::vector<std::string>& dut_lines, const std::string& cell,
                                               const std::vector<GridNet>& grids, double um_per_unit) {
  auto body = find_body(dut_lines, cell);
  if (!body) {
    return refused("the DUT netlist has no subcircuit " + cell);
  }
  Writer writer(dut_lines, std::move(*body), um_per_unit);
  for (const GridNet& grid : grids) {
    if (diag::Status st = writer.add(grid); !st.ok()) {
      return st.error();
    }
  }
  return writer.finish();
}

diag::Outcome<std::string> prepare_job(cmd::CommandContext& ctx, editor::EditorState& editor, const IrOptions& options,
                                       const std::function<bool()>& waiting) {
  platform::FileSystem& files = ctx.services().files;
  auto prepared = supplies::prepare(options, editor, files);
  if (!prepared.ok()) {
    return prepared.error();
  }
  const session::CellContext& cell = prepared.value().cell;
  auto base = base_job(files, editor, options, cell.name);
  if (!base.ok()) {
    return base.error();
  }
  auto grids = grids_of(prepared.value(), editor, options);
  if (!grids.ok()) {
    return grids.error();
  }
  const sim::DutPostProcessor writer = [&](const std::vector<std::string>& lines, const sim::NetNameMap&) {
    return write_grids(lines, cell.name, grids.value(), cell.um_per_unit);
  };
  auto id = sim::submit_testbench(ctx, editor, base.value().testbench, writer);
  if (!id.ok()) {
    return id.error();
  }
  switch (sim::wait_for_job(ctx, editor.sim, id.value(), waiting)) {
    case sim::JobState::completed:
      return id;
    case sim::JobState::cancelled:
      return diag::make_native(codes::kCmdCancelled, "irdrop: co-simulation job " + id.value() + " was cancelled");
    default:
      return diag::make_native(codes::kCmdFile, "irdrop: co-simulation job " + id.value() + " failed (see sim/" +
                                                    id.value() + "/log.txt)");
  }
}

}  // namespace hefesto::reliability::cosim
