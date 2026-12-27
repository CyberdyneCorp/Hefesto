// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Results (task 13.3; design D12, D18): display names, the raw format
// (Q-SIM-17), raw import and its cap, CSV export, waveform measurements and
// progress (Q-SIM-14).
//
// Owner: SIMRES.

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstring>
#include <string>
#include <string_view>
#include <thread>
#include <vector>

#include "hefesto/platform/file_system.hpp"
#include "hefesto/sim/result/progress.hpp"
#include "hefesto/sim/result/raw.hpp"
#include "hefesto/sim/result/result_store.hpp"

namespace platform = hefesto::platform;
namespace sim = hefesto::sim;
using Catch::Matchers::WithinAbs;
using Catch::Matchers::WithinRel;

namespace {

sim::Vector real(std::string name, std::string type, std::vector<double> values) {
  return sim::Vector{std::move(name), std::move(type), false, std::move(values), {}};
}

sim::Plot dc_plot() {
  return sim::Plot{"dc1", {real("v(in)", "voltage", {0, 1}), real("out", "voltage", {0, 0.5})}};
}

sim::Plot ac_plot() {
  sim::Vector f{"frequency", "frequency", true, {1e3, 1e4}, {0, 0}};
  sim::Vector out{"out", "voltage", true, {-1, 0.5}, {0, 0.5}};
  return sim::Plot{"ac1", {f, out}};
}

sim::RawWriteOptions fixed(bool binary) {
  sim::RawWriteOptions o;
  o.binary = binary;
  o.title = "hefesto testbench tb corner tt";
  o.date = "Thu Nov  5 14:30:00 2026";
  o.command = "hefesto-0.0.1 ngspice-47-hefesto1";
  return o;
}

}  // namespace

TEST_CASE("Branch current naming", "[cap:simulation-analyses-and-results][req:Final vector retrieval]") {
  CHECK(sim::display_name(real("vdd#branch", "current", {})) == "i(vdd)");
  CHECK(sim::display_name(real("out", "voltage", {})) == "v(out)");
  CHECK(sim::display_name(real("v(out)", "voltage", {})) == "v(out)");
  CHECK(sim::display_name(real("time", "time", {})) == "time");
}

TEST_CASE("ASCII raw of a two-point op-like plot", "[cap:simulation-analyses-and-results][req:Raw file format]") {
  const auto text = sim::render_raw({dc_plot()}, fixed(false));
  REQUIRE(text.ok());
  CHECK(text.value() ==
        "Title: hefesto testbench tb corner tt\n"
        "Date: Thu Nov  5 14:30:00 2026\n"
        "Command: hefesto-0.0.1 ngspice-47-hefesto1\n"
        "Plotname: dc1\n"
        "Flags: real\n"
        "No. Variables: 2\n"
        "No. Points: 2\n"
        "Variables:\n"
        "\t0\tv(in)\tvoltage\n"
        "\t1\tv(out)\tvoltage\n"
        "Values:\n"
        " 0\t0.000000000000000e+00\n"
        "\t0.000000000000000e+00\n"
        "\n"
        " 1\t1.000000000000000e+00\n"
        "\t5.000000000000000e-01\n"
        "\n");
}

// M9 R11 (rows R11-SIM-1, R11-SIM-2): the parts of a raw file that
// ngspice's `write` fixes and Hefesto's `sim export` now copies.
TEST_CASE("Raw title in both forms", "[cap:simulation-analyses-and-results][req:Raw file format]") {
  CHECK(sim::raw_title("* SIM-ENG-01 deck: input/DIV.cir", true) == "* sim-eng-01 deck: input/div.cir");
  CHECK(sim::raw_title("* a \"Quoted Path\" B", true) == "* a  Quoted Path  b");
  CHECK(sim::raw_title(std::string{"* x\x01y\xc3"}, true) == "* x_y_");
  CHECK(sim::raw_title("* SIM-ENG-01 deck", false) == "SIM-ENG-01 deck");
  CHECK(sim::raw_title("**", false).empty());
}

TEST_CASE("Plot names, vector order and scale grid as ngspice writes them",
          "[cap:simulation-analyses-and-results][req:Raw file format]") {
  CHECK(sim::ngspice_plot_name("op1") == "Operating Point");
  CHECK(sim::ngspice_plot_name("tran2") == "Transient Analysis");
  CHECK(sim::ngspice_plot_name("ac1") == "AC Analysis");
  CHECK(sim::ngspice_plot_name("dc1") == "DC transfer characteristic");
  CHECK(sim::ngspice_plot_name("tf1") == "Transfer Function");
  CHECK(sim::ngspice_plot_name("noise1") == "Noise Spectral Density Curves");
  CHECK(sim::ngspice_plot_name("noise2") == "Integrated Noise");
  // Review fix: a second noise analysis's plots kept their own names.
  CHECK(sim::ngspice_plot_name("noise3") == "Noise Spectral Density Curves");
  CHECK(sim::ngspice_plot_name("noise4") == "Integrated Noise");
  CHECK(sim::ngspice_plot_name("noise10") == "Integrated Noise");
  CHECK(sim::ngspice_plot_name("Transient Analysis") == "Transient Analysis");
  CHECK(sim::ngspice_plot_name("tran") == "tran");
  std::vector<sim::Vector> v{real("time", "time", {0}), real("v2#branch", "current", {0}), real("out", "voltage", {0}),
                             real("n10", "voltage", {0}), real("n9", "voltage", {0}), real("b", "voltage", {0})};
  sim::sort_ngspice_order(v);
  std::vector<std::string> names;
  for (const sim::Vector& x : v) {
    names.push_back(x.name);
  }
  CHECK(names == std::vector<std::string>{"time", "b", "n9", "n10", "out", "v2#branch"});
  sim::RawWriteOptions options;
  options.binary = false;
  options.date = "d";
  options.ngspice_plot_names = true;
  options.scale_grid = 3;
  auto text = sim::render_raw({ac_plot()}, options);
  REQUIRE(text.ok());
  CHECK(text.value().find("Plotname: AC Analysis\n") != std::string::npos);
  CHECK(text.value().find("\t0\tfrequency\tfrequency grid=3\n") != std::string::npos);
}

TEST_CASE("Binary raw data is little-endian and round-trips, complex plots too",
          "[cap:simulation-analyses-and-results][req:Raw file format]") {
  const auto text = sim::render_raw({dc_plot(), ac_plot()}, fixed(true));
  REQUIRE(text.ok());
  const std::size_t data = text.value().find("Binary:\n") + 8;
  // The second value of the first point is v(out)[0] = 0; the first is v(in)[0] = 0;
  // the second point's first value 1.0 = 0x3FF0000000000000, little-endian.
  const unsigned char one[8] = {0, 0, 0, 0, 0, 0, 0xF0, 0x3F};
  CHECK(std::memcmp(text.value().data() + data + 16, one, 8) == 0);
  const auto plots = sim::parse_raw(text.value(), "result.raw");
  REQUIRE(plots.ok());
  REQUIRE(plots.value().size() == 2);
  CHECK(plots.value()[0].name == "dc1");
  CHECK(plots.value()[0].vectors[1].name == "v(out)");
  CHECK(plots.value()[0].vectors[1].real == std::vector<double>{0, 0.5});
  CHECK(plots.value()[1].vectors[1].complex);
  CHECK(plots.value()[1].vectors[1].imag == std::vector<double>{0, 0.5});
  // ASCII round trip, header lines in another order and an unknown one.
  std::string ascii = sim::render_raw({ac_plot()}, fixed(false)).value();
  ascii.replace(ascii.find("Plotname"), 0, "Option: something\n");
  const auto again = sim::parse_raw(ascii, "a.raw");
  REQUIRE(again.ok());
  CHECK(again.value()[0].vectors[1].real == std::vector<double>{-1, 0.5});
}

TEST_CASE("A malformed raw file names the line and the expected token",
          "[cap:simulation-analyses-and-results][req:Raw file import]") {
  const std::string text =
      "Title: t\nDate: d\nPlotname: p\nFlags: real\nNo. Variables: 1\nOption: x\nVariables:\n\t0\ttime\ttime\nBinary:\n";
  const auto plots = sim::parse_raw(text, "result.raw");
  REQUIRE_FALSE(plots.ok());
  CHECK(plots.error().code == "SIM-RESULT-001");
  CHECK(plots.error().text == "result.raw:7: expected \"No. Points:\"");
}

TEST_CASE("Truncated binary", "[cap:simulation-analyses-and-results][req:Raw file import]") {
  sim::Plot plot{"tran1", {real("time", "time", std::vector<double>(100, 1.0))}};
  std::string text = sim::render_raw({plot}, fixed(true)).value();
  text.resize(text.size() - 40 * 8);
  const auto plots = sim::parse_raw(text, "result.raw");
  REQUIRE_FALSE(plots.ok());
  CHECK(plots.error().code == "SIM-RESULT-002");
  CHECK(plots.error().text == "result.raw: binary data ends after point 60 of 100");
}

// Regression (fuzz_sim_raw crash 9eae3f21): a CR between the fields of a
// variable line was read as the variable's type; the writer put that type
// last on its line, where a reader drops a CR before the LF, so the written
// file had a variable line of two fields and did not read back.
TEST_CASE("A carriage return separates the fields of a variable line",
          "[cap:simulation-analyses-and-results][req:Raw file format]") {
  const std::string text =
      "Title: t\nPlotname: p\nFlags: real\nNo. Variables: 2\nNo. Points: 1\nVariables:\n"
      "\t0\tv(in)\t\r\tvoltage\n\t1\tv(out)\r\r\tvoltage\r\nValues:\n 0\t1\n\t2\n";
  const auto plots = sim::parse_raw(text, "cr.raw");
  REQUIRE(plots.ok());
  const sim::Plot& plot = plots.value()[0];
  REQUIRE(plot.vectors.size() == 2);
  CHECK(plot.vectors[0].name == "v(in)");
  CHECK(plot.vectors[0].type == "voltage");
  CHECK(plot.vectors[1].name == "v(out)");
  CHECK(plot.vectors[1].type == "voltage");
  const auto written = sim::render_raw({plot}, fixed(true));
  REQUIRE(written.ok());
  const auto again = sim::parse_raw(written.value(), "again.raw");
  REQUIRE(again.ok());
  REQUIRE(again.value()[0].vectors.size() == 2);
  CHECK(again.value()[0].vectors[1].real == std::vector<double>{2});
}

TEST_CASE("Raw import stays within the result budget before allocating",
          "[cap:simulation-analyses-and-results][req:Raw file import]") {
  const std::string text =
      "Title: t\nPlotname: p\nFlags: real\nNo. Variables: 1000\nNo. Points: 99999999999\nVariables:\n";
  const auto plots = sim::parse_raw(text, "huge.raw");
  REQUIRE_FALSE(plots.ok());
  CHECK(plots.error().code == "SIM-RESULT-003");
  // The budget counts the Vector, its name and type, and its values.
  sim::Plot small{"p", {real("time", "time", {0, 1, 2, 3})}};
  const std::string ok = sim::render_raw({small}, fixed(true)).value();
  const std::uint64_t need = sizeof(sim::Vector) + 4 + 4 + 32;
  CHECK(sim::parse_raw(ok, "r.raw", need).ok());
  CHECK(sim::parse_raw(ok, "r.raw", need - 1).error().code == "SIM-RESULT-003");
}

// Regression (M9 R2 review): only values were counted, so `No. Points: 0`
// let any number of variables through, each a Vector of about 100 bytes
// built from about 7 bytes of input.
TEST_CASE("Raw import counts each variable against the result budget, also with no points",
          "[cap:simulation-analyses-and-results][req:Raw file import]") {
  const std::string many =
      "Title: t\nPlotname: p\nFlags: real\nNo. Variables: 100000000\nNo. Points: 0\nVariables:\n";
  const auto plots = sim::parse_raw(many, "many.raw");
  REQUIRE_FALSE(plots.ok());
  CHECK(plots.error().code == "SIM-RESULT-003");
  CHECK(plots.error().text == "many.raw: 100000000 variables of 0 points exceed the result budget of 4294967296 bytes");
  // Long names are charged as they are read.
  const std::string names = "Title: t\nPlotname: p\nFlags: real\nNo. Variables: 2\nNo. Points: 0\nVariables:\n"
                            "\t0\ttime\ttime\n\t1\t" +
                            std::string(4096, 'n') + "\tvoltage\nValues:\n";
  const auto long_names = sim::parse_raw(names, "names.raw", 2 * sizeof(sim::Vector) + 4096);
  REQUIRE_FALSE(long_names.ok());
  CHECK(long_names.error().text == "names.raw: the names of 2 variables exceed the result budget of " +
                                       std::to_string(2 * sizeof(sim::Vector) + 4096) + " bytes");
  CHECK(sim::parse_raw(names, "names.raw", 2 * sizeof(sim::Vector) + 4096 + 15).ok());
}

TEST_CASE("ResultStore writes result.raw per job and imports it",
          "[cap:simulation-analyses-and-results][req:Result storage]") {
  platform::MemoryFileSystem files;
  REQUIRE(files.create_directories("/proj/simulations/tb").ok());
  const sim::ResultStore store{&files, "/proj/simulations/tb"};
  REQUIRE(store.write_raw("20261105-143000-tb-tt", dc_plot()).ok());
  CHECK(files.exists("/proj/simulations/tb/20261105-143000-tb-tt/result.raw"));
  const auto plot = store.read_raw("/proj/simulations/tb/20261105-143000-tb-tt/result.raw");
  REQUIRE(plot.ok());
  CHECK(plot.value().vectors[1].real == std::vector<double>{0, 0.5});
  REQUIRE(store.export_csv(dc_plot(), "/proj/out.csv").ok());
  CHECK(files.read("/proj/out.csv").value() == "v(in),v(out)\n0,0\n1,0.5\n");
  CHECK(sim::ResultStore{}.write_raw("j", dc_plot()).error().code == "SIM-RESULT-009");
}

// Regression (M9 R10 sim-bench overhead): the job store copied a job's
// vectors twice into Plots before rendering and appended the binary block a
// byte at a time; the borrowed-vectors path must give the same bytes.
TEST_CASE("A raw file rendered from borrowed vectors equals the Plot rendering",
          "[cap:simulation-analyses-and-results][req:Raw file format]") {
  const sim::Plot ac = ac_plot();
  for (const bool binary : {true, false}) {
    const auto from_plot = sim::render_raw({ac}, fixed(binary));
    const auto borrowed = sim::render_raw(ac.name, ac.vectors, fixed(binary));
    REQUIRE(from_plot.ok());
    REQUIRE(borrowed.ok());
    CHECK(borrowed.value() == from_plot.value());
  }
  // Point-major, little-endian, real then imaginary: the second point's
  // frequency is 1e4 = 0x40C3880000000000.
  const std::string text = sim::render_raw(ac.name, ac.vectors, fixed(true)).value();
  const std::size_t data = text.find("Binary:\n") + 8;
  CHECK(text.size() == data + 2 * 2 * 16);
  const unsigned char ten_k[8] = {0, 0, 0, 0, 0, 0x88, 0xC3, 0x40};
  CHECK(std::memcmp(text.data() + data + 32, ten_k, 8) == 0);
  CHECK(sim::render_raw("empty", {}, fixed(true)).error().code == "SIM-RESULT-004");
  platform::MemoryFileSystem files;
  const sim::ResultStore store{&files, "/proj/simulations/tb"};
  REQUIRE(store.write_raw("job1", ac.name, ac.vectors).ok());
  const std::string stored = files.read("/proj/simulations/tb/job1/result.raw").value();
  CHECK(stored.ends_with(text.substr(text.find("Variables:"))));  // the store's own Title and Date lines
}

// M9 R10 (sim-bench overhead): the binary block is filled in runs of points
// per vector; more points than one run, real and complex, must still be
// point-major with every value little-endian in its place.
TEST_CASE("Binary raw data stays point-major across the writer's point blocks",
          "[cap:simulation-analyses-and-results][req:Raw file format]") {
  constexpr std::size_t kPoints = 1000;  // several of the writer's runs, and a partial last one
  for (const bool complex : {false, true}) {
    std::vector<sim::Vector> vectors;
    for (std::size_t k = 0; k < 3; ++k) {
      sim::Vector v{k == 0 ? "time" : "n" + std::to_string(k), k == 0 ? "time" : "voltage", complex, {}, {}};
      for (std::size_t p = 0; p < kPoints; ++p) {
        v.real.push_back(static_cast<double>(p) + 0.25 * static_cast<double>(k));
        if (complex) {
          v.imag.push_back(-static_cast<double>(p * 10 + k));
        }
      }
      vectors.push_back(std::move(v));
    }
    const std::string text = sim::render_raw("tran1", vectors, fixed(true)).value();
    const std::size_t data = text.find("Binary:\n") + 8;
    const std::size_t width = complex ? 16 : 8;
    REQUIRE(text.size() == data + kPoints * 3 * width);
    for (const std::size_t p : {std::size_t{0}, std::size_t{255}, std::size_t{256}, std::size_t{999}}) {
      for (std::size_t k = 0; k < 3; ++k) {
        double got = 0;
        std::memcpy(&got, text.data() + data + (p * 3 + k) * width, 8);  // the hosts under test are little-endian
        CHECK(got == vectors[k].real[p]);
        if (complex) {
          std::memcpy(&got, text.data() + data + (p * 3 + k) * width + 8, 8);
          CHECK(got == vectors[k].imag[p]);
        }
      }
    }
    const auto plots = sim::parse_raw(text, "result.raw");
    REQUIRE(plots.ok());
    CHECK(plots.value()[0].vectors[2].real == vectors[2].real);
  }
}

namespace {

// 503 vectors of 1 000 points (~4 MB of binary data): the shape of the
// sim-bench rc1000 result, at a twentieth of its points.
std::vector<sim::Vector> ladder_vectors(std::size_t points) {
  std::vector<sim::Vector> vectors;
  for (std::size_t k = 0; k < 503; ++k) {
    sim::Vector v{k == 0 ? "time" : "n" + std::to_string(k), k == 0 ? "time" : "voltage", false, {}, {}};
    v.real.reserve(points);
    for (std::size_t p = 0; p < points; ++p) {
      v.real.push_back(static_cast<double>(p) * 1e-9 + static_cast<double>(k));
    }
    vectors.push_back(std::move(v));
  }
  return vectors;
}

constexpr std::size_t kLargestPiece = std::size_t{1} << 20U;  // raw_write.cpp kBlockBytes

// A file system that records how a file is written: whole (write_atomic) or
// streamed, and the largest streamed piece. Streams go to MemoryFileSystem.
class RecordingFileSystem final : public platform::FileSystem {
 public:
  platform::MemoryFileSystem base;
  std::size_t whole_writes = 0;
  std::size_t pieces = 0;
  std::size_t largest = 0;

  hefesto::diag::Outcome<std::string> read(const platform::Path& p) override { return base.read(p); }
  hefesto::diag::Status write_atomic(const platform::Path& p, std::string_view d) override {
    ++whole_writes;
    return base.write_atomic(p, d);
  }
  hefesto::diag::Status write_atomic_stream(const platform::Path& p, const platform::ChunkProducer& produce) override {
    std::string data;
    const bool ok = produce([&](std::string_view piece) {
      ++pieces;
      largest = std::max(largest, piece.size());
      data.append(piece);
      return true;
    });
    if (!ok) {
      return hefesto::diag::make("TEST", "refused");
    }
    return base.write_atomic(p, data);
  }
  hefesto::diag::Status append(const platform::Path& p, std::string_view d) override { return base.append(p, d); }
  bool exists(const platform::Path& p) override { return base.exists(p); }
  hefesto::diag::Outcome<std::uint64_t> size(const platform::Path& p) override { return base.size(p); }
  hefesto::diag::Outcome<std::vector<platform::Path>> list(const platform::Path& p) override { return base.list(p); }
  hefesto::diag::Status create_directories(const platform::Path& p) override { return base.create_directories(p); }
  hefesto::diag::Status rename(const platform::Path& f, const platform::Path& t) override { return base.rename(f, t); }
  hefesto::diag::Status remove(const platform::Path& p) override { return base.remove(p); }
};

}  // namespace

// M9 R10 (sim-bench, Q-SIM-32): the raw file is streamed in pieces of at
// most 1 MiB from one reused buffer; the bytes are render_raw's.
TEST_CASE("A streamed raw file equals the rendered one, in bounded pieces",
          "[cap:simulation-analyses-and-results][req:Raw file format]") {
  const std::vector<sim::Vector> vectors = ladder_vectors(1000);
  for (const bool binary : {true, false}) {
    std::string streamed;
    std::size_t pieces = 0;
    std::size_t largest = 0;
    const auto status = sim::stream_raw("tran1", vectors, fixed(binary), [&](std::string_view piece) {
      ++pieces;
      largest = std::max(largest, piece.size());
      streamed.append(piece);
      return true;
    });
    REQUIRE(status.ok());
    CHECK(streamed == sim::render_raw("tran1", vectors, fixed(binary)).value());
    CHECK(pieces > 3);
    CHECK(largest <= kLargestPiece + 64 * 1024);  // an ASCII piece ends after the point that passed 1 MiB
  }
  const sim::Plot ac = ac_plot();
  std::string small;
  REQUIRE(sim::stream_raw(ac.name, ac.vectors, fixed(true), [&](std::string_view piece) {
            small.append(piece);
            return true;
          }).ok());
  CHECK(small == sim::render_raw({ac}, fixed(true)).value());
  std::size_t calls = 0;
  const auto empty = sim::stream_raw("empty", {}, fixed(true), [&](std::string_view) {
    ++calls;
    return true;
  });
  CHECK(empty.error().code == "SIM-RESULT-004");
  CHECK(calls == 0);
  const auto refused = sim::stream_raw("tran1", vectors, fixed(true), [](std::string_view) { return false; });
  CHECK(refused.error().code == "SIM-RESULT-009");
}

// M9 R10 (sim-bench overhead): the next 1 MiB piece is transposed on a
// helper thread while the sink takes the current one. Every piece holds the
// right points (the ladder's 503 vectors make 260-point pieces), and a sink
// that refuses a piece ends the stream without waiting for the rest.
TEST_CASE("Binary raw pieces rendered ahead hold the right points",
          "[cap:simulation-analyses-and-results][req:Raw file format]") {
  const std::vector<sim::Vector> vectors = ladder_vectors(1000);
  std::string streamed;
  REQUIRE(sim::stream_raw("tran1", vectors, fixed(true), [&](std::string_view piece) {
            streamed.append(piece);
            return true;
          }).ok());
  const std::size_t data = streamed.find("Binary:\n") + 8;
  REQUIRE(streamed.size() == data + 1000 * vectors.size() * 8);
  for (const std::size_t p : {std::size_t{0}, std::size_t{259}, std::size_t{260}, std::size_t{520}, std::size_t{999}}) {
    for (const std::size_t k : {std::size_t{0}, std::size_t{1}, std::size_t{502}}) {
      double got = 0;
      std::memcpy(&got, streamed.data() + data + (p * vectors.size() + k) * 8, 8);  // little-endian hosts
      CHECK(got == vectors[k].real[p]);
    }
  }
  std::size_t taken = 0;
  const auto refused = sim::stream_raw("tran1", vectors, fixed(true), [&](std::string_view) { return ++taken < 3; });
  CHECK(refused.error().code == "SIM-RESULT-009");
  CHECK(taken == 3);  // the header, "Binary:", then the first piece is refused
}

// rc1000 overhead (Q-SIM-39): helper threads started once for the file
// transpose the binary pieces, a ring of buffers ahead at most, while the
// caller's thread hands each one to the sink in order (a thread per 1 MiB
// piece cost ~40 thread starts on the job's serial tail). The bytes are
// render_raw's whatever the sink's pace, and a sink that refuses a piece
// mid-way ends the stream at that piece.
TEST_CASE("Binary raw pieces come from helpers started once, in order, on the caller's thread",
          "[cap:simulation-analyses-and-results][req:Raw file format][cap:simulation-engine-embedding]"
          "[req:Crash containment on desktop]") {
  const std::vector<sim::Vector> vectors = ladder_vectors(5200);  // 20 pieces of 260 points
  const std::string rendered = sim::render_raw("tran1", vectors, fixed(true)).value();
  const std::thread::id caller = std::this_thread::get_id();
  for (const bool slow : {false, true}) {
    std::string streamed;
    std::size_t calls = 0;
    bool same_thread = true;
    REQUIRE(sim::stream_raw("tran1", vectors, fixed(true), [&](std::string_view piece) {
              same_thread = same_thread && std::this_thread::get_id() == caller;
              ++calls;
              if (slow) {
                std::this_thread::sleep_for(std::chrono::milliseconds{1});
              }
              streamed.append(piece);
              return true;
            }).ok());
    CHECK(streamed == rendered);
    CHECK(same_thread);
    CHECK(calls == 2 + 20);  // the header, "Binary:", then the 20 pieces
  }
  for (const std::size_t refuse_at : {std::size_t{3}, std::size_t{12}, std::size_t{22}}) {
    std::size_t calls = 0;
    const auto refused =
        sim::stream_raw("tran1", vectors, fixed(true), [&](std::string_view) { return ++calls < refuse_at; });
    CHECK(refused.error().code == "SIM-RESULT-009");
    CHECK(calls == refuse_at);
  }
}

// Regression (M9 R10 sim-bench, PR #190): ResultStore::write_raw rendered
// the whole result.raw (~40 MB for rc1000) into one string before writing
// it. It must stream: no whole-file write, no piece above 1 MiB.
TEST_CASE("ResultStore streams result.raw instead of buffering the whole file",
          "[cap:simulation-analyses-and-results][req:Result storage]") {
  RecordingFileSystem files;
  const sim::ResultStore store{&files, "/proj/simulations/tb"};
  const std::vector<sim::Vector> vectors = ladder_vectors(1000);
  REQUIRE(store.write_raw("job1", "tran1", vectors).ok());
  CHECK(files.whole_writes == 0);
  CHECK(files.pieces > 3);
  CHECK(files.largest <= kLargestPiece);
  const std::string stored = files.base.read("/proj/simulations/tb/job1/result.raw").value();
  sim::RawWriteOptions options;
  options.title = "job1";
  const std::string rendered = sim::render_raw("tran1", vectors, options).value();
  CHECK(stored.substr(stored.find("Plotname:")) == rendered.substr(rendered.find("Plotname:")));  // Date differs
  // A plot render_raw refuses writes nothing.
  CHECK(store.write_raw("job2", "empty", {}).error().code == "SIM-RESULT-004");
  CHECK_FALSE(files.base.exists("/proj/simulations/tb/job2"));
}

// Regression (M9 R2 review): the folder was `root / job` with an unchecked
// job id, so `../x` or an absolute id escaped the result store.
TEST_CASE("ResultStore refuses a job id that is not one path component",
          "[cap:simulation-analyses-and-results][req:Result storage]") {
  platform::MemoryFileSystem files;
  REQUIRE(files.create_directories("/proj/simulations/tb").ok());
  const sim::ResultStore store{&files, "/proj/simulations/tb"};
  for (const char* id : {"../../x", "/etc", "..", "a/b", "a\\b", ""}) {
    const auto written = store.write_raw(id, dc_plot());
    REQUIRE_FALSE(written.ok());
    CHECK(written.error().code == "SIM-RESULT-009");
  }
  CHECK_FALSE(files.exists("/proj/x"));
}

TEST_CASE("Transient CSV", "[cap:simulation-analyses-and-results][req:CSV export]") {
  const sim::Plot plot{"tran1", {real("time", "time", {0, 1e-9}), real("out", "voltage", {0, 0.632120558828558})}};
  const auto csv = sim::render_csv(plot);
  REQUIRE(csv.ok());
  CHECK(csv.value() == "time,v(out)\n0,0\n1.0000000000000001e-09,0.632120558828558\n");
}

TEST_CASE("AC dB/phase", "[cap:simulation-analyses-and-results][req:CSV export]") {
  sim::CsvOptions options;
  options.dbphase = true;
  const auto csv = sim::render_csv(ac_plot(), options);
  REQUIRE(csv.ok());
  CHECK(csv.value().starts_with("frequency,db(v(out)),ph(v(out))\n1000,0,180\n"));
  const auto reim = sim::render_csv(ac_plot());
  CHECK(reim.value().starts_with("frequency,re(v(out)),im(v(out))\n1000,-1,0\n"));
  // Quoting, a subset, and a vector shorter than the scale.
  const sim::Plot odd{"p", {real("time", "time", {0, 1}), real("a,b", "notype", {5}), real("c", "notype", {1, 2})}};
  sim::CsvOptions subset;
  subset.vectors = {"a,b"};
  CHECK(sim::render_csv(odd, subset).value() == "time,\"a,b\"\n0,5\n1,\n");
}

TEST_CASE("Triangle wave", "[cap:simulation-analyses-and-results][req:Waveform measurements]") {
  const sim::Plot plot{"p", {real("x", "notype", {0, 1, 2}), real("y", "notype", {0, 2, 0})}};
  const sim::ResultStore store;
  CHECK(store.measure_waveform(plot, {"cross", "y", {1, 1, 1}, {}, {}}).value() == 0.5);
  CHECK(store.measure_waveform(plot, {"cross", "y", {1, 1, -1}, {}, {}}).value() == 1.5);
  CHECK(store.measure_waveform(plot, {"avg", "y", {}, {}, {}}).value() == 1.0);
  CHECK(store.measure_waveform(plot, {"max", "y", {}, {}, {}}).value() == 2.0);
  CHECK(store.measure_waveform(plot, {"min", "y", {}, {}, {}}).value() == 0.0);
  CHECK(store.measure_waveform(plot, {"value_at", "y", {0.25}, {}, {}}).value() == 0.5);
  CHECK_THAT(store.measure_waveform(plot, {"rms", "y", {}, {}, {}}).value(), WithinRel(std::sqrt(4.0 / 3.0), 1e-12));
  CHECK(store.measure_waveform(plot, {"delay", "y", {1, 1, 1, 1, 1, -1}, {}, {}}).value() == 1.0);
  const auto none = store.measure_waveform(plot, {"cross", "y", {3, 1, 1}, {}, {}});
  REQUIRE_FALSE(none.ok());
  CHECK(none.error().code == "SIM-RESULT-007");
  CHECK(none.error().text == "no crossing of 3 (rise, k=1)");
  CHECK(store.measure_waveform(plot, {"value_at", "y", {5}, {}, {}}).error().code == "SIM-RESULT-006");
  CHECK(store.measure_waveform(plot, {"median", "y", {}, {}, {}}).error().code == "SIM-RESULT-008");
  CHECK(store.measure_waveform(plot, {"max", "z", {}, {}, {}}).error().code == "SIM-RESULT-005");
}

// Regression (M9 R2 review): value_at, avg and rms assumed an ascending
// scale, so a `.dc V1 1 0 -0.1` sweep failed them all; min and max did not
// give the x of the extreme the spec table asks for.
TEST_CASE("Measurements on a descending sweep, and the x of min and max",
          "[cap:simulation-analyses-and-results][req:Waveform measurements]") {
  const sim::Plot plot{"dc1", {real("v-sweep", "voltage", {2, 1, 0}), real("y", "notype", {0, 2, 0})}};
  const sim::ResultStore store;
  CHECK(store.measure_waveform(plot, {"value_at", "y", {1.75}, {}, {}}).value() == 0.5);
  CHECK(store.measure_waveform(plot, {"avg", "y", {}, {}, {}}).value() == 1.0);
  CHECK(store.measure_waveform(plot, {"avg", "y", {0.5, 1.5}, {}, {}}).value() == 1.5);
  CHECK_THAT(store.measure_waveform(plot, {"rms", "y", {}, {}, {}}).value(), WithinRel(std::sqrt(4.0 / 3.0), 1e-12));
  CHECK(store.measure_waveform(plot, {"value_at", "y", {3}, {}, {}}).error().text == "value_at 3 is outside [0, 2]");
  // cross keeps the sweep order: y rises first as the sweep goes from 2 to 1.
  CHECK(store.measure_waveform(plot, {"cross", "y", {1, 1, 1}, {}, {}}).value() == 1.5);
  const auto max = sim::measure_extreme(plot, {"max", "y", {}, {}, {}});
  REQUIRE(max.ok());
  CHECK(max.value().value == 2.0);
  CHECK(max.value().x == 1.0);
  const auto min = sim::measure_extreme(plot, {"min", "y", {}, {}, {}});
  CHECK(min.value().x == 2.0);  // the first x where it occurs
  CHECK(sim::measure_extreme(plot, {"avg", "y", {}, {}, {}}).error().code == "SIM-RESULT-006");
}

TEST_CASE("A sample equal to the level counts once, in the direction of the next differing sample",
          "[cap:simulation-analyses-and-results][req:Waveform measurements]") {
  const sim::Plot plot{"p", {real("x", "notype", {0, 1, 2, 3, 4, 5}), real("y", "notype", {0, 1, 1, 2, 1, 0})}};
  CHECK(sim::measure(plot, {"cross", "y", {1, 1, 1}, {}, {}}).value() == 1.0);
  CHECK(sim::measure(plot, {"cross", "y", {1, 1, -1}, {}, {}}).value() == 4.0);
  CHECK(sim::measure(plot, {"cross", "y", {1, 2, 0}, {}, {}}).value() == 4.0);
  // A touch is no crossing: y = 0 1 0 never crosses 1.
  const sim::Plot touch{"p", {real("x", "notype", {0, 1, 2}), real("y", "notype", {0, 1, 0})}};
  CHECK_FALSE(sim::measure(touch, {"cross", "y", {1, 1, 0}, {}, {}}).ok());
}

TEST_CASE("RC rise time", "[cap:simulation-analyses-and-results][req:Waveform measurements]") {
  std::vector<double> t;
  std::vector<double> y;
  for (int i = 0; i <= 10000; ++i) {
    t.push_back(i * 1e-12);
    y.push_back(1.0 - std::exp(-t.back() / 1e-9));
  }
  const sim::Plot plot{"tran1", {real("time", "time", t), real("out", "voltage", y)}};
  const auto rise = sim::measure(plot, {"risetime", "v(out)", {0, 1}, {}, {}});
  REQUIRE(rise.ok());
  CHECK_THAT(rise.value(), WithinAbs(1e-9 * std::log(9.0), 1e-12));
}

TEST_CASE("Complex measurements use the magnitude unless a part is given",
          "[cap:simulation-analyses-and-results][req:Waveform measurements]") {
  const sim::Plot plot = ac_plot();
  CHECK(sim::measure(plot, {"max", "v(out)", {}, {}, {}}).value() == 1.0);
  CHECK(sim::measure(plot, {"max", "v(out)", {}, std::string{"im"}, {}}).value() == 0.5);
  CHECK_THAT(sim::measure(plot, {"value_at", "v(out)", {1e3}, std::string{"ph"}, {}}).value(), WithinAbs(180, 1e-9));
}

TEST_CASE("Parse transient status", "[cap:simulation-analyses-and-results][req:Progress reporting]") {
  sim::ProgressTracker tracker{sim::analyses_of({"* t", ".tran 1n 10n", ".end"})};
  tracker.status("tran: 34.5%");
  CHECK_THAT(tracker.progress(), WithinAbs(0.345, 1e-12));
  tracker.status("tran", 20.0);  // never down within one analysis
  CHECK_THAT(tracker.progress(), WithinAbs(0.345, 1e-12));
  tracker.scale(5e-9);
  CHECK_THAT(tracker.progress(), WithinAbs(0.5, 1e-12));
  tracker.status("--ready--");
  CHECK(tracker.progress() == 1.0);
}

TEST_CASE("Two analyses", "[cap:simulation-analyses-and-results][req:Progress reporting]") {
  sim::ProgressTracker tracker{sim::analyses_of({"* t", ".op", ".tran 1n 10n 0", ".end"})};
  tracker.status("op");
  CHECK(tracker.progress() == 0.0);
  tracker.status("tran: 50.0%");
  CHECK(tracker.progress() == 0.75);
  tracker.status("shooting: 7");
  CHECK(tracker.iteration() == 7U);
  tracker.status("something else");
  CHECK(tracker.progress() == 0.75);
  CHECK(sim::analyses_of({"* t", ".control", "tran 1n 2n", ".endc", ".AC dec 10 1 1e9"}) ==
        std::vector<sim::AnalysisSpan>{{"ac", 0, 0}});
}

// M9 R7 (task 13.3): "Raw files in golden comparisons": two writes of the
// same plot on different days differ only in their `Date:` and `Command:`
// lines, which the golden comparison ignores; the data is little-endian.
TEST_CASE("Same run on another day", "[cap:simulation-analyses-and-results][req:Raw files in golden comparisons]") {
  sim::RawWriteOptions monday;
  monday.title = "tb";
  monday.date = "Mon Nov  2 10:00:00 2026";
  monday.command = "hefesto-0.0.1 ngspice-47-hefesto1";
  sim::RawWriteOptions tuesday = monday;
  tuesday.date = "Tue Nov  3 11:00:00 2026";
  tuesday.command = "hefesto-0.0.2 ngspice-47-hefesto2";
  const auto a = sim::render_raw({dc_plot()}, monday);
  const auto b = sim::render_raw({dc_plot()}, tuesday);
  REQUIRE(a.ok());
  REQUIRE(b.ok());
  CHECK(a.value() != b.value());
  const auto without_volatile = [](const std::string& raw) {
    std::string out;
    std::size_t start = 0;
    while (start < raw.size()) {
      std::size_t end = raw.find('\n', start);
      end = end == std::string::npos ? raw.size() : end + 1;
      const std::string_view line{raw.data() + start, end - start};
      if (!line.starts_with("Date:") && !line.starts_with("Command:")) {
        out.append(line);
      }
      start = end;
    }
    return out;
  };
  CHECK(without_volatile(a.value()) == without_volatile(b.value()));
  // The binary data after `Binary:` is little-endian: 1.0 is 00 .. f0 3f.
  const std::size_t data = a.value().find("Binary:\n");
  REQUIRE(data != std::string::npos);
  const std::string one{"\x00\x00\x00\x00\x00\x00\xf0\x3f", 8};
  CHECK(a.value().find(one, data) != std::string::npos);
}

// Regression (M9 R15, row R15-SIM-4): a device current that `savecurrents`
// saves was exported as `@m.xdut.m1000[ib]`; ngspice's `write` gives
// `i(@m.xdut.m1000[ib])` (SIM-RES-06, SIM-UI-04, SIM-UI-06).
TEST_CASE("Exported raw names wrap a device current in i()", "[cap:simulation-analyses-and-results][req:Raw file format]") {
  CHECK(sim::ngspice_write_name(sim::Vector{"@m.xdut.M1000[ib]", "current", false, {}, {}}) == "i(@m.xdut.m1000[ib])");
  CHECK(sim::ngspice_write_name(sim::Vector{"vdd#branch", "current", false, {}, {}}) == "i(vdd)");
  CHECK(sim::ngspice_write_name(sim::Vector{"i(vin)", "current", false, {}, {}}) == "i(vin)");
  CHECK(sim::ngspice_write_name(sim::Vector{"out", "voltage", false, {}, {}}) == "v(out)");
  CHECK(sim::ngspice_write_name(sim::Vector{"time", "time", false, {}, {}}) == "time");
}

// Regression (M9 R15, SIM-UI-04): a `savecurrents` device current that the
// device model cannot report (BSIM4 has no `is`, `ig` or `ib` parameter)
// keeps no points in ngspice's plot; ngspice's `write` lists it padded with
// zeros and ` dims=0`, where Hefesto refused the plot (SIM-RESULT-004).
TEST_CASE("A vector shorter than the plot is written padded with zeros",
          "[cap:simulation-analyses-and-results][req:Raw file format]") {
  const std::vector<sim::Vector> vectors{real("time", "time", {0, 1e-9, 2e-9}),
                                         real("@m.x1.m1[id]", "current", {1e-6, 2e-6, 3e-6}),
                                         real("@m.x1.m1[is]", "current", {})};
  const auto ascii = sim::render_raw("tran1", vectors, fixed(false));
  REQUIRE(ascii.ok());
  const std::string& text = ascii.value();
  CHECK(text.find("No. Points: 3\n") != std::string::npos);
  CHECK(text.find("\t1\t@m.x1.m1[id]\tcurrent\n") != std::string::npos);
  CHECK(text.find("\t2\t@m.x1.m1[is]\tcurrent dims=0\n") != std::string::npos);
  CHECK(text.ends_with(" 2\t2.000000000000000e-09\n\t3.000000000000000e-06\n\t0.000000000000000e+00\n\n"));

  const auto binary = sim::render_raw("tran1", vectors, fixed(true));
  REQUIRE(binary.ok());
  CHECK(binary.value().size() == binary.value().find("Binary:\n") + 8 + 3 * 3 * 8);
  const auto plots = sim::parse_raw(binary.value(), "result.raw");
  REQUIRE(plots.ok());
  REQUIRE(plots.value().front().vectors.size() == 3);
  CHECK(plots.value().front().vectors[2].real == std::vector<double>{0.0, 0.0, 0.0});

  CHECK(sim::check_raw_plot("tran1", vectors).ok());
  platform::MemoryFileSystem files;
  const sim::ResultStore store{&files, "/proj/simulations/tb"};
  CHECK(store.write_raw("job1", "tran1", vectors).ok());
  // A complex vector whose parts differ in length is still refused.
  const std::vector<sim::Vector> broken{sim::Vector{"frequency", "frequency", true, {1, 2}, {0}}};
  CHECK(sim::render_raw("ac1", broken, fixed(true)).error().code == "SIM-RESULT-004");
}
