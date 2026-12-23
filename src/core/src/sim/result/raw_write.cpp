// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Writing raw files ("Raw file format", Q-SIM-17) and display names
// ("Final vector retrieval"). Owner: SIMRES. See raw.hpp.

#include <algorithm>
#include <array>
#include <bit>
#include <cstdint>
#include <cstdio>
#include <ctime>
#include <future>
#include <optional>
#include <system_error>

#include "hefesto/sim/result/raw.hpp"

namespace hefesto::sim {

namespace {

// One plot to render, borrowed: the store renders a job's vectors without
// copying them into a Plot first (sim-bench overhead).
struct PlotView {
  std::string_view name;
  const std::vector<Vector>& vectors;
};

std::string format_e15(double value) {
  std::array<char, 64> buffer{};
  const int n = std::snprintf(buffer.data(), buffer.size(), "%.15e", value);
  return std::string(buffer.data(), static_cast<std::size_t>(n > 0 ? n : 0));
}

std::string now_asctime() {
  const std::time_t t = std::time(nullptr);
  std::tm local{};
#ifdef _WIN32
  localtime_s(&local, &t);
#else
  localtime_r(&t, &local);
#endif
  std::array<char, 64> buffer{};
  const std::size_t n = std::strftime(buffer.data(), buffer.size(), "%a %b %e %H:%M:%S %Y", &local);
  return std::string(buffer.data(), n);
}

bool any_complex(const PlotView& plot) {
  for (const Vector& v : plot.vectors) {
    if (v.complex) {
      return true;
    }
  }
  return false;
}

double imag_at(const Vector& v, std::size_t i) { return v.complex && i < v.imag.size() ? v.imag[i] : 0.0; }

std::string header(const PlotView& plot, const RawWriteOptions& options, bool complex) {
  std::string out;
  out += "Title: " + options.title + "\n";
  out += "Date: " + (options.date.empty() ? now_asctime() : options.date) + "\n";
  if (!options.command.empty()) {
    out += "Command: " + options.command + "\n";
  }
  out += "Plotname: " + (options.ngspice_plot_names ? ngspice_plot_name(plot.name) : std::string{plot.name}) + "\n";
  out += std::string{"Flags: "} + (complex ? "complex" : "real") + "\n";
  out += "No. Variables: " + std::to_string(plot.vectors.size()) + "\n";
  out += "No. Points: " + std::to_string(plot.vectors.front().real.size()) + "\n";
  out += "Variables:\n";
  for (std::size_t i = 0; i < plot.vectors.size(); ++i) {
    const Vector& v = plot.vectors[i];
    out += "\t" + std::to_string(i) + "\t" + display_name(v) + "\t" + (v.type.empty() ? "notype" : v.type);
    out += i == 0 && options.scale_grid != 0 ? " grid=" + std::to_string(options.scale_grid) + "\n" : "\n";
  }
  return out;
}

// Stores `value` as 8 little-endian bytes at `at`.
void store_le(char* at, double value) {
  const auto bits = std::bit_cast<std::uint64_t>(value);
  for (std::size_t i = 0; i < 8; ++i) {
    at[i] = static_cast<char>((bits >> (8U * i)) & 0xFFU);  // NOLINT(cppcoreguidelines-pro-bounds-pointer-arithmetic)
  }
}

// The largest piece handed to a sink: the result is streamed in blocks of
// about this size, never built whole (M9 R10 sim-bench: a 1 000-node `tran`
// result is ~40 MB, and a fresh 40 MB buffer costs ~10 000 page faults).
constexpr std::size_t kBlockBytes = std::size_t{1} << 20U;

// Vectors per tile of fill_block: 8 real values are one 64-byte cache line
// of a point's row.
constexpr std::size_t kTileVectors = 8;

// Points [first, last) of the binary block, point-major, into `data`, a tile
// of kTileVectors vectors at a time: each point's part of the tile is written
// whole (one cache line for real values) while the tile's vectors are read in
// order (M9 R10 sim-bench: ~40 % faster than filling one vector's column at a
// time, whose writes each touched another line of the block).
void fill_block(char* data, const PlotView& plot, bool complex, std::size_t first, std::size_t last) {
  const std::size_t width = complex ? 16U : 8U;
  const std::size_t stride = plot.vectors.size() * width;
  for (std::size_t tile = 0; tile < plot.vectors.size(); tile += kTileVectors) {
    const std::size_t end = std::min(plot.vectors.size(), tile + kTileVectors);
    for (std::size_t p = first; p < last; ++p) {
      char* row = data + (p - first) * stride;  // NOLINT(cppcoreguidelines-pro-bounds-pointer-arithmetic)
      for (std::size_t k = tile; k < end; ++k) {
        const Vector& v = plot.vectors[k];
        char* at = row + k * width;  // NOLINT(cppcoreguidelines-pro-bounds-pointer-arithmetic)
        store_le(at, v.real[p]);
        if (complex) {
          store_le(at + 8, imag_at(v, p));  // NOLINT(cppcoreguidelines-pro-bounds-pointer-arithmetic)
        }
      }
    }
  }
}

// Renders points [first, min(first + block_points, points)) into `block`.
void render_block(std::string& block, const PlotView& plot, bool complex, std::size_t first, std::size_t block_points) {
  const std::size_t points = plot.vectors.front().real.size();
  const std::size_t last = std::min(points, first + block_points);
  const std::size_t stride = plot.vectors.size() * (complex ? 16U : 8U);
  block.resize((last - first) * stride);
  fill_block(block.data(), plot, complex, first, last);
}

// Starts rendering the block at `first` on another thread, so it overlaps the
// sink's write of the block before it (M9 R10 sim-bench: a 1 000-node `tran`
// result is ~40 MB, transposed point by point). Renders it here, returning
// no future, when no thread can be started.
std::future<void> render_ahead(std::string& block, const PlotView& plot, bool complex, std::size_t first,
                               std::size_t block_points) {
  try {
    return std::async(std::launch::async,
                      [&block, &plot, complex, first, block_points] {
                        render_block(block, plot, complex, first, block_points);
                      });
  } catch (const std::system_error&) {
    render_block(block, plot, complex, first, block_points);
    return {};
  }
}

// The binary block in pieces of at most kBlockBytes (at least one point),
// two buffers: the next piece is rendered while the sink takes this one.
bool binary_data(const PlotView& plot, bool complex, const platform::ChunkSink& sink) {
  const std::size_t points = plot.vectors.front().real.size();
  const std::size_t stride = plot.vectors.size() * (complex ? 16U : 8U);
  const std::size_t block_points = std::max<std::size_t>(1, kBlockBytes / stride);
  if (!sink("Binary:\n")) {
    return false;
  }
  std::string current;
  std::string next;
  if (points > 0) {
    render_block(current, plot, complex, 0, block_points);
  }
  for (std::size_t first = 0; first < points; first += block_points) {
    const std::size_t following = first + block_points;
    std::future<void> rendering;
    if (following < points) {
      rendering = render_ahead(next, plot, complex, following, block_points);
    }
    const bool taken = sink(current);
    if (rendering.valid()) {
      rendering.get();
    }
    if (!taken) {
      return false;
    }
    std::swap(current, next);
  }
  return true;
}

bool ascii_data(const PlotView& plot, bool complex, const platform::ChunkSink& sink) {
  const std::size_t points = plot.vectors.front().real.size();
  std::string out = "Values:\n";
  for (std::size_t p = 0; p < points; ++p) {
    out += " " + std::to_string(p);
    for (const Vector& v : plot.vectors) {
      out += "\t" + format_e15(v.real[p]);
      if (complex) {
        out += "," + format_e15(imag_at(v, p));
      }
      out += "\n";
    }
    out += "\n";
    if (out.size() >= kBlockBytes) {
      if (!sink(out)) {
        return false;
      }
      out.clear();
    }
  }
  return sink(out);
}

diag::Status check_plot(const PlotView& plot) {
  if (plot.vectors.empty()) {
    return diag::make("SIM-RESULT-004", "plot " + std::string{plot.name} + " has no vectors");
  }
  const std::size_t points = plot.vectors.front().real.size();
  for (const Vector& v : plot.vectors) {
    if (v.real.size() != points || (v.complex && v.imag.size() != points)) {
      return diag::make("SIM-RESULT-004", "plot " + std::string{plot.name} + ": vector " + v.name + " has " +
                                              std::to_string(v.real.size()) + " points, the scale " +
                                              std::to_string(points));
    }
  }
  return diag::Done{};
}

// A checked plot into the sink; false when the sink refused a piece.
bool stream_plot(const PlotView& plot, const RawWriteOptions& options, const platform::ChunkSink& sink) {
  const bool complex = any_complex(plot);
  if (!sink(header(plot, options, complex))) {
    return false;
  }
  return options.binary ? binary_data(plot, complex, sink) : ascii_data(plot, complex, sink);
}

}  // namespace

std::string raw_title(std::string_view title_line, bool ngspice_form) {
  if (!ngspice_form) {
    const std::size_t at = title_line.find_first_not_of("* \t");
    return at == std::string_view::npos ? std::string{} : std::string{title_line.substr(at)};
  }
  std::string out;
  out.reserve(title_line.size());
  bool quoted = false;
  for (const char c : title_line) {
    const auto byte = static_cast<unsigned char>(c);
    if (c == '"') {
      quoted = !quoted;
      out.push_back(' ');
    } else if (byte < 0x20 || byte >= 0x7f) {
      out.push_back(c == '\t' ? c : '_');
    } else {
      out.push_back(quoted || c < 'A' || c > 'Z' ? c : static_cast<char>(c - 'A' + 'a'));
    }
  }
  return out;
}

namespace {

struct PlotType {
  std::string_view type;     // the abbreviation (`tran`)
  std::string_view written;  // what ngspice writes for its first plot of that type
};

// The plot names of ngspice's analyses (spicelib/parser/inp2dot.c and, for
// the two noise plots, spicelib/analysis/noisean.c).
constexpr std::array<PlotType, 10> kPlotTypes{{{"op", "Operating Point"},
                                               {"tran", "Transient Analysis"},
                                               {"ac", "AC Analysis"},
                                               {"dc", "DC transfer characteristic"},
                                               {"tf", "Transfer Function"},
                                               {"pz", "Pole-Zero Analysis"},
                                               {"disto", "Distortion Analysis"},
                                               {"sp", "SP Analysis"},
                                               {"pss", "Periodic Steady State Analysis"},
                                               {"noise", "Noise Spectral Density Curves"}}};

}  // namespace

std::string ngspice_plot_name(std::string_view name) {
  const std::size_t digits = name.find_last_not_of("0123456789");
  if (digits == std::string_view::npos || digits + 1 == name.size()) {
    return std::string{name};
  }
  const std::string_view type = name.substr(0, digits + 1);
  const std::string_view number = name.substr(digits + 1);
  // A `.noise` analysis makes two plots, so noise1, noise3, ... are spectral
  // density curves and noise2, noise4, ... integrated noise (review fix: a
  // second analysis's noise3 and noise4 kept their names).
  const bool even = ((number.back() - '0') % 2) == 0;
  if (type == "noise" && even) {
    return "Integrated Noise";
  }
  for (const PlotType& t : kPlotTypes) {
    if (t.type == type) {
      return std::string{t.written};
    }
  }
  return std::string{name};
}

namespace {

bool is_digit(char c) { return c >= '0' && c <= '9'; }

// The number of the run of digits at `at` (saturating), `at` moved past it.
std::uint64_t read_number(std::string_view s, std::size_t& at) {
  constexpr std::uint64_t kCap = std::uint64_t{1} << 60U;
  std::uint64_t n = 0;
  for (; at < s.size() && is_digit(s[at]); ++at) {
    n = n >= kCap ? kCap : n * 10 + static_cast<std::uint64_t>(s[at] - '0');
  }
  return n;
}

// The order of the characters at `i` and `j` (0 past the end) when they
// decide it: an end, or two different characters not both digits.
std::optional<int> character_order(std::string_view s, std::size_t i, std::string_view t, std::size_t j) {
  const int a = i < s.size() ? static_cast<unsigned char>(s[i]) : 0;
  const int b = j < t.size() ? static_cast<unsigned char>(t[j]) : 0;
  if (a == 0 || b == 0 || (a != b && (!is_digit(s[i]) || !is_digit(t[j])))) {
    return a - b;
  }
  return std::nullopt;
}

// ngspice's namecmp (frontend/vectors.c): < 0, 0 or > 0. ngspice returns 0
// once `s` ends; here a name that ends first sorts first (a strict order).
int name_compare(std::string_view s, std::string_view t) {
  std::size_t i = 0;
  std::size_t j = 0;
  for (;;) {
    while (i < s.size() && j < t.size() && s[i] == t[j] && !is_digit(s[i])) {
      ++i;
      ++j;
    }
    if (const auto order = character_order(s, i, t, j)) {
      return *order;
    }
    const std::uint64_t x = read_number(s, i);
    const std::uint64_t y = read_number(t, j);
    if (x != y) {
      return x < y ? -1 : 1;
    }
  }
}

}  // namespace

void sort_ngspice_order(std::vector<Vector>& vectors) {
  if (vectors.size() > 2) {
    std::stable_sort(vectors.begin() + 1, vectors.end(),
                     [](const Vector& a, const Vector& b) { return name_compare(a.name, b.name) < 0; });
  }
}

std::string display_name(const Vector& vector) {
  constexpr std::string_view kBranch = "#branch";
  if (vector.name.size() > kBranch.size() && vector.name.ends_with(kBranch)) {
    return "i(" + vector.name.substr(0, vector.name.size() - kBranch.size()) + ")";
  }
  if (vector.type == "voltage" && vector.name.find('(') == std::string::npos) {
    return "v(" + vector.name + ")";
  }
  return vector.name;
}

namespace {

// The binary size of a checked plot (no header), to size a rendered string once.
std::size_t data_bytes(const PlotView& plot) {
  return plot.vectors.front().real.size() * plot.vectors.size() * (any_complex(plot) ? 16U : 8U);
}

diag::Status append_plot(std::string& out, const PlotView& plot, const RawWriteOptions& options) {
  if (diag::Status ok = check_plot(plot); !ok.ok()) {
    return ok;
  }
  if (options.binary) {
    out.reserve(out.size() + data_bytes(plot) + 4096U);
  }
  (void)stream_plot(plot, options, [&out](std::string_view piece) {
    out.append(piece);
    return true;
  });
  return diag::Done{};
}

}  // namespace

diag::Outcome<std::string> render_raw(const std::vector<Plot>& plots, const RawWriteOptions& options) {
  std::string out;
  for (const Plot& plot : plots) {
    if (diag::Status ok = append_plot(out, PlotView{plot.name, plot.vectors}, options); !ok.ok()) {
      return ok.error();
    }
  }
  return out;
}

diag::Outcome<std::string> render_raw(std::string_view name, const std::vector<Vector>& vectors,
                                      const RawWriteOptions& options) {
  std::string out;
  if (diag::Status ok = append_plot(out, PlotView{name, vectors}, options); !ok.ok()) {
    return ok.error();
  }
  return out;
}

diag::Status check_raw_plot(std::string_view name, const std::vector<Vector>& vectors) {
  return check_plot(PlotView{name, vectors});
}

diag::Status stream_raw(std::string_view name, const std::vector<Vector>& vectors, const RawWriteOptions& options,
                        const platform::ChunkSink& sink) {
  const PlotView plot{name, vectors};
  if (diag::Status ok = check_plot(plot); !ok.ok()) {
    return ok;
  }
  if (!stream_plot(plot, options, sink)) {
    return diag::make("SIM-RESULT-009", "the raw file of plot " + std::string{name} + " could not be written");
  }
  return diag::Done{};
}

}  // namespace hefesto::sim
