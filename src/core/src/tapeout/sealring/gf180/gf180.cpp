// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The gf180mcu generator's outputs (design D7, Q-TAPEOUT-301): the ring of
// ring.cpp as Hefesto's own GDS stream (recipe/gds_stream, no KLayout,
// P-18) and the GDS-backed vendor view that `gds write` copies verbatim.
// Owner: GF.

#include "hefesto/tapeout/sealring/gf180/gf180.hpp"

#include <chrono>
#include <string>

#include "hefesto/platform/clock.hpp"
#include "hefesto/tapeout/sealring/codes.hpp"
#include "hefesto/tech/technology.hpp"

namespace hefesto::tapeout::sealring::gf180 {

namespace {

constexpr db::Coord kNmPerUnit = 5;  // gf180mcu: magscale 1 10 of a 50 nm lambda

db::Coord micro_to_nm(const Decimal& value) {
  return static_cast<db::Coord>(value.micro / 1000);
}

db::Coord units(db::Coord nm) {
  return (nm + kNmPerUnit - 1) / kNmPerUnit;
}

// The vendor view's timestamp: the generation time, as Magic stamps a cell
// it writes (a zero timestamp makes `load` ask for the cell to be saved).
std::int64_t now_seconds(sky130::GenerationHost& host) {
  return std::chrono::duration_cast<std::chrono::seconds>(host.services.clock.wall_now().time_since_epoch()).count();
}

diag::Diagnostic write_failed(const platform::Path& path, const diag::Diagnostic& why) {
  return diag::make(codes::kWriteFailed, "cannot write " + path.string() + ": " + why.text);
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

diag::Status ensure_dir(platform::FileSystem& fs, const platform::Path& dir) {
  if (dir.empty() || fs.exists(dir)) {
    return diag::Done{};
  }
  if (auto made = fs.create_directories(dir); !made) {
    return write_failed(dir, made.error());
  }
  return diag::Done{};
}

void report(const sky130::GenerationHost& host, double fraction) {
  if (host.progress) {
    host.progress(fraction);
  }
}

}  // namespace

diag::Outcome<StreamSpan> write_ring_gds(double width_um, double height_um, const ByteSink& sink,
                                         const CancelToken& cancel) {
  return write_gds_stream(
      kTop, [width_um, height_um](const ShapeSink& shapes) { ring_shapes(width_um, height_um, shapes); }, {}, sink,
      cancel);
}

std::string ring_mag(std::string_view technology, std::int64_t timestamp, db::Coord width_nm, db::Coord height_nm,
                     std::string_view gds_file, const StreamSpan& span) {
  return vendor_mag(technology, "1 10", timestamp, db::Rect{0, 0, units(width_nm), units(height_nm)}, gds_file,
                    span);
}

std::array<platform::Path, 2> output_files(const RingRequest& request) {
  return {request.dir / (std::string{kTop} + ".gds"), request.dir / (std::string{kTop} + ".mag")};
}

std::array<db::Coord, 2> die_nm(const RingRequest& request, db::Coord ring_per_side_nm) {
  const db::Coord extra = request.outer ? 0 : 2 * ring_per_side_nm;
  return {micro_to_nm(request.width) + extra, micro_to_nm(request.height) + extra};
}

diag::Outcome<GeneratedRing> generate_gf180(const RingRequest& request, const tech::Technology& technology,
                                            sky130::GenerationHost& host, const CancelToken& cancel) {
  platform::FileSystem& fs = host.services.files;
  if (auto clear = check_outputs(fs, request); !clear) {
    return clear.error();
  }
  const std::vector<Recipe> recipes = recipes_for_name(request.recipe);
  const db::Coord band = recipes.empty() ? 0 : recipes.front().ring_per_side_nm;
  const auto [width_nm, height_nm] = die_nm(request, band);
  if (auto made = ensure_dir(fs, request.dir); !made) {
    return made.error();
  }
  const auto paths = output_files(request);
  // The die as the script's float arguments: nm / 1000 is exact for the
  // integer micrometres LibreLane passes and correctly rounded otherwise.
  const double w = width_nm / 1000.0;
  const double h = height_nm / 1000.0;
  auto span = write_gds_file(
      fs, paths[0], kTop, [w, h](const ShapeSink& shapes) { ring_shapes(w, h, shapes); }, {}, cancel);
  if (!span) {
    return span.error();
  }
  report(host, 0.9);
  const std::string mag =
      ring_mag(technology.name(), now_seconds(host), width_nm, height_nm, paths[0].filename().string(), span.value());
  if (auto written = fs.write_atomic(paths[1], mag); !written) {
    return write_failed(paths[1], written.error());
  }
  report(host, 1.0);
  GeneratedRing ring{std::string{kTop}, {paths.begin(), paths.end()}, {}};
  RingRequest die = request;
  die.outer = true;
  die.width = Decimal::nanometers(width_nm);
  die.height = Decimal::nanometers(height_nm);
  if (!recipes.empty()) {
    if (auto geometry = preview(recipes.front(), die, CancelToken{}); geometry) {
      ring.geometry = geometry.value();
    }
  }
  return ring;
}

}  // namespace hefesto::tapeout::sealring::gf180
