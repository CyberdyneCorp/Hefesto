// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Hefesto's GDS stream of a ring and its vendor view (see gds_stream.hpp).
// Records per GDSII Stream Format 6.0; the stream goes to the file in
// chunks (append to `<file>.part`, then rename), and nothing is left
// behind when the request is cancelled or a write fails.
// Owner: RECIPE.

#include "hefesto/tapeout/sealring/recipe/gds_stream.hpp"

#include <array>
#include <string>

#include "hefesto/gds/stream/encode.hpp"
#include "hefesto/tapeout/sealring/codes.hpp"

namespace hefesto::tapeout::sealring {

namespace {

constexpr std::size_t kChunk = std::size_t{1} << 20;
constexpr std::size_t kMaxRecord = 65534;  // the 16-bit length field, even

// GDSII record types and data types.
constexpr std::uint8_t kHeader = 0x00, kBgnlib = 0x01, kLibname = 0x02, kUnits = 0x03, kEndlib = 0x04;
constexpr std::uint8_t kBgnstr = 0x05, kStrname = 0x06, kEndstr = 0x07, kBoundary = 0x08, kText = 0x0c;
constexpr std::uint8_t kLayer = 0x0d, kDatatype = 0x0e, kXy = 0x10, kEndel = 0x11, kTexttype = 0x16;
constexpr std::uint8_t kString = 0x19;
constexpr std::uint8_t kNoData = 0, kInt2 = 2, kInt4 = 3, kReal8 = 5, kAscii = 6;

// 1970-01-01 00:00:00 for the modification and access dates.
constexpr std::array<std::int16_t, 12> kDates = {1970, 1, 1, 0, 0, 0, 1970, 1, 1, 0, 0, 0};

class StreamWriter {
 public:
  StreamWriter(const ByteSink& sink, const CancelToken& cancel) : sink_(sink), cancel_(cancel) {}

  void record(std::uint8_t type, std::uint8_t data_type, std::string_view payload) {
    if (!status_) {
      return;  // a failed write, a cancel or a record too long: nothing more
    }
    const std::size_t length = 4 + payload.size();
    if (length > kMaxRecord) {
      // The length field is 16 bits: a longer record (a polygon past 8,190
      // points, a name past 65,530 bytes) would corrupt the stream.
      status_ = diag::make(codes::kWriteFailed, "a GDS record of " + std::to_string(length) +
                                                    " bytes exceeds the format's 65534-byte limit");
      return;
    }
    append_be(buffer_, static_cast<std::uint16_t>(length));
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

  void xy(std::span<const db::Point> points, bool close) {
    std::string payload;
    payload.reserve((points.size() + 1) * 8);
    const std::size_t count = points.size() + (close ? 1 : 0);
    for (std::size_t i = 0; i < count; ++i) {
      const db::Point& p = points[i % points.size()];
      append_be(payload, static_cast<std::uint32_t>(p.x));
      append_be(payload, static_cast<std::uint32_t>(p.y));
    }
    record(kXy, kInt4, payload);
  }

  void boundary(GdsLayer layer, std::span<const db::Point> points) {
    if (!status_ || points.empty()) {
      return;  // a failed write or a cancel: the rest is not produced
    }
    record(kBoundary, kNoData, {});
    int2(kLayer, std::array<std::int16_t, 1>{layer.layer});
    int2(kDatatype, std::array<std::int16_t, 1>{layer.datatype});
    xy(points, true);
    record(kEndel, kNoData, {});
  }

  void text(const StreamText& t) {
    record(kText, kNoData, {});
    int2(kLayer, std::array<std::int16_t, 1>{t.layer.layer});
    int2(kTexttype, std::array<std::int16_t, 1>{t.layer.datatype});
    xy(std::array<db::Point, 1>{t.at}, false);
    ascii(kString, t.text);
    record(kEndel, kNoData, {});
  }

  void flush() {
    if (!status_ || buffer_.empty()) {
      return;
    }
    status_ = cancel_.requested() ? diag::Status{cancelled()} : sink_(buffer_);
    buffer_.clear();
  }

  [[nodiscard]] std::int64_t written() const noexcept { return written_; }
  [[nodiscard]] const diag::Status& status() const noexcept { return status_; }

 private:
  template <typename T>
  static void append_be(std::string& out, T value) {
    for (int shift = static_cast<int>(sizeof(T) - 1) * 8; shift >= 0; shift -= 8) {
      out.push_back(static_cast<char>((value >> shift) & 0xffU));
    }
  }

  const ByteSink& sink_;
  const CancelToken& cancel_;
  std::string buffer_;
  std::int64_t written_ = 0;
  diag::Status status_ = diag::Done{};
};

std::string units_payload() {
  std::string payload;
  for (const double value : {0.001, 1e-9}) {
    for (const std::byte b : gds::encode_real8(value)) {
      payload.push_back(static_cast<char>(b));
    }
  }
  return payload;
}

diag::Diagnostic write_failed(const platform::Path& path, const diag::Diagnostic& why) {
  return diag::make(codes::kWriteFailed, "cannot write " + path.string() + ": " + why.text);
}

}  // namespace

diag::Outcome<StreamSpan> write_gds_stream(std::string_view structure, const ShapeSource& shapes,
                                           std::span<const StreamText> texts, const ByteSink& sink,
                                           const CancelToken& cancel) {
  StreamWriter out{sink, cancel};
  out.int2(kHeader, std::array<std::int16_t, 1>{600});
  out.int2(kBgnlib, kDates);
  out.ascii(kLibname, structure);
  out.record(kUnits, kReal8, units_payload());
  out.int2(kBgnstr, kDates);
  out.ascii(kStrname, structure);
  StreamSpan span;
  span.start = out.written();
  shapes([&out](GdsLayer layer, std::span<const db::Point> points) { out.boundary(layer, points); });
  for (const StreamText& t : texts) {
    out.text(t);
  }
  out.record(kEndstr, kNoData, {});
  span.end = out.written();
  out.record(kEndlib, kNoData, {});
  out.flush();
  if (!out.status()) {
    return out.status().error();
  }
  return span;
}

diag::Outcome<StreamSpan> write_gds_file(platform::FileSystem& fs, const platform::Path& path,
                                         std::string_view structure, const ShapeSource& shapes,
                                         std::span<const StreamText> texts, const CancelToken& cancel) {
  platform::Path part = path;
  part += ".part";
  (void)fs.remove(part);
  const ByteSink sink = [&fs, &part](std::string_view bytes) -> diag::Status {
    if (auto appended = fs.append(part, bytes); !appended) {
      return write_failed(part, appended.error());
    }
    return diag::Done{};
  };
  auto span = write_gds_stream(structure, shapes, texts, sink, cancel);
  if (span) {
    if (auto renamed = fs.rename(part, path); !renamed) {
      span = write_failed(path, renamed.error());
    }
  }
  if (!span) {
    (void)fs.remove(part);
  }
  return span;
}

std::string vendor_mag(std::string_view technology, std::string_view magscale, std::int64_t timestamp,
                       const db::Rect& fixed_bbox, std::string_view gds_file, const StreamSpan& span) {
  std::string text = "magic\ntech " + std::string{technology} + "\nmagscale " + std::string{magscale} +
                     "\ntimestamp " + std::to_string(timestamp) + "\n<< properties >>\n";
  text += "string FIXED_BBOX " + std::to_string(fixed_bbox.x0) + " " + std::to_string(fixed_bbox.y0) + " " +
          std::to_string(fixed_bbox.x1) + " " + std::to_string(fixed_bbox.y1) + "\n";
  text += "string GDS_END " + std::to_string(span.end) + "\n";
  text += "string GDS_FILE " + std::string{gds_file} + "\n";
  text += "string GDS_START " + std::to_string(span.start) + "\n";
  text += "<< end >>\n";
  return text;
}

}  // namespace hefesto::tapeout::sealring
