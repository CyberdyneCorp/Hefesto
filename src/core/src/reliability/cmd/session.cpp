// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// What IR and EM runs take from a session (design D6, D8, D11).
//
// Owner: IR (shared with EM).

#include "reliability/cmd/session.hpp"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdint>
#include <map>
#include <set>
#include <string>
#include <utility>

#include <nlohmann/json.hpp>

#include "hefesto/cell/search_path.hpp"
#include "hefesto/db/cell.hpp"
#include "hefesto/editor/editor_state.hpp"
#include "hefesto/extract/tech/style.hpp"
#include "hefesto/reliability/codes.hpp"
#include "hefesto/reliability/session.hpp"
#include "hefesto/reliability/store/format.hpp"
#include "hefesto/sim/result/result_store.hpp"
#include "hefesto/tech/technology.hpp"

namespace hefesto::reliability::session {

namespace {

diag::Diagnostic net_error(const std::string& text) {
  return diag::make_native(codes::kNetBuild, text);
}

diag::Diagnostic file_error(const std::string& text) {
  return diag::make_native(codes::kCmdFile, text);
}

/// ExtFileOpen for reading: `extract path`, the cell's folder, the name.
std::optional<std::string> load_ext(editor::EditorState& editor, platform::FileSystem& files, std::string_view cell) {
  std::vector<platform::Path> candidates;
  const std::string file = std::string{cell} + ".ext";
  if (editor.extract.options.path && *editor.extract.options.path != ".") {
    candidates.emplace_back(*editor.extract.options.path + "/" + file);
  }
  if (const db::CellDef* def = editor.cells.find(cell); def != nullptr && !def->file_path().empty()) {
    candidates.push_back(def->file_path().parent_path() / file);
  }
  candidates.emplace_back(file);
  for (const platform::Path& path : candidates) {
    auto text = files.read(path);
    if (text.ok()) {
      return std::move(text).value();
    }
  }
  return std::nullopt;
}

bool mos_class(extract::DeviceClass c) {
  return c == extract::DeviceClass::fet || c == extract::DeviceClass::mosfet || c == extract::DeviceClass::asymmetric;
}

char letter_of(const extresist::InputDevice& d) {
  if (!d.style_class) {
    return d.device_class == "fet" ? 'M' : 'X';
  }
  switch (*d.style_class) {
    case extract::DeviceClass::devres:
      return 'R';
    case extract::DeviceClass::devcap:
    case extract::DeviceClass::devcaprev:
      return 'C';
    case extract::DeviceClass::diode:
    case extract::DeviceClass::pdiode:
    case extract::DeviceClass::ndiode:
      return 'D';
    default:
      return mos_class(*d.style_class) ? 'M' : 'X';
  }
}

extresist::DeviceAnnotations annotations(const CellContext& cell, std::size_t net) {
  extresist::DeviceAnnotations out;
  for (const extresist::NodeDevice& on : cell.input.nodes[net].devices) {
    const extresist::InputDevice& d = cell.input.devices[on.device];
    extresist::NetDevice nd;
    nd.name = cell.device_names[on.device];
    nd.model = d.model;
    nd.location = d.location;
    nd.type = d.tile_type.value_or(tech::kSpace);
    nd.width = letter_of(d) == 'M' ? d.width : 0;
    for (const auto& term : {d.gate, d.source, d.drain, d.subs}) {
      if (term) {
        nd.terminals.push_back(*term);
      }
    }
    out.devices.push_back(std::move(nd));
  }
  return out;
}

/// The load points' terminal names by the `.ext` record (R4): the network
/// names S/D terminals in layout order, but the netlister writes a device's
/// source and drain in the record's order, and the device-current map's
/// signs are the netlist's. A device with one terminal on the net gets the
/// name of that terminal; with both on the net the layout order stays.
void name_terminals(const CellContext& cell, std::size_t net, AnalysisNetwork& network) {
  std::map<std::string_view, std::vector<LoadPoint*>> points;
  for (LoadPoint& load : network.loads) {
    points[load.device].push_back(&load);
  }
  for (const extresist::NodeDevice& on : cell.input.nodes[net].devices) {
    const auto it = points.find(cell.device_names[on.device]);
    const extresist::InputDevice& d = cell.input.devices[on.device];
    const bool source = d.source == net;
    if (it != points.end() && it->second.size() == 1 && source != (d.drain == net)) {
      it->second.front()->terminals = {source ? "s" : "d"};
    }
  }
}

std::optional<NetStart> start_of(const extresist::InputNode& node, const std::vector<SourcePoint>& sources,
                                 std::string_view net) {
  if (node.location && node.tile_type && *node.tile_type != tech::kSpace) {
    return NetStart{std::string{net}, *node.location, *node.tile_type};
  }
  for (const SourcePoint& s : sources) {
    if (s.type != tech::kSpace) {
      return NetStart{std::string{net}, db::Point{(s.rect.x0 + s.rect.x1) / 2, (s.rect.y0 + s.rect.y1) / 2}, s.type};
    }
  }
  return std::nullopt;
}

bool completed(platform::FileSystem& files, const platform::Path& folder) {
  auto text = files.read_at_most(folder / "job.json", std::size_t{1} << 20);
  if (!text.ok()) {
    return false;
  }
  const auto doc = nlohmann::json::parse(text.value(), nullptr, false);
  return doc.is_object() && doc.value("state", std::string{}) == "completed";
}

const sim::Plot* pick_plot(const std::vector<sim::Plot>& plots) {
  const sim::Plot* pick = plots.empty() ? nullptr : &plots.front();
  for (const sim::Plot& p : plots) {
    if (p.name.rfind("tran", 0) == 0) {
      pick = &p;
    }
  }
  return pick;
}

void collect(const db::CellDef& def, std::set<const db::CellDef*>& seen) {
  if (!seen.insert(&def).second) {
    return;
  }
  for (const auto& use : def.uses()) {
    if (use && use->def != nullptr) {
      collect(*use->def, seen);
    }
  }
}

std::string lower(std::string text) {
  std::transform(text.begin(), text.end(), text.begin(),
                 [](unsigned char ch) { return static_cast<char>(std::tolower(ch)); });
  return text;
}

/// The digest part of a cache key: the hierarchy state and the source
/// points (they become nodes of the network).
std::string cache_digest(const CellContext& cell, const std::vector<SourcePoint>& sources) {
  std::string text = cell.state_digest;
  for (const SourcePoint& s : sources) {
    text += "\n" + s.name + " " + std::to_string(s.rect.x0) + " " + std::to_string(s.rect.y0) + " " +
            std::to_string(s.rect.x1) + " " + std::to_string(s.rect.y1) + " " + std::to_string(s.type);
  }
  return sha256_hex(text);
}

}  // namespace

double microns_per_unit(const editor::EditorState& editor) {
  std::int64_t scale = editor.grid.lambda;
  std::int64_t expander = editor.grid.internal;
  if (const auto& cif = editor.technology->cif_output_grid()) {
    scale *= cif->scale_factor;
    expander *= cif->expander;
  }
  return expander == 0 ? 1.0 : static_cast<double>(scale) / static_cast<double>(expander) / 100.0;
}

std::vector<std::string> device_names(const extresist::InputModel& input) {
  std::vector<std::string> out;
  int mos = 1000;
  int sub = 0;
  int res = 0;
  int cap = 0;
  int dio = 0;
  for (const extresist::InputDevice& d : input.devices) {
    switch (letter_of(d)) {
      case 'M':
        out.push_back("M" + std::to_string(mos++));
        break;
      case 'R':
        out.push_back("R" + std::to_string(res++));
        break;
      case 'C':
        out.push_back("C" + std::to_string(cap++));
        break;
      case 'D':
        out.push_back("D" + std::to_string(dio++));
        break;
      default:
        out.push_back("X" + std::to_string(sub++));
        break;
    }
  }
  return out;
}

diag::Outcome<CellContext> open_cell(editor::EditorState& editor, platform::FileSystem& files, std::string_view name) {
  CellContext out;
  out.def = name.empty() ? editor.edit_cell : editor.cells.find(name);
  if (out.def == nullptr) {
    return net_error(name.empty() ? "there is no edit cell" : "cell " + std::string{name} + " is not loaded");
  }
  out.name = out.def->name();
  if (editor.technology == nullptr || editor.extract.current == nullptr) {
    return net_error("no technology or extract style is loaded");
  }
  extresist::InputOptions in;
  in.tech = editor.technology.get();
  in.style = editor.extract.current.get();
  std::string state;
  in.load = [&](std::string_view cell) {
    auto text = load_ext(editor, files, cell);
    state += std::string{cell} + ".ext " + (text ? sha256_hex(*text) : std::string{"-"}) + "\n";
    return text;
  };
  auto input = extresist::read_input(out.name, in);
  if (!input.ok()) {
    return net_error("cell " + out.name + " has no .ext file; extract it first (" + input.error().text + ")");
  }
  out.input = std::move(input).value();
  out.device_names = device_names(out.input);
  out.um_per_unit = microns_per_unit(editor);
  const HierarchyState hierarchy = hierarchy_state(*out.def, editor, files);
  for (const auto& [cell_name, sha] : hierarchy.cells) {
    state += cell_name + " " + sha + "\n";
  }
  out.state_digest = sha256_hex(state);
  out.unsaved = hierarchy.unsaved;
  return out;
}

diag::Outcome<AnalysisNetwork> net_network(const CellContext& cell, editor::EditorState& editor, std::string_view net,
                                           const std::vector<SourcePoint>& sources, const Limits& limits,
                                           CancelToken cancel) {
  const std::optional<std::size_t> index = cell.input.find(net);
  if (!index) {
    return net_error("net " + std::string{net} + " is not in the .ext file of " + cell.name);
  }
  const auto start = start_of(cell.input.nodes[*index], sources, net);
  if (!start) {
    return net_error("net " + std::string{net} + " has no location to start from");
  }
  BuildOptions o;
  o.technology = editor.technology.get();
  o.style = editor.extract.current.get();
  o.cif = editor.mask.output_styles.current_style();
  o.um_per_unit = cell.um_per_unit;
  o.devices = annotations(cell, *index);
  for (const SourcePoint& s : sources) {
    o.source_ports.push_back(BlackBoxPort{s.name, s.rect, s.type});
  }
  o.limits = limits;
  o.cancel = cancel;
  o.net_cap_f = cell.input.nodes[*index].cap * 1e-18;  // the `.ext` file's attofarads
  const auto build = [&] {
    auto built = build_network(*cell.def, *start, o);
    if (built.ok()) {
      name_terminals(cell, *index, built.value());
    }
    return built;
  };
  NetworkCache& cache = *editor.reliability.networks;
  if (cell.unsaved) {
    cache.invalidate_cell(cell.name);
    return build();
  }
  const NetworkKey key{cell.name, std::string{net}, cache_digest(cell, sources), extract_style(editor)};
  if (auto hit = cache.find(key)) {
    return AnalysisNetwork{*hit};
  }
  auto built = build();
  if (built.ok()) {
    cache.put(key, std::make_shared<const AnalysisNetwork>(built.value()));
  }
  return built;
}

diag::Outcome<JobData> read_job(platform::FileSystem& files, const platform::Path& project, std::string_view id) {
  const platform::Path root = project / "sim";
  std::string job{id};
  if (job.empty()) {
    auto entries = files.list(root);
    if (entries.ok()) {
      for (auto it = entries.value().rbegin(); it != entries.value().rend() && job.empty(); ++it) {
        job = completed(files, *it) ? it->filename().string() : std::string{};
      }
    }
    if (job.empty()) {
      return file_error("there is no completed simulation job under " + root.generic_string());
    }
  }
  const platform::Path raw = root / job / "result.raw";
  auto bytes = files.read(raw);
  if (!bytes.ok()) {
    return file_error("job " + job + ": cannot read " + raw.generic_string());
  }
  sim::ResultStore store{&files, root};
  auto plots = store.read_raw_plots(raw);
  const sim::Plot* plot = plots.ok() ? pick_plot(plots.value()) : nullptr;
  if (plot == nullptr) {
    return file_error("job " + job + ": " + raw.generic_string() + " has no plot");
  }
  return JobData{job, plot->vectors, sha256_hex(bytes.value())};
}

const sim::Vector* find_dut_vector(const std::vector<sim::Vector>& vectors, const std::string& node) {
  const std::string a = lower("xdut." + node);
  const std::string b = "v(" + a + ")";
  for (const sim::Vector& v : vectors) {
    const std::string name = lower(v.name);
    if (name == a || name == b) {
      return &v;
    }
  }
  return nullptr;
}

const std::vector<double>* time_vector(const std::vector<sim::Vector>& vectors) {
  for (const sim::Vector& v : vectors) {
    if (lower(v.name) == "time") {
      return &v.real;
    }
  }
  return nullptr;
}

std::optional<std::vector<Waveform>> cosim_node_volts(const AnalysisNetwork& network, const JobData& job) {
  std::vector<std::size_t> order(network.nodes.size());
  for (std::size_t k = 0; k < order.size(); ++k) {
    order[k] = k;
  }
  std::sort(order.begin(), order.end(),
            [&](std::size_t a, std::size_t b) { return network.nodes[a].name < network.nodes[b].name; });
  const std::vector<double>* t = time_vector(job.vectors);
  std::vector<Waveform> out(network.nodes.size());
  for (std::size_t k = 0; k < order.size(); ++k) {
    const sim::Vector* v = find_dut_vector(job.vectors, network.net + ".g" + std::to_string(k));
    if (v == nullptr) {
      return std::nullopt;
    }
    Waveform& w = out[order[k]];
    w.i = v->real;
    if (t != nullptr && t->size() == w.i.size() && w.i.size() > 1) {
      w.t = *t;  // else a constant waveform (an operating point)
    }
  }
  return out;
}

diag::Outcome<SetupData> read_setup(platform::FileSystem& files, const platform::Path& project, std::string_view cell,
                                    const Limits& limits) {
  const platform::Path path = project / setup_path(cell);
  if (!files.exists(path)) {
    return SetupData{};
  }
  auto text = files.read_at_most(path, limits.setup_file_bytes + 1);
  if (!text.ok()) {
    return file_error("cannot read " + path.generic_string());
  }
  auto setup = parse_setup(text.value(), limits);
  if (!setup.ok()) {
    return setup.error();
  }
  return SetupData{std::move(setup).value(), sha256_hex(text.value())};
}

diag::Outcome<DeviceCurrentMap> device_map(platform::FileSystem& files, const platform::Path& project,
                                           std::string_view pdk, const Limits& limits) {
  const platform::Path path = project / "reliability" / "device-currents.json";
  if (!files.exists(path)) {
    const auto bundled = bundled_device_map(pdk);
    return bundled ? parse_device_current_map(*bundled, limits) : diag::Outcome<DeviceCurrentMap>{DeviceCurrentMap{}};
  }
  auto text = files.read_at_most(path, limits.device_map_bytes + 1);
  if (!text.ok()) {
    return file_error("cannot read " + path.generic_string());
  }
  return parse_device_current_map(text.value(), limits);
}

std::optional<platform::Path> saved_file(const db::CellDef& def, const editor::EditorState& editor,
                                         platform::FileSystem& files) {
  diag::NullSink quiet;
  cell::LookupContext lookup{files, editor.search_paths, editor.path_variables, quiet};
  const auto found = cell::find_cell_file(lookup, def.name(), def.file_path().generic_string(), false);
  return found ? std::optional{found->path} : std::nullopt;
}

std::string file_digest(const platform::Path& path, platform::FileSystem& files) {
  if (path.empty()) {
    return {};
  }
  auto text = files.read(path);
  return text.ok() ? sha256_hex(text.value()) : std::string{};
}

std::vector<const db::CellDef*> hierarchy(const db::CellDef& top) {
  std::set<const db::CellDef*> seen;
  collect(top, seen);
  return {seen.begin(), seen.end()};
}

HierarchyState hierarchy_state(const db::CellDef& top, const editor::EditorState& editor, platform::FileSystem& files) {
  HierarchyState out;
  for (const db::CellDef* def : hierarchy(top)) {
    out.cells.emplace_back(def->name(), file_digest(saved_file(*def, editor, files).value_or(platform::Path{}), files));
    out.unsaved = out.unsaved || def->flags().modified;
  }
  std::sort(out.cells.begin(), out.cells.end());
  return out;
}

std::string extract_style(const editor::EditorState& editor) {
  return editor.extract.current == nullptr ? std::string{} : editor.extract.current->name;
}

std::vector<SupplyRequest> setup_requests(const SetupFile& setup, const editor::EditorState& editor,
                                          double um_per_unit) {
  std::vector<SupplyRequest> out;
  const double scale = um_per_unit > 0.0 ? um_per_unit : 1.0;
  for (const SetupSupply& s : setup.supplies) {
    SupplyRequest r;
    r.net = s.net;
    r.volts = s.volts;
    r.budget_v = s.budget_v;
    if (s.polarity) {
      r.polarity = *s.polarity == "power" ? Polarity::power : Polarity::ground;
    }
    for (const SetupSource& src : s.sources) {
      const auto type = editor.technology->find_type(src.layer);
      const auto x = static_cast<std::int32_t>(std::llround(src.x_um / scale));
      const auto y = static_cast<std::int32_t>(std::llround(src.y_um / scale));
      r.sources.push_back(SourcePoint{format_f4(src.x_um) + "," + format_f4(src.y_um), db::Rect{x, y, x, y},
                                      type.ok() ? *type.id : tech::kSpace, src.series_ohms});
    }
    out.push_back(std::move(r));
  }
  return out;
}

}  // namespace hefesto::reliability::session
