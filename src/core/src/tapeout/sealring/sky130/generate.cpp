// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// sky130 seal ring generation in-process ("Reference generator host
// mechanics"): the stretched templates go to a private session on an
// in-memory file system (no temporary directory), which runs the steps of
// the reference's generate_gds.tcl with the PDK's sky130seal_ring.tech;
// the user's session and technology are never touched. Outputs are checked
// before anything is generated (Q-TAPEOUT-39) and written atomically.
// (open_pdks ref: sky130/custom/scripts/seal_ring_generator/generate_gds.tcl,
// sky130_gen_sealring.py:296-333)
// Owner: SKY.

#include <cstddef>
#include <memory>
#include <string>

#include "hefesto/tapeout/sealring/codes.hpp"
#include "hefesto/tapeout/sealring/sky130/sky130.hpp"
#include "tapeout/sealring/sky130/private_session.hpp"

namespace hefesto::tapeout::sealring::sky130 {

namespace {

const platform::Path kWorkDir{"/sealring"};

// The fractions reported around the generate_gds.tcl steps.
constexpr double kTemplatesRead = 0.1;
constexpr double kStepsStart = 0.2;
constexpr double kStepsEnd = 0.9;

void report(const GenerationHost& host, double fraction) {
  if (host.progress) {
    host.progress(fraction);
  }
}

diag::Status put(platform::FileSystem& fs, const platform::Path& path, std::string_view text) {
  return fs.write_atomic(path, text);
}

// The steps of generate_gds.tcl after `tech load`, each interruptible and
// each reported.
diag::Status run_generate_gds(PrivateSession& session, const GenerationHost& host, const CancelToken& cancel) {
  const std::vector<std::pair<std::string, std::vector<std::string>>> steps = {
      {"drc", {"off"}},
      {"load", {(kWorkDir / std::string{kTop}).string()}},
      {"select", {"top", "cell"}},
      {"expand", {}},
      {"cif", {"*hier", "write", "disable"}},
      {"cif", {"*array", "write", "disable"}},
      {"gds", {"write", (kWorkDir / std::string{kTop}).string()}},
  };
  for (std::size_t i = 0; i < steps.size(); ++i) {
    if (cancel.requested()) {
      return cancelled();
    }
    if (auto ran = session.run(steps[i].first, steps[i].second); !ran) {
      return ran.error();
    }
    report(host, kStepsStart + ((kStepsEnd - kStepsStart) * static_cast<double>(i + 1) /
                                static_cast<double>(steps.size())));
  }
  return diag::Done{};
}

diag::Status write_output(platform::FileSystem& fs, const platform::Path& path, std::string_view data) {
  if (auto written = fs.write_atomic(path, data); !written) {
    return diag::make(codes::kWriteFailed, "cannot write " + path.string() + ": " + written.error().text);
  }
  return diag::Done{};
}

}  // namespace

std::array<platform::Path, 3> output_files(const RingRequest& request) {
  return {request.dir / (std::string{kTop} + ".gds"), request.dir / (std::string{kTop} + ".mag"),
          request.dir / (std::string{kCornerAbstract} + ".mag")};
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

diag::Outcome<std::string> generate_gds(const StretchedCells& cells, const Templates& templates,
                                        GenerationHost& host, const CancelToken& cancel) {
  platform::MemoryFileSystem files;
  (void)files.create_directories(kWorkDir);
  for (const auto& [name, text] : cells.cells) {
    (void)put(files, kWorkDir / (name + ".mag"), text);
  }
  (void)put(files, kWorkDir / (std::string{kTop} + ".mag"), cells.top);
  const platform::Path tech_file = kWorkDir / std::string{kTechFile};
  (void)put(files, tech_file, templates.tech);
  auto session = std::make_unique<PrivateSession>(host, files, "seal ring GDS generation");
  if (auto loaded = session->load_technology(tech_file); !loaded) {
    return loaded.error();
  }
  if (auto ran = run_generate_gds(*session, host, cancel); !ran) {
    return ran.error();
  }
  auto gds = files.read(kWorkDir / (std::string{kTop} + ".gds"));
  if (!gds) {
    return diag::make(codes::kWriteFailed, "seal ring GDS generation wrote no " + std::string{kTop} + ".gds");
  }
  return std::move(gds).value();
}

diag::Outcome<GeneratedRing> generate_sky130(const RingRequest& request, const PdkPaths& pdk, GenerationHost& host,
                                             const CancelToken& cancel) {
  platform::FileSystem& fs = host.services.files;
  if (auto clear = check_outputs(fs, request); !clear) {
    return clear.error();
  }
  auto templates = read_templates(fs, pdk);
  if (!templates) {
    return templates.error();
  }
  report(host, kTemplatesRead);
  const Sky130Dims dims = sky130_dims(request.width.to_double(), request.height.to_double(), request.outer);
  const StretchedCells cells = stretch(templates.value(), dims, abstract_tech(pdk.variant, host.magic_compat));
  report(host, kStepsStart);
  auto gds = generate_gds(cells, templates.value(), host, cancel);
  if (!gds) {
    return gds.error();
  }
  if (cancel.requested()) {
    return cancelled();  // an interrupt writes nothing
  }
  const auto paths = output_files(request);
  if (!request.dir.empty() && !fs.exists(request.dir)) {
    if (auto made = fs.create_directories(request.dir); !made) {
      return diag::make(codes::kWriteFailed, "cannot write " + request.dir.string() + ": " + made.error().text);
    }
  }
  for (const auto& [path, data] : {std::pair{paths[0], std::string_view{gds.value()}},
                                   std::pair{paths[1], std::string_view{cells.abstract_top}},
                                   std::pair{paths[2], std::string_view{cells.corner_abstract}}}) {
    if (auto written = write_output(fs, path, data); !written) {
      return written.error();
    }
  }
  report(host, 1.0);
  GeneratedRing ring{std::string{kTop}, {paths.begin(), paths.end()}, {}};
  const std::vector<Recipe> recipes = recipes_for_name(request.recipe);
  if (!recipes.empty()) {
    auto geometry = preview(recipes.front(), request, CancelToken{});
    if (geometry) {
      ring.geometry = geometry.value();
    }
  }
  return ring;
}

}  // namespace hefesto::tapeout::sealring::sky130
