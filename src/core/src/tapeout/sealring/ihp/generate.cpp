// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// IHP seal ring generation in-process ("IHP seal ring cells", "IHP seal
// ring assembly", "Reference generator host mechanics"): a private session
// on an in-memory file system loads the PDK's ihp-sg13g2 technology as
// generate_seal.py's Magic does (magicrc: `scalegrid 1 2`, `tech load`),
// paints the native cells with the scripts' own steps, assembles
// sealring_complete with generate_seal.tcl's commands and saves every cell
// with `writeall force`; the saved files are then written atomically to the
// request's folder. Outputs are checked before anything runs (Q-TAPEOUT-39).
// (IHP ref: ihp-sg13g2/libs.tech/magic/generate_seal.py:104-196,
// ihp-sg13g2/libs.tech/magic/ihp-sg13g2.magicrc)
// Owner: IHP.

#include <memory>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

#include "hefesto/tapeout/sealring/codes.hpp"
#include "hefesto/tapeout/sealring/ihp/ihp.hpp"
#include "hefesto/tapeout/sealring/recipe/limits.hpp"
#include "tapeout/sealring/sky130/private_session.hpp"

namespace hefesto::tapeout::sealring::ihp {

namespace {

using sky130::PrivateSession;

const platform::Path kTechDir{"/tech"};

using Step = std::pair<std::string, std::vector<std::string>>;

void report(const GenerationHost& host, double fraction) {
  if (host.progress) {
    host.progress(fraction);
  }
}

std::string num(std::int64_t v) {
  return std::to_string(v);
}

std::vector<std::string> rect_args(const db::Rect& r) {
  return {"values", num(r.x0), num(r.y0), num(r.x1), num(r.y1)};
}

// The `include <name>` lines of a technology file, in order.
std::vector<std::string> includes(const std::string& text) {
  std::vector<std::string> names;
  std::istringstream lines{text};
  std::string word;
  std::string line;
  while (std::getline(lines, line)) {
    std::istringstream words{line};
    if (words >> word && word == "include" && words >> word) {
      names.push_back(word);
    }
  }
  return names;
}

// Copies `<variant>.tech` and the files it includes into `memory`, through
// the caps of design D13 (TAPEOUT-SEALRING-010 names a missing file).
diag::Outcome<platform::Path> stage_technology(platform::FileSystem& fs, const PdkPaths& pdk,
                                               platform::MemoryFileSystem& memory) {
  limits::FileBudget budget;
  const std::string file = pdk.variant + ".tech";
  auto text = limits::read_capped(fs, pdk.magic_dir / file, budget);
  if (!text) {
    return text.error();
  }
  (void)memory.create_directories(kTechDir);
  for (const std::string& name : includes(text.value())) {
    const std::string included = name.ends_with(".tech") ? name : name + ".tech";
    auto part = limits::read_capped(fs, pdk.magic_dir / included, budget);
    if (!part) {
      return part.error();
    }
    (void)memory.write_atomic(kTechDir / included, part.value());
  }
  (void)memory.write_atomic(kTechDir / file, text.value());
  return kTechDir / file;
}

void append_cell(std::vector<Step>& steps, const CellSpec& cell) {
  steps.push_back({"load", {cell.name, "-silent"}});
  for (const PaintedRect& p : cell.paint) {
    steps.push_back({"box", rect_args(p.rect)});
    steps.push_back({"paint", {p.layer}});
  }
  const db::Rect& b = cell.fixed_bbox;
  steps.push_back({"property", {"FIXED_BBOX", num(b.x0), num(b.y0), num(b.x1), num(b.y1)}});
}

void append_instances(std::vector<Step>& steps, const Assembly& a) {
  steps.push_back({"cellname", {"create", std::string{kTop}}});
  steps.push_back({"load", {std::string{kTop}}});
  steps.push_back({"box", {"values", "0", "0", "0", "0"}});
  for (const Placement& p : a.instances) {
    steps.push_back({"box", {"position", num(p.x), num(p.y)}});
    std::vector<std::string> getcell{p.cell};
    if (p.rotation != 0) {
      getcell.push_back(num(p.rotation));
    }
    steps.push_back({"getcell", std::move(getcell)});
    steps.push_back({"identify", {p.instance}});
  }
}

// generate_seal.tcl's command sequence for an assembly.
std::vector<Step> script_steps(const Assembly& a, const CellSpec& corner) {
  std::vector<Step> steps = {{"drc", {"off"}}, {"tech", {"unlock", "*"}}, {"units", {"internal"}}};
  append_cell(steps, corner);
  for (const CellSpec& side : a.sides) {
    append_cell(steps, side);
  }
  append_instances(steps, a);
  for (const CellSpec& side : a.sides) {
    steps.push_back({"writeall", {"force", side.name}});
  }
  steps.push_back({"writeall", {"force", std::string{kCorner}}});
  steps.push_back({"writeall", {"force", std::string{kTop}}});
  return steps;
}

std::vector<std::string> cell_names(const Assembly& a) {
  std::vector<std::string> names;
  for (const CellSpec& side : a.sides) {
    names.push_back(side.name);
  }
  names.emplace_back(kCorner);
  names.emplace_back(kTop);
  return names;
}

diag::Status check_outputs(platform::FileSystem& fs, const RingRequest& request) {
  if (request.force) {
    return diag::Done{};
  }
  for (const platform::Path& path : output_files(request)) {
    if (fs.exists(path)) {
      return diag::make(codes::kOutputExists, path.string() + " already exists; use -force to replace it");
    }
  }
  return diag::Done{};
}

diag::Status check_scripts(platform::FileSystem& fs, const PdkPaths& pdk, const script::Interpreter* interpreter) {
  if (native_matches(fs, pdk)) {
    return diag::Done{};
  }
  if (interpreter == nullptr) {
    return diag::make(codes::kIhpScripts,
                      "the IHP seal ring scripts in " + pdk.magic_dir.string() +
                          " are missing or differ from the checked digests, and they may not be run here");
  }
  return not_implemented("the IHP seal ring Tcl fallback (Q-TAPEOUT-36)");
}

// Runs the steps in a private session; the saved .mag texts by cell name.
diag::Outcome<std::vector<std::pair<std::string, std::string>>> run_session(const Assembly& a, const PdkPaths& pdk,
                                                                            GenerationHost& host,
                                                                            const CancelToken& cancel) {
  platform::MemoryFileSystem memory;
  auto tech_file = stage_technology(host.services.files, pdk, memory);
  if (!tech_file) {
    return tech_file.error();
  }
  auto corner = ihp_corner_cell();
  if (!corner) {
    return corner.error();
  }
  auto session = std::make_unique<PrivateSession>(host, memory, "IHP seal ring generation");
  if (auto scaled = session->run("scalegrid", {"1", "2"}); !scaled) {
    return scaled.error();
  }
  if (auto loaded = session->load_technology(tech_file.value()); !loaded) {
    return loaded.error();
  }
  const std::vector<Step> steps = script_steps(a, corner.value());
  for (std::size_t i = 0; i < steps.size(); ++i) {
    if (cancel.requested()) {
      return cancelled();
    }
    if (auto ran = session->run(steps[i].first, steps[i].second); !ran) {
      return ran.error();
    }
    report(host, 0.1 + (0.8 * static_cast<double>(i + 1) / static_cast<double>(steps.size())));
  }
  std::vector<std::pair<std::string, std::string>> saved;
  for (const std::string& name : cell_names(a)) {
    auto text = memory.read(name + ".mag");
    if (!text) {
      return diag::make(codes::kWriteFailed, "IHP seal ring generation saved no " + name + ".mag");
    }
    saved.emplace_back(name, std::move(text).value());
  }
  return saved;
}

diag::Status write_all(platform::FileSystem& fs, const RingRequest& request,
                       const std::vector<std::pair<std::string, std::string>>& saved) {
  if (!request.dir.empty() && !fs.exists(request.dir)) {
    if (auto made = fs.create_directories(request.dir); !made) {
      return diag::make(codes::kWriteFailed, "cannot write " + request.dir.string() + ": " + made.error().text);
    }
  }
  for (const auto& [name, text] : saved) {
    const platform::Path path = request.dir / (name + ".mag");
    if (auto written = fs.write_atomic(path, text); !written) {
      return diag::make(codes::kWriteFailed, "cannot write " + path.string() + ": " + written.error().text);
    }
  }
  return diag::Done{};
}

}  // namespace

std::vector<platform::Path> output_files(const RingRequest& request) {
  auto a = assemble(request);
  std::vector<platform::Path> files;
  if (!a) {
    return files;
  }
  for (const std::string& name : cell_names(a.value())) {
    files.push_back(request.dir / (name + ".mag"));
  }
  return files;
}

diag::Outcome<GeneratedRing> generate_ihp(const RingRequest& request, const PdkPaths& pdk, GenerationHost& host,
                                          script::Interpreter* interpreter, const CancelToken& cancel) {
  platform::FileSystem& fs = host.services.files;
  if (auto clear = check_outputs(fs, request); !clear) {
    return clear.error();
  }
  if (auto scripts = check_scripts(fs, pdk, interpreter); !scripts) {
    return scripts.error();
  }
  auto a = assemble(request);
  if (!a) {
    return a.error();
  }
  report(host, 0.05);
  auto saved = run_session(a.value(), pdk, host, cancel);
  if (!saved) {
    return saved.error();
  }
  if (cancel.requested()) {
    return cancelled();  // an interrupt writes nothing
  }
  if (auto written = write_all(fs, request, saved.value()); !written) {
    return written.error();
  }
  report(host, 1.0);
  GeneratedRing ring{std::string{kTop}, output_files(request), {}};
  const std::vector<Recipe> recipes = recipes_for_name(request.recipe);
  if (!recipes.empty()) {
    if (auto geometry = preview(recipes.front(), request, CancelToken{}); geometry) {
      ring.geometry = geometry.value();
    }
  }
  return ring;
}

}  // namespace hefesto::tapeout::sealring::ihp
