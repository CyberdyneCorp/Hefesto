// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// RawStream (Q-SIM-40): a job's result.raw written while its run lasts,
// completed when the job is stored, or written whole when the point count
// the run's progress projected was wrong or the vectors changed.
//
// Owner: SIMRES.

#include <catch2/catch_test_macros.hpp>

#include <cstddef>
#include <map>
#include <memory>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "hefesto/platform/file_system.hpp"
#include "hefesto/sim/result/raw.hpp"
#include "hefesto/sim/result/raw_stream.hpp"
#include "hefesto/sim/result/result_store.hpp"

namespace platform = hefesto::platform;
namespace sim = hefesto::sim;

#define STREAM_TAGS "[cap:simulation-engine-embedding][req:Crash containment on desktop]"

namespace {

constexpr std::string_view kRoot = "/proj/sim";
constexpr std::string_view kRaw = "/proj/sim/job1/result.raw";
constexpr std::string_view kPart = "/proj/sim/job1/result.raw.part";

// `count` vectors of `points` points: the scale `time`, then voltages.
std::vector<sim::Vector> transient(std::size_t count, std::size_t points) {
  std::vector<sim::Vector> vectors;
  for (std::size_t k = 0; k < count; ++k) {
    sim::Vector v{k == 0 ? "time" : "n" + std::to_string(k), k == 0 ? "time" : "voltage", false, {}, {}};
    for (std::size_t p = 0; p < points; ++p) {
      v.real.push_back(static_cast<double>(p) * 1e-9 + static_cast<double>(k));
    }
    vectors.push_back(std::move(v));
  }
  return vectors;
}

// The first `points` points of each vector, as the engine holds them
// after a round.
std::vector<sim::Vector> prefix(const std::vector<sim::Vector>& vectors, std::size_t points) {
  std::vector<sim::Vector> out = vectors;
  for (sim::Vector& v : out) {
    v.real.resize(points);
  }
  return out;
}

std::string from_plotname(const std::string& raw) { return raw.substr(raw.find("Plotname:")); }

// MemoryFileSystem that counts whole-file writes per path and supports
// positioned writes (or not).
class CountingFileSystem final : public platform::FileSystem {
 public:
  explicit CountingFileSystem(bool positioned = true) : positioned_(positioned) {}

  platform::MemoryFileSystem base;
  std::map<std::string, int> streamed;  // write_atomic_stream calls per path
  int positioned_calls = 0;

  hefesto::diag::Outcome<std::string> read(const platform::Path& p) override { return base.read(p); }
  hefesto::diag::Status write_atomic(const platform::Path& p, std::string_view d) override {
    return base.write_atomic(p, d);
  }
  hefesto::diag::Status write_atomic_stream(const platform::Path& p, const platform::ChunkProducer& produce) override {
    ++streamed[p.generic_string()];
    return base.write_atomic_stream(p, produce);
  }
  hefesto::diag::Status write_at(const platform::Path& p, std::uint64_t offset, std::string_view d) override {
    ++positioned_calls;
    return base.write_at(p, offset, d);
  }
  [[nodiscard]] bool positioned_writes() const noexcept override { return positioned_; }
  hefesto::diag::Status append(const platform::Path& p, std::string_view d) override { return base.append(p, d); }
  bool exists(const platform::Path& p) override { return base.exists(p); }
  hefesto::diag::Outcome<std::uint64_t> size(const platform::Path& p) override { return base.size(p); }
  hefesto::diag::Outcome<std::vector<platform::Path>> list(const platform::Path& p) override { return base.list(p); }
  hefesto::diag::Status create_directories(const platform::Path& p) override { return base.create_directories(p); }
  hefesto::diag::Status rename(const platform::Path& f, const platform::Path& t) override { return base.rename(f, t); }
  hefesto::diag::Status remove(const platform::Path& p) override { return base.remove(p); }

 private:
  bool positioned_;
};

std::string tran_name(std::span<const sim::Vector> /*vectors*/) { return "tran1"; }

// The rounds of a run: after each, the points every vector holds and the
// fraction done the progress report gave.
struct Round {
  std::size_t points;
  double fraction;
};

void run_rounds(sim::RawStream& stream, const std::vector<sim::Vector>& final, const std::vector<Round>& rounds) {
  for (const Round& round : rounds) {
    const std::vector<sim::Vector> held = prefix(final, round.points);
    stream.points(held, round.points, round.fraction);
  }
}

// What ResultStore::write_raw writes without a stream.
std::string whole_file(const std::vector<sim::Vector>& vectors) {
  sim::RawWriteOptions options;
  options.title = "job1";
  return sim::render_raw("tran1", vectors, options).value();
}

}  // namespace

// Q-SIM-40: the points are in the part file as the rounds come, result.raw
// does not exist before the job is stored, and storing writes only the
// points after the last round, the header over the first one and the
// rename: the bytes are those of the file written whole, and no whole-file
// write of result.raw happens.
TEST_CASE("Result file written while the run lasts", STREAM_TAGS) {
  CountingFileSystem files;
  const sim::ResultStore store{&files, platform::Path{kRoot}};
  const std::vector<sim::Vector> final = transient(503, 1000);  // 1 000 points: 4 digits
  const std::shared_ptr<sim::RawStream> stream = store.open_raw_stream("job1", &tran_name);
  REQUIRE(stream != nullptr);
  run_rounds(*stream, final, {{150, 0.15}, {420, 0.42}, {900, 0.9}});
  CHECK(stream->written() == 900);
  CHECK_FALSE(files.exists(platform::Path{kRaw}));
  REQUIRE(files.exists(platform::Path{kPart}));
  const std::string part = files.read(platform::Path{kPart}).value();
  CHECK(part.find("No. Points: 1000\n") != std::string::npos);  // the projected count
  CHECK(part.size() == part.find("Binary:\n") + 8 + 900 * 503 * 8);

  REQUIRE(store.write_raw("job1", "tran1", final, stream.get()).ok());
  const std::string stored = files.read(platform::Path{kRaw}).value();
  CHECK(from_plotname(stored) == from_plotname(whole_file(final)));
  CHECK(stored.size() == whole_file(final).size());
  CHECK(files.streamed[std::string{kRaw}] == 0);  // completed, not written whole
  CHECK(files.positioned_calls == 1);             // the final header
  CHECK_FALSE(files.exists(platform::Path{kPart}));
}

// Regression test of the fallback: the point count projected at the first
// report had another digit count than the run's (header of another length),
// so the part file cannot be completed in place. It is removed and
// result.raw is written whole, byte for byte the same.
TEST_CASE("Result file written while the run lasts: a wrong point-count guess falls back to a whole write",
          STREAM_TAGS) {
  CountingFileSystem files;
  const sim::ResultStore store{&files, platform::Path{kRoot}};
  const std::vector<sim::Vector> final = transient(12, 1000);
  SECTION("guessed too few points") {
    const std::shared_ptr<sim::RawStream> stream = store.open_raw_stream("job1", &tran_name);
    run_rounds(*stream, final, {{150, 0.5}, {600, 0.9}});  // 300 projected: 3 digits, not 4
    REQUIRE(files.read(platform::Path{kPart}).value().find("No. Points: 300\n") != std::string::npos);
    REQUIRE(store.write_raw("job1", "tran1", final, stream.get()).ok());
  }
  SECTION("guessed too many points") {
    const std::shared_ptr<sim::RawStream> stream = store.open_raw_stream("job1", &tran_name);
    run_rounds(*stream, final, {{150, 0.01}});  // 15 000 projected: 5 digits
    REQUIRE(store.write_raw("job1", "tran1", final, stream.get()).ok());
  }
  const std::string stored = files.read(platform::Path{kRaw}).value();
  CHECK(from_plotname(stored) == from_plotname(whole_file(final)));
  CHECK(files.streamed[std::string{kRaw}] == 1);  // written whole
  CHECK_FALSE(files.exists(platform::Path{kPart}));
}

// Q-SIM-40: a header of the same length with another plot name (or flag,
// or variable list) than the one guessed does not complete the part file.
TEST_CASE("Result file written while the run lasts: another plot name falls back to a whole write", STREAM_TAGS) {
  CountingFileSystem files;
  const sim::ResultStore store{&files, platform::Path{kRoot}};
  const std::vector<sim::Vector> final = transient(12, 1000);
  const std::shared_ptr<sim::RawStream> stream = store.open_raw_stream("job1", &tran_name);
  run_rounds(*stream, final, {{150, 0.15}});
  REQUIRE(store.write_raw("job1", "tran2", final, stream.get()).ok());  // "tran2": same length
  sim::RawWriteOptions options;
  options.title = "job1";
  CHECK(from_plotname(files.read(platform::Path{kRaw}).value()) ==
        from_plotname(sim::render_raw("tran2", final, options).value()));
  CHECK(files.streamed[std::string{kRaw}] == 1);
  CHECK_FALSE(files.exists(platform::Path{kPart}));
}

// Q-SIM-40: what the engine reported is void once the vectors change under
// the stream: a new set (`points` 0: vectors_reset, a pause and resume),
// fewer points than written, or another number of vectors. The part file
// is removed at once and result.raw is written whole.
TEST_CASE("Result file written while the run lasts: a new set of vectors gives the stream up", STREAM_TAGS) {
  CountingFileSystem files;
  const sim::ResultStore store{&files, platform::Path{kRoot}};
  const std::vector<sim::Vector> final = transient(6, 400);
  const std::shared_ptr<sim::RawStream> stream = store.open_raw_stream("job1", &tran_name);
  run_rounds(*stream, final, {{100, 0.25}});
  REQUIRE(files.exists(platform::Path{kPart}));
  SECTION("a new set") { stream->points({}, 0, 0.0); }
  SECTION("fewer points") { run_rounds(*stream, final, {{50, 0.25}}); }
  SECTION("another number of vectors") {
    const std::vector<sim::Vector> more = prefix(transient(7, 400), 200);
    stream->points(more, 200, 0.5);
  }
  CHECK(stream->written() == 0);
  CHECK_FALSE(files.exists(platform::Path{kPart}));
  run_rounds(*stream, final, {{300, 0.75}});  // given up for good
  CHECK_FALSE(files.exists(platform::Path{kPart}));
  REQUIRE(store.write_raw("job1", "tran1", final, stream.get()).ok());
  CHECK(from_plotname(files.read(platform::Path{kRaw}).value()) == from_plotname(whole_file(final)));
  CHECK(files.streamed[std::string{kRaw}] == 1);
}

// Q-SIM-40: no stream without a fraction done (not a transient, or no
// progress report yet), without positioned writes, or for an unsafe job id;
// a stream that is never completed removes its part file.
TEST_CASE("Result file written while the run lasts: when there is no stream", STREAM_TAGS) {
  CountingFileSystem files;
  const sim::ResultStore store{&files, platform::Path{kRoot}};
  const std::vector<sim::Vector> final = transient(3, 50);
  {
    const std::shared_ptr<sim::RawStream> stream = store.open_raw_stream("job1", &tran_name);
    run_rounds(*stream, final, {{10, 0.0}, {20, 1.0}});
    CHECK_FALSE(files.exists(platform::Path{kPart}));
    run_rounds(*stream, final, {{30, 0.6}});
    CHECK(files.exists(platform::Path{kPart}));
  }
  CHECK_FALSE(files.exists(platform::Path{kPart}));  // never completed: removed
  CountingFileSystem whole{false};
  CHECK(sim::ResultStore{&whole, platform::Path{kRoot}}.open_raw_stream("job1", &tran_name) == nullptr);
  CHECK(store.open_raw_stream("../x", &tran_name) == nullptr);
  CHECK(sim::ResultStore{}.open_raw_stream("job1", &tran_name) == nullptr);
  // A stream that never started leaves write_raw as it was.
  const std::shared_ptr<sim::RawStream> idle = store.open_raw_stream("job1", &tran_name);
  REQUIRE(store.write_raw("job1", "tran1", final, idle.get()).ok());
  CHECK(from_plotname(files.read(platform::Path{kRaw}).value()) == from_plotname(whole_file(final)));
}

// Q-SIM-40: complex vectors are streamed as two values per point, as
// render_raw writes them.
TEST_CASE("Result file written while the run lasts: complex values", STREAM_TAGS) {
  CountingFileSystem files;
  const sim::ResultStore store{&files, platform::Path{kRoot}};
  std::vector<sim::Vector> final = transient(4, 300);
  final[2].complex = true;
  for (std::size_t p = 0; p < 300; ++p) {
    final[2].imag.push_back(-static_cast<double>(p));
  }
  const std::shared_ptr<sim::RawStream> stream = store.open_raw_stream("job1", &tran_name);
  std::vector<sim::Vector> held = prefix(final, 120);
  held[2].imag.resize(120);
  stream->points(held, 120, 0.4);
  REQUIRE(store.write_raw("job1", "tran1", final, stream.get()).ok());
  CHECK(from_plotname(files.read(platform::Path{kRaw}).value()) == from_plotname(whole_file(final)));
  CHECK(files.streamed[std::string{kRaw}] == 0);
}

// M9 R15 (SIM-UI-04): a plot whose final vectors differ in length is
// written padded (raw.hpp); the part file, streamed while every vector had
// one length, is not completed with it but replaced by the whole write.
TEST_CASE("Result file written while the run lasts: a vector shorter at the end falls back to a whole write",
          STREAM_TAGS) {
  CountingFileSystem files;
  const sim::ResultStore store{&files, platform::Path{kRoot}};
  std::vector<sim::Vector> final = transient(4, 400);
  const std::shared_ptr<sim::RawStream> stream = store.open_raw_stream("job1", &tran_name);
  run_rounds(*stream, final, {{100, 0.25}});
  REQUIRE(files.exists(platform::Path{kPart}));
  final[2].real.resize(200);
  REQUIRE(store.write_raw("job1", "tran1", final, stream.get()).ok());
  CHECK(from_plotname(files.read(platform::Path{kRaw}).value()) == from_plotname(whole_file(final)));
  CHECK(files.streamed[std::string{kRaw}] == 1);  // written whole
  CHECK_FALSE(files.exists(platform::Path{kPart}));
}
