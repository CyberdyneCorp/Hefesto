// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Writing raw files ("Raw file format", Q-SIM-17) and display names
// ("Final vector retrieval"). Owner: SIMRES. See raw.hpp.

#include <algorithm>
#include <array>
#include <bit>
#include <condition_variable>
#include <cstdint>
#include <cstdio>
#include <ctime>
#include <mutex>
#include <optional>
#include <span>
#include <string>
#include <system_error>
#include <thread>
#include <vector>

#include "hefesto/sim/result/raw.hpp"

namespace hefesto::sim {

namespace {

// One plot to render, borrowed: the store renders a job's vectors without
// copying them into a Plot first (sim-bench overhead).
struct PlotView {
  std::string_view name;
  std::span<const Vector> vectors;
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

// The header of `plot` with `points` points, before its data. `lengths`,
// when not empty, holds each vector's own length before padding (Padded):
// a vector whose length is not `points` gets ` dims=<length>` after its
// type, as ngspice's `write` gives it (rawfile.c, `writedims`).
std::string header(const PlotView& plot, const RawWriteOptions& options, bool complex, std::size_t points,
                   std::span<const std::size_t> lengths = {}) {
  std::string out;
  out += "Title: " + options.title + "\n";
  out += "Date: " + (options.date.empty() ? now_asctime() : options.date) + "\n";
  if (!options.command.empty()) {
    out += "Command: " + options.command + "\n";
  }
  out += "Plotname: " + (options.ngspice_plot_names ? ngspice_plot_name(plot.name) : std::string{plot.name}) + "\n";
  out += std::string{"Flags: "} + (complex ? "complex" : "real") + (options.unpadded ? " unpadded" : "") + "\n";
  out += "No. Variables: " + std::to_string(plot.vectors.size()) + "\n";
  out += "No. Points: " + std::to_string(points) + "\n";
  out += "Variables:\n";
  for (std::size_t i = 0; i < plot.vectors.size(); ++i) {
    const Vector& v = plot.vectors[i];
    const std::string name = options.ngspice_plot_names ? ngspice_write_name(v) : display_name(v);
    out += "\t" + std::to_string(i) + "\t" + name + "\t" + (v.type.empty() ? "notype" : v.type);
    out += i == 0 && options.scale_grid != 0 ? " grid=" + std::to_string(options.scale_grid) : "";
    out += i < lengths.size() && lengths[i] != points ? " dims=" + std::to_string(lengths[i]) + "\n" : "\n";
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

// Renders points [first, min(first + block_points, end)) into `block`.
void render_block(std::string& block, const PlotView& plot, bool complex, std::size_t first, std::size_t block_points,
                  std::size_t end) {
  const std::size_t last = std::min(end, first + block_points);
  const std::size_t stride = plot.vectors.size() * (complex ? 16U : 8U);
  block.resize((last - first) * stride);
  fill_block(block.data(), plot, complex, first, last);
}

// At most this many helper threads transpose the binary block's pieces
// (rc1000 overhead, Q-SIM-39): on the Linux runner one helper transposed a
// 40 MB result more slowly than the core's thread wrote it.
constexpr unsigned kMaxRenderHelpers = 3;

// The helpers a binary block of `pieces` pieces gets: one per core but the
// writer's, at least one, at most kMaxRenderHelpers and `pieces`.
unsigned render_helpers(std::size_t pieces) {
  const unsigned cores = std::max(2U, std::thread::hardware_concurrency());
  const auto wanted = static_cast<std::size_t>(std::min(cores - 1, kMaxRenderHelpers));
  return static_cast<unsigned>(std::min(wanted, pieces));
}

// The binary block's pieces transposed by a few helper threads, piece i by
// helper i mod helpers, into a ring of one buffer per helper plus one, which
// the writer takes in order; a helper renders a piece only once the writer
// has released the piece that last used its buffer, so the transposition
// overlaps the write (M9 R10 sim-bench: a 1 000-node `tran` result is
// ~40 MB). The helpers serve the whole block: a thread started per 1 MiB
// piece cost ~40 thread starts and stack releases on the job's serial tail
// (rc1000 overhead, Q-SIM-39).
class PieceRenderer {
 public:
  // Points [first, last) of `plot`, in pieces of `block_points` points.
  PieceRenderer(const PlotView& plot, bool complex, std::size_t block_points, std::size_t first, std::size_t last)
      : plot_(plot), complex_(complex), block_points_(block_points), first_(first), last_(last),
        pieces_((last - first + block_points - 1) / block_points) {}

  PieceRenderer(const PieceRenderer&) = delete;
  PieceRenderer& operator=(const PieceRenderer&) = delete;
  PieceRenderer(PieceRenderer&&) = delete;
  PieceRenderer& operator=(PieceRenderer&&) = delete;

  ~PieceRenderer() { stop_helpers(); }

  [[nodiscard]] std::size_t pieces() const noexcept { return pieces_; }

  // Starts `count` helpers (at least one); false, with none left running,
  // when one of them cannot be started.
  bool start(unsigned count) {
    buffers_.resize(std::size_t{count} + 1);
    ready_.assign(buffers_.size(), 0);
    for (unsigned h = 0; h < count; ++h) {
      try {
        helpers_.emplace_back([this, h, count] { render_every(h, count); });
      } catch (const std::system_error&) {
        break;
      }
    }
    if (helpers_.size() < count) {
      stop_helpers();  // a helper missing would leave its pieces unrendered
      return false;
    }
    return true;
  }

  // Piece `index` once rendered; it stays the writer's until release().
  const std::string& take(std::size_t index) {
    const std::size_t slot = index % buffers_.size();
    std::unique_lock lock{mutex_};
    changed_.wait(lock, [this, slot, index] { return ready_[slot] == index + 1; });
    return buffers_[slot];
  }

  // The last piece taken is written: its buffer may take a later piece.
  void release() {
    {
      std::lock_guard lock{mutex_};
      ++released_;
    }
    changed_.notify_all();
  }

 private:
  // Stops the helpers between pieces and waits for them.
  void stop_helpers() {
    {
      std::lock_guard lock{mutex_};
      stopping_ = true;
    }
    changed_.notify_all();
    for (std::thread& helper : helpers_) {
      helper.join();
    }
    helpers_.clear();
  }

  // Helper `first` of `step`: pieces first, first + step, ... in order.
  void render_every(std::size_t first, std::size_t step) {
    for (std::size_t index = first; index < pieces_; index += step) {
      const std::size_t slot = index % buffers_.size();
      {
        std::unique_lock lock{mutex_};
        changed_.wait(lock, [this, index] { return stopping_ || index - released_ < buffers_.size(); });
        if (stopping_) {
          return;
        }
      }
      render_block(buffers_[slot], plot_, complex_, first_ + index * block_points_, block_points_, last_);
      {
        std::lock_guard lock{mutex_};
        ready_[slot] = index + 1;
      }
      changed_.notify_all();
    }
  }

  const PlotView& plot_;
  bool complex_;
  std::size_t block_points_;
  std::size_t first_;
  std::size_t last_;
  std::size_t pieces_;
  std::vector<std::string> buffers_;  // one per helper, plus the writer's
  std::vector<std::thread> helpers_;
  std::mutex mutex_;  // the counts and the flag below
  std::condition_variable changed_;
  std::vector<std::size_t> ready_;  // per buffer: 1 + the piece rendered into it, 0 for none
  std::size_t released_ = 0;        // pieces the writer is done with
  bool stopping_ = false;
};

// The pieces of points [first, last) rendered here, one at a time, when no
// helper thread can start.
bool binary_pieces_inline(const PlotView& plot, bool complex, std::size_t block_points, std::size_t first,
                          std::size_t last, const platform::ChunkSink& sink) {
  std::string block;
  for (std::size_t at = first; at < last; at += block_points) {
    render_block(block, plot, complex, at, block_points, last);
    if (!sink(block)) {
      return false;
    }
  }
  return true;
}

// Points [first, last) of the binary block in pieces of at most kBlockBytes
// (at least one point).
bool binary_points(const PlotView& plot, bool complex, std::size_t first, std::size_t last,
                   const platform::ChunkSink& sink) {
  const std::size_t stride = plot.vectors.size() * (complex ? 16U : 8U);
  const std::size_t block_points = std::max<std::size_t>(1, kBlockBytes / stride);
  PieceRenderer renderer{plot, complex, block_points, first, last};
  if (renderer.pieces() < 2 || !renderer.start(render_helpers(renderer.pieces()))) {
    return binary_pieces_inline(plot, complex, block_points, first, last, sink);
  }
  for (std::size_t index = 0; index < renderer.pieces(); ++index) {
    const bool taken = sink(renderer.take(index));
    renderer.release();
    if (!taken) {
      return false;  // the renderer stops and is joined
    }
  }
  return true;
}

// The whole binary block.
bool binary_data(const PlotView& plot, bool complex, const platform::ChunkSink& sink) {
  return sink("Binary:\n") && binary_points(plot, complex, 0, plot.vectors.front().real.size(), sink);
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

// A plot can be written unless it has no vectors or a complex vector's
// imaginary part differs in length from its real part. Vectors of
// different lengths are padded (Padded).
diag::Status check_plot(const PlotView& plot) {
  if (plot.vectors.empty()) {
    return diag::make("SIM-RESULT-004", "plot " + std::string{plot.name} + " has no vectors");
  }
  for (const Vector& v : plot.vectors) {
    if (v.complex && v.imag.size() != v.real.size()) {
      return diag::make("SIM-RESULT-004", "plot " + std::string{plot.name} + ": complex vector " + v.name + " has " +
                                              std::to_string(v.real.size()) + " real and " +
                                              std::to_string(v.imag.size()) + " imaginary values");
    }
  }
  return diag::Done{};
}

// The length of the plot's longest vector: its point count in a raw file.
std::size_t longest(std::span<const Vector> vectors) {
  std::size_t points = 0;
  for (const Vector& v : vectors) {
    points = std::max(points, v.real.size());
  }
  return points;
}

// A checked plot with every vector as long as its longest, as ngspice's
// `write` pads a shorter vector with zeros (rawfile.c, `raw_padding`): a
// `savecurrents` device current the device model cannot report (BSIM4 has
// no `is`, `ig` or `ib` parameter) keeps no points in ngspice's plot
// (outitf.c, OUTpD_memory skips it), and ngspice's raw file still lists it,
// all zeros (M9 R15, SIM-UI-04). A plot whose vectors are all of one length
// is borrowed unchanged; only a ragged one is copied.
class Padded {
 public:
  Padded(const Padded&) = delete;
  Padded& operator=(const Padded&) = delete;
  Padded(Padded&&) = delete;
  Padded& operator=(Padded&&) = delete;
  ~Padded() = default;

  explicit Padded(const PlotView& plot) : view_(plot) {
    const std::size_t points = longest(plot.vectors);
    const auto ragged = [points](const Vector& v) { return v.real.size() != points; };
    if (std::none_of(plot.vectors.begin(), plot.vectors.end(), ragged)) {
      return;
    }
    copies_.assign(plot.vectors.begin(), plot.vectors.end());
    for (Vector& v : copies_) {
      lengths_.push_back(v.real.size());
      v.real.resize(points, 0.0);
      if (v.complex) {
        v.imag.resize(points, 0.0);
      }
    }
    view_.vectors = copies_;
  }

  [[nodiscard]] const PlotView& view() const noexcept { return view_; }
  /// Each vector's length before padding; empty when nothing was padded.
  [[nodiscard]] std::span<const std::size_t> lengths() const noexcept { return lengths_; }

 private:
  PlotView view_;
  std::vector<Vector> copies_;
  std::vector<std::size_t> lengths_;
};

// A checked plot into the sink; false when the sink refused a piece.
bool stream_plot(const PlotView& checked, const RawWriteOptions& options, const platform::ChunkSink& sink) {
  const Padded padded{checked};
  const PlotView& plot = padded.view();
  const bool complex = any_complex(plot);
  if (!sink(header(plot, options, complex, plot.vectors.front().real.size(), padded.lengths()))) {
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

std::string ngspice_write_name(const Vector& vector) {
  std::string name = vector.name;
  for (char& c : name) {
    if (c >= 'A' && c <= 'Z') {
      c = static_cast<char>(c - 'A' + 'a');
    }
  }
  constexpr std::string_view kBranch = "#branch";
  if (name.size() > kBranch.size() && name.ends_with(kBranch)) {
    return "i(" + name.substr(0, name.size() - kBranch.size()) + ")";
  }
  if (vector.type == "voltage" && !name.starts_with("v(")) {
    return "v(" + name + ")";
  }
  // M9 R15 (row R15-SIM-4): a device current that `savecurrents` saves
  // (`@m.xdut.m1000[id]`) is written `i(@m.xdut.m1000[id])`.
  if (vector.type == "current" && !name.starts_with("i(")) {
    return "i(" + name + ")";
  }
  return name;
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
  return longest(plot.vectors) * plot.vectors.size() * (any_complex(plot) ? 16U : 8U);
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

std::string raw_binary_header(std::string_view name, std::span<const Vector> vectors, std::size_t points,
                              const RawWriteOptions& options) {
  const PlotView plot{name, vectors};
  return header(plot, options, any_complex(plot), points) + "Binary:\n";
}

bool stream_raw_points(std::span<const Vector> vectors, std::size_t first, std::size_t last,
                       const platform::ChunkSink& sink) {
  // One piece at a time on the caller's thread: while a run lasts its
  // points come a report at a time, and helper threads would take cores
  // from the analysis.
  const PlotView plot{{}, vectors};
  const bool complex = any_complex(plot);
  const std::size_t stride = vectors.size() * (complex ? 16U : 8U);
  return binary_pieces_inline(plot, complex, std::max<std::size_t>(1, kBlockBytes / stride), first, last, sink);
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
