// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The gf180mcu generator's outputs (design D7): the ring of ring.cpp as
// Hefesto's own GDS stream (no KLayout, P-18) and the GDS-backed vendor
// view that `gds write` copies verbatim. The stream goes to the file in
// chunks (append to `<file>.part`, then rename), so a ring at the 50 000 µm
// limit (about 340 MB of vias) is never held whole in memory; nothing is
// left behind when the request is cancelled or a write fails.
// Owner: GF.

#include "hefesto/tapeout/sealring/gf180/gf180.hpp"

#include <algorithm>
#include <chrono>
#include <cstring>
#include <string>

#include "hefesto/gds/stream/encode.hpp"
#include "hefesto/platform/clock.hpp"
#include "hefesto/tapeout/sealring/codes.hpp"
#include "hefesto/tech/technology.hpp"

namespace hefesto::tapeout::sealring::gf180 {

namespace {

constexpr std::size_t kChunk = std::size_t{1} << 20;
constexpr db::Coord kNmPerUnit = 5;  // gf180mcu: magscale 1 10 of a 50 nm lambda

// GDSII record types and data types (GDSII Stream Format 6.0).
constexpr std::uint8_t kHeader = 0x00, kBgnlib = 0x01, kLibname = 0x02, kUnits = 0x03, kEndlib = 0x04;
constexpr std::uint8_t kBgnstr = 0x05, kStrname = 0x06, kEndstr = 0x07, kBoundary = 0x08, kLayer = 0x0d;
constexpr std::uint8_t kDatatype = 0x0e, kXy = 0x10, kEndel = 0x11;
constexpr std::uint8_t kNoData = 0, kInt2 = 2, kInt4 = 3, kReal8 = 5, kAscii = 6;

// 1970-01-01 00:00:00 for the modification and access dates.
constexpr std::array<std::int16_t, 12> kDates = {1970, 1, 1, 0, 0, 0, 1970, 1, 1, 0, 0, 0};

class StreamWriter {
 public:
  StreamWriter(const ByteSink& sink, const CancelToken& cancel) : sink_(sink), cancel_(cancel) {}

  void record(std::uint8_t type, std::uint8_t data_type, std::string_view payload) {
    const std::size_t length = 4 + payload.size();
    put_u16(static_cast<std::uint16_t>(length));
    buffer_.push_back(static_cast<char>(type));
    buffer_.push_back(static_cast<char>(data_type));
    buffer_.append(payload);
    written_ += static_cast<std::int64_t>(length);
    if (buffer_.size() >= kChunk) {
      flush();
    }
  }

  void int2(std::uint8_t type, std::span<const std::int16_t> values) {
    std::string payload;
    for (const std::int16_t v : values) {
      append_be(payload, static_cast<std::uint16_t>(v));
    }
    record(type, kInt2, payload);
  }

  void ascii(std::uint8_t type, std::string_view text) {
    std::string payload{text};
    if (payload.size() % 2 != 0) {
      payload.push_back('\0');
    }
    record(type, kAscii, payload);
  }

  void boundary(GdsLayer layer, std::span<const db::Point> points) {
    if (!status_) {
      return;  // a failed write or a cancel: the rest is not produced
    }
    record(kBoundary, kNoData, {});
    int2(kLayer, std::array<std::int16_t, 1>{layer.layer});
    int2(kDatatype, std::array<std::int16_t, 1>{layer.datatype});
    std::string xy;
    xy.reserve((points.size() + 1) * 8);
    for (std::size_t i = 0; i <= points.size(); ++i) {
      const db::Point& p = points[i % points.size()];
      append_be(xy, static_cast<std::uint32_t>(p.x));
      append_be(xy, static_cast<std::uint32_t>(p.y));
    }
    record(kXy, kInt4, xy);
    record(kEndel, kNoData, {});
  }

  void flush() {
    if (!status_ || buffer_.empty()) {
      return;
    }
    if (cancel_.requested()) {
      status_ = cancelled();
    } else {
      status_ = sink_(buffer_);
    }
    buffer_.clear();
  }

  [[nodiscard]] std::int64_t written() const noexcept { return written_; }
  [[nodiscard]] const diag::Status& status() const noexcept { return status_; }

 private:
  template <typename T>
  static void append_be(std::string& out, T value) {
    for (int shift = (sizeof(T) - 1) * 8; shift >= 0; shift -= 8) {
      out.push_back(static_cast<char>((value >> shift) & 0xffU));
    }
  }

  void put_u16(std::uint16_t value) { append_be(buffer_, value); }

  const ByteSink& sink_;
  const CancelToken& cancel_;
  std::string buffer_;
  std::int64_t written_ = 0;
  diag::Status status_ = diag::Done{};
};

std::string units_payload() {
  std::string payload;
  for (const double value : {0.001, 1e-9}) {
    const auto bytes = gds::encode_real8(value);
    for (const std::byte b : bytes) {
      payload.push_back(static_cast<char>(b));
    }
  }
  return payload;
}

db::Coord micro_to_nm(const Decimal& value) {
  return static_cast<db::Coord>(value.micro / 1000);
}

std::int64_t units(db::Coord nm) {
  return (std::int64_t{nm} + kNmPerUnit - 1) / kNmPerUnit;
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

// The stream to `<gds>.part`, renamed over `gds` once complete.
diag::Outcome<StreamSpan> write_stream(platform::FileSystem& fs, const platform::Path& gds, double width_um,
                                       double height_um, const CancelToken& cancel) {
  platform::Path part = gds;
  part += ".part";
  (void)fs.remove(part);
  const ByteSink sink = [&fs, &part](std::string_view bytes) -> diag::Status {
    if (auto appended = fs.append(part, bytes); !appended) {
      return write_failed(part, appended.error());
    }
    return diag::Done{};
  };
  auto span = write_ring_gds(width_um, height_um, sink, cancel);
  if (span) {
    if (auto renamed = fs.rename(part, gds); !renamed) {
      span = write_failed(gds, renamed.error());
    }
  }
  if (!span) {
    (void)fs.remove(part);
  }
  return span;
}

}  // namespace

diag::Outcome<StreamSpan> write_ring_gds(double width_um, double height_um, const ByteSink& sink,
                                         const CancelToken& cancel) {
  StreamWriter out{sink, cancel};
  out.int2(kHeader, std::array<std::int16_t, 1>{600});
  out.int2(kBgnlib, kDates);
  out.ascii(kLibname, kTop);
  out.record(kUnits, kReal8, units_payload());
  out.int2(kBgnstr, kDates);
  out.ascii(kStrname, kTop);
  StreamSpan span;
  span.start = out.written();
  ring_shapes(width_um, height_um,
              [&out](GdsLayer layer, std::span<const db::Point> points) { out.boundary(layer, points); });
  out.record(kEndstr, kNoData, {});
  span.end = out.written();
  out.record(kEndlib, kNoData, {});
  out.flush();
  if (!out.status()) {
    return out.status().error();
  }
  return span;
}

std::string ring_mag(std::string_view technology, std::int64_t timestamp, db::Coord width_nm, db::Coord height_nm,
                     std::string_view gds_file, const StreamSpan& span) {
  std::string text = "magic\ntech " + std::string{technology} + "\nmagscale 1 10\ntimestamp " +
                     std::to_string(timestamp) + "\n<< properties >>\n";
  text += "string FIXED_BBOX 0 0 " + std::to_string(units(width_nm)) + " " + std::to_string(units(height_nm)) + "\n";
  text += "string GDS_END " + std::to_string(span.end) + "\n";
  text += "string GDS_FILE " + std::string{gds_file} + "\n";
  text += "string GDS_START " + std::to_string(span.start) + "\n";
  text += "<< end >>\n";
  return text;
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
  auto span = write_stream(fs, paths[0], width_nm / 1000.0, height_nm / 1000.0, cancel);
  if (!span) {
    return span.error();
  }
  if (host.progress) {
    host.progress(0.9);
  }
  const std::string mag =
      ring_mag(technology.name(), now_seconds(host), width_nm, height_nm, paths[0].filename().string(), span.value());
  if (auto written = fs.write_atomic(paths[1], mag); !written) {
    return write_failed(paths[1], written.error());
  }
  if (host.progress) {
    host.progress(1.0);
  }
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
