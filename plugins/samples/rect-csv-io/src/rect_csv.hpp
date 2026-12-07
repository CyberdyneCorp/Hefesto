// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The rect-csv-io format, independent of the host: a bounded, incremental reader of `layer,x1,y1,x2,y2` lines
// and the matching writer (m13-plugins task 10.3). The plugin glue (rect_csv_io.cpp) turns rows into `box` and
// `paint` commands and snapshot paint into rows; tests/sdk and fuzz_plugin_rect_csv drive this file directly.
//
// Format:
//   - one rectangle per line: `layer,x1,y1,x2,y2`, coordinates in integer internal units, x1 < x2, y1 < y2;
//   - an optional header line `layer,x1,y1,x2,y2` (case-insensitive) before the first rectangle;
//   - lines starting with `#` are comments; blank lines are skipped; CRLF line ends are accepted;
//     spaces and tabs around a field are ignored.
// Bounds (an importer is a file reader under hefesto-security): at most 500 000 rectangles and 4 096 bytes
// per line (each rectangle costs the importer two commands, `box` and `paint`, and the host runs at most
// 1 000 000 commands per callback, so 500 000 rows always fit); |coordinate| <= 1 000 000 000; layer names of at most 64 bytes of [A-Za-z0-9_.+-], so a name can
// never inject Tcl into the `paint` command. Every refusal is a diagnostic EXAMPLE-CSV-nnn (the plugin's
// prefix `example`, Q-PLUGIN-17) naming the line.

#ifndef HEFESTO_SAMPLES_RECT_CSV_HPP
#define HEFESTO_SAMPLES_RECT_CSV_HPP

#include <charconv>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <system_error>

namespace rectcsv {

inline constexpr std::uint64_t kMaxRows = 500000;
inline constexpr std::size_t kMaxLine = 4096;
inline constexpr std::int64_t kMaxCoord = 1000000000;
inline constexpr std::size_t kMaxLayer = 64;
inline constexpr std::string_view kHeader = "layer,x1,y1,x2,y2";

// Refusal codes (README.md lists them).
inline constexpr std::string_view kLineTooLong = "EXAMPLE-CSV-001";
inline constexpr std::string_view kTooManyRows = "EXAMPLE-CSV-002";
inline constexpr std::string_view kFieldCount = "EXAMPLE-CSV-003";
inline constexpr std::string_view kBadCoordinate = "EXAMPLE-CSV-004";
inline constexpr std::string_view kEmptyRectangle = "EXAMPLE-CSV-005";
inline constexpr std::string_view kBadLayer = "EXAMPLE-CSV-006";
inline constexpr std::string_view kStreamError = "EXAMPLE-CSV-007";

struct Row {
  std::string layer;
  std::int64_t x1 = 0;
  std::int64_t y1 = 0;
  std::int64_t x2 = 0;
  std::int64_t y2 = 0;
};

struct Error {
  std::string_view code;
  std::uint64_t line = 0;  // 1-based; 0 when not tied to a line
  std::string text;
};

inline std::string_view trim(std::string_view s) {
  while (!s.empty() && (s.front() == ' ' || s.front() == '\t')) s.remove_prefix(1);
  while (!s.empty() && (s.back() == ' ' || s.back() == '\t')) s.remove_suffix(1);
  return s;
}

inline bool layer_char(char c) {
  return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_' || c == '.' ||
         c == '+' || c == '-';
}

inline bool valid_layer(std::string_view name) {
  if (name.empty() || name.size() > kMaxLayer) return false;
  for (char c : name) {
    if (!layer_char(c)) return false;
  }
  return true;
}

inline std::optional<std::int64_t> parse_coord(std::string_view text) {
  text = trim(text);
  if (!text.empty() && text.front() == '+') text.remove_prefix(1);
  std::int64_t value = 0;
  const auto [end, ec] = std::from_chars(text.data(), text.data() + text.size(), value);
  if (text.empty() || ec != std::errc{} || end != text.data() + text.size()) return std::nullopt;
  if (value > kMaxCoord || value < -kMaxCoord) return std::nullopt;
  return value;
}

inline bool is_header(std::string_view line) {
  if (line.size() != kHeader.size()) return false;
  for (std::size_t i = 0; i < line.size(); ++i) {
    const char c = (line[i] >= 'A' && line[i] <= 'Z') ? static_cast<char>(line[i] - 'A' + 'a') : line[i];
    if (c != kHeader[i]) return false;
  }
  return true;
}

// Splits `line` at commas into exactly five fields; false otherwise.
inline bool split5(std::string_view line, std::string_view (&fields)[5]) {
  std::size_t count = 0;
  while (true) {
    const std::size_t comma = line.find(',');
    if (count == 5) return false;
    fields[count++] = trim(line.substr(0, comma));
    if (comma == std::string_view::npos) break;
    line.remove_prefix(comma + 1);
  }
  return count == 5;
}

// The incremental reader: feed() bytes in any chunking, then finish(). on_row(const Row&) returns false to
// stop (the caller's error, e.g. a failed paint). After an error every call returns false and error() says why.
template <class OnRow>
class Reader {
 public:
  explicit Reader(OnRow on_row) : on_row_(std::move(on_row)) {}

  bool feed(std::string_view bytes) {
    while (ok_ && !bytes.empty()) {
      const std::size_t nl = bytes.find('\n');
      const std::string_view part = bytes.substr(0, nl);
      if (!append(part)) return false;
      if (nl == std::string_view::npos) break;
      bytes.remove_prefix(nl + 1);
      end_line();
    }
    return ok_;
  }
  bool finish() {
    if (ok_ && (!line_.empty() || pending_)) end_line();
    return ok_;
  }

  [[nodiscard]] bool ok() const noexcept { return ok_; }
  [[nodiscard]] const Error& error() const noexcept { return error_; }
  [[nodiscard]] std::uint64_t rows() const noexcept { return rows_; }
  [[nodiscard]] std::uint64_t lines() const noexcept { return line_no_; }

 private:
  bool append(std::string_view part) {
    pending_ = true;
    if (line_.size() + part.size() > kMaxLine + 1) {  // +1: a CR before the LF does not count
      return fail(kLineTooLong, line_no_ + 1, "line longer than 4096 bytes");
    }
    line_.append(part);
    return true;
  }
  void end_line() {
    ++line_no_;
    pending_ = false;
    std::string_view line = line_;
    if (!line.empty() && line.back() == '\r') line.remove_suffix(1);
    if (line.size() > kMaxLine) {
      fail(kLineTooLong, line_no_, "line longer than 4096 bytes");
    } else {
      take(trim(line));
    }
    line_.clear();
  }
  void take(std::string_view line) {
    if (line.empty() || line.front() == '#') return;
    if (rows_ == 0 && !seen_content_ && is_header(line)) {
      seen_content_ = true;
      return;
    }
    seen_content_ = true;
    Row row;
    if (!parse(line, row)) return;
    if (rows_ == kMaxRows) {
      fail(kTooManyRows, line_no_, "more than " + std::to_string(kMaxRows) + " rectangles");
      return;
    }
    ++rows_;
    if (!on_row_(row)) ok_ = false;
  }
  bool parse(std::string_view line, Row& row) {
    std::string_view f[5];
    if (!split5(line, f)) return fail(kFieldCount, line_no_, "expected 5 fields: layer,x1,y1,x2,y2");
    if (!valid_layer(f[0])) return fail(kBadLayer, line_no_, "bad layer name '" + std::string(f[0].substr(0, kMaxLayer)) + "'");
    std::optional<std::int64_t> c[4];
    for (int i = 0; i < 4; ++i) {
      c[i] = parse_coord(f[i + 1]);
      if (!c[i]) return fail(kBadCoordinate, line_no_, "coordinate is not an integer within +-1000000000");
    }
    if (*c[0] >= *c[2] || *c[1] >= *c[3]) return fail(kEmptyRectangle, line_no_, "rectangle needs x1 < x2 and y1 < y2");
    row = Row{std::string(f[0]), *c[0], *c[1], *c[2], *c[3]};
    return true;
  }
  bool fail(std::string_view code, std::uint64_t line, std::string text) {
    if (ok_) error_ = Error{code, line, "line " + std::to_string(line) + ": " + std::move(text)};
    ok_ = false;
    return false;
  }

  OnRow on_row_;
  std::string line_;
  bool pending_ = false;
  bool seen_content_ = false;
  bool ok_ = true;
  std::uint64_t line_no_ = 0;
  std::uint64_t rows_ = 0;
  Error error_;
};

template <class OnRow>
Reader(OnRow) -> Reader<OnRow>;

// The two commands that paint one row, in internal units whatever the `snap` setting.
inline std::string box_command(const Row& r) {
  return "box " + std::to_string(r.x1) + "i " + std::to_string(r.y1) + "i " + std::to_string(r.x2) + "i " +
         std::to_string(r.y2) + "i";
}
inline std::string paint_command(const Row& r) { return "paint " + r.layer; }

// One output line (with its LF).
inline std::string format_row(std::string_view layer, std::int64_t x1, std::int64_t y1, std::int64_t x2, std::int64_t y2) {
  std::string out(layer);
  for (std::int64_t v : {x1, y1, x2, y2}) out += "," + std::to_string(v);
  out += '\n';
  return out;
}

}  // namespace rectcsv

#endif  // HEFESTO_SAMPLES_RECT_CSV_HPP
