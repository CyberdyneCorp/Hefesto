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

void header(std::string& out, const PlotView& plot, const RawWriteOptions& options, bool complex) {
  out += "Title: " + options.title + "\n";
  out += "Date: " + (options.date.empty() ? now_asctime() : options.date) + "\n";
  if (!options.command.empty()) {
    out += "Command: " + options.command + "\n";
  }
  out += "Plotname: " + std::string{plot.name} + "\n";
  out += std::string{"Flags: "} + (complex ? "complex" : "real") + "\n";
  out += "No. Variables: " + std::to_string(plot.vectors.size()) + "\n";
  out += "No. Points: " + std::to_string(plot.vectors.front().real.size()) + "\n";
  out += "Variables:\n";
  for (std::size_t i = 0; i < plot.vectors.size(); ++i) {
    const Vector& v = plot.vectors[i];
    out += "\t" + std::to_string(i) + "\t" + display_name(v) + "\t" + (v.type.empty() ? "notype" : v.type) + "\n";
  }
}

// Stores `value` as 8 little-endian bytes at `at`.
void store_le(char* at, double value) {
  const auto bits = std::bit_cast<std::uint64_t>(value);
  for (std::size_t i = 0; i < 8; ++i) {
    at[i] = static_cast<char>((bits >> (8U * i)) & 0xFFU);  // NOLINT(cppcoreguidelines-pro-bounds-pointer-arithmetic)
  }
}

// sim-bench overhead: a 1 000-node `tran` result is ~40 MB, written point by
// point from one array per vector. The block is sized once and filled in
// runs of kPointBlock points per vector, so the reads stay sequential and the
// strided writes stay within a cache-sized window.
void binary_data(std::string& out, const PlotView& plot, bool complex) {
  constexpr std::size_t kPointBlock = 256;
  const std::size_t points = plot.vectors.front().real.size();
  const std::size_t width = complex ? 16U : 8U;
  const std::size_t stride = plot.vectors.size() * width;
  out += "Binary:\n";
  const std::size_t start = out.size();
  out.resize(start + points * stride);
  char* data = out.data() + start;  // NOLINT(cppcoreguidelines-pro-bounds-pointer-arithmetic)
  for (std::size_t first = 0; first < points; first += kPointBlock) {
    const std::size_t last = std::min(points, first + kPointBlock);
    for (std::size_t k = 0; k < plot.vectors.size(); ++k) {
      const Vector& v = plot.vectors[k];
      char* column = data + k * width;  // NOLINT(cppcoreguidelines-pro-bounds-pointer-arithmetic)
      for (std::size_t p = first; p < last; ++p) {
        char* at = column + p * stride;  // NOLINT(cppcoreguidelines-pro-bounds-pointer-arithmetic)
        store_le(at, v.real[p]);
        if (complex) {
          store_le(at + 8, imag_at(v, p));  // NOLINT(cppcoreguidelines-pro-bounds-pointer-arithmetic)
        }
      }
    }
  }
}

void ascii_data(std::string& out, const PlotView& plot, bool complex) {
  const std::size_t points = plot.vectors.front().real.size();
  out += "Values:\n";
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
  }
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

}  // namespace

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

diag::Status append_plot(std::string& out, const PlotView& plot, const RawWriteOptions& options) {
  if (diag::Status ok = check_plot(plot); !ok.ok()) {
    return ok;
  }
  const bool complex = any_complex(plot);
  header(out, plot, options, complex);
  if (options.binary) {
    binary_data(out, plot, complex);
  } else {
    ascii_data(out, plot, complex);
  }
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

}  // namespace hefesto::sim
