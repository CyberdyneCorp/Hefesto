// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The batched frame writes of hefesto-simd (src/simd/ipc/frame_io.hpp,
// FrameBatch) and the buffered frame reads of the POSIX worker host
// (src/cli/worker_host_posix.hpp, FrameReader), over a pipe (M9 R10,
// sim-bench, PR #190). Owner: SIMD, PLATFORM.

#include <catch2/catch_test_macros.hpp>

#include <fcntl.h>
#include <unistd.h>

#include <array>
#include <atomic>
#include <chrono>
#include <future>
#include <cerrno>
#include <cstddef>
#include <span>
#include <string>
#include <thread>
#include <vector>

#include "ipc/frame_io.hpp"
#include "worker_host_posix.hpp"

namespace {

using hefesto::cli::FrameReader;
using hefesto::simd::FrameBatch;
using hefesto::simd::FrameWriter;

std::vector<std::byte> bytes(std::size_t size, char fill) {
  return std::vector<std::byte>(size, static_cast<std::byte>(fill));
}

struct Pipe {
  std::array<int, 2> fds{-1, -1};
  Pipe() { REQUIRE(::pipe(fds.data()) == 0); }
  Pipe(const Pipe&) = delete;
  Pipe& operator=(const Pipe&) = delete;
  ~Pipe() {
    close_write();
    if (fds[0] >= 0) {
      ::close(fds[0]);
    }
  }
  void close_write() {
    if (fds[1] >= 0) {
      ::close(fds[1]);
      fds[1] = -1;
    }
  }
  // True when nothing can be read now (the writer has written nothing yet).
  [[nodiscard]] bool empty() const {
    const int flags = ::fcntl(fds[0], F_GETFL);
    ::fcntl(fds[0], F_SETFL, flags | O_NONBLOCK);
    std::byte probe{};
    const ssize_t n = ::read(fds[0], &probe, 1);
    const bool nothing = n < 0 && errno == EAGAIN;  // EWOULDBLOCK is EAGAIN on Linux and macOS
    ::fcntl(fds[0], F_SETFL, flags);
    return nothing;
  }
};

std::vector<std::vector<std::byte>> read_all(FrameReader& reader, FrameReader::Result& last) {
  std::vector<std::vector<std::byte>> frames;
  std::span<const std::byte> frame;
  while ((last = reader.next(frame)) == FrameReader::Result::frame) {
    frames.emplace_back(frame.begin(), frame.end());
  }
  return frames;
}

}  // namespace

TEST_CASE("Gathered frames reach the reader whole and in order, a large one on its own",
          "[cap:simulation-engine-embedding][req:Crash containment on desktop]") {
  Pipe pipe;
  FrameWriter writer{pipe.fds[1]};
  FrameBatch batch{writer, 64};
  const std::vector<std::vector<std::byte>> sent{bytes(10, 'a'), bytes(20, 'b'), bytes(200, 'c'), bytes(5, 'd'),
                                                 bytes(30, 'e'), bytes(25, 'f')};
  const auto add = [&batch](const std::vector<std::byte>& body) {
    const std::array<std::span<const std::byte>, 1> parts{body};
    return batch.add(parts);
  };
  REQUIRE(add(sent[0]));
  REQUIRE(add(sent[1]));
  CHECK(pipe.empty());  // gathered, not written
  CHECK(batch.pending() == 4 + 10 + 4 + 20);
  REQUIRE(add(sent[2]));  // larger than the buffer: what was gathered, then it
  CHECK(batch.pending() == 0);
  REQUIRE(add(sent[3]));
  REQUIRE(add(sent[4]));
  REQUIRE(add(sent[5]));  // does not fit after the two before: they go first
  CHECK(batch.pending() == 4 + 25);
  REQUIRE(batch.flush());
  CHECK(batch.pending() == 0);
  pipe.close_write();

  FrameReader reader{pipe.fds[0], 1024, 48};  // smaller than the large frame
  FrameReader::Result last = FrameReader::Result::frame;
  CHECK(read_all(reader, last) == sent);
  CHECK(last == FrameReader::Result::end);
}

TEST_CASE("A frame of several parts is gathered as one body",
          "[cap:simulation-engine-embedding][req:Crash containment on desktop]") {
  Pipe pipe;
  FrameWriter writer{pipe.fds[1]};
  FrameBatch batch{writer};
  const std::vector<std::byte> header = bytes(3, 'h');
  const std::vector<std::byte> values = bytes(16, 'v');
  const std::array<std::span<const std::byte>, 3> parts{header, values, std::span<const std::byte>{}};
  REQUIRE(batch.add(parts));
  const std::array<std::span<const std::byte>, 4> too_many{header, values, values, values};
  CHECK_FALSE(batch.add(too_many));
  REQUIRE(batch.flush());
  pipe.close_write();

  std::vector<std::byte> body = header;
  body.insert(body.end(), values.begin(), values.end());
  FrameReader reader{pipe.fds[0], 1024};
  FrameReader::Result last = FrameReader::Result::frame;
  CHECK(read_all(reader, last) == std::vector<std::vector<std::byte>>{body});
  CHECK(last == FrameReader::Result::end);
}

TEST_CASE("Held frames go out ahead of the next written frame, on flush and when the buffer fills",
          "[cap:simulation-engine-embedding][req:Crash containment on desktop]") {
  Pipe pipe;
  FrameWriter writer{pipe.fds[1]};
  const std::vector<std::byte> line1 = bytes(7, 'a');
  const std::vector<std::byte> line2 = bytes(9, 'b');
  const std::vector<std::byte> reply = bytes(3, 'r');
  const std::vector<std::byte> line3 = bytes(5, 'c');
  REQUIRE(writer.hold(line1));
  REQUIRE(writer.hold(line2));
  CHECK(pipe.empty());  // held, not written
  CHECK(writer.held() == 4 + 7 + 4 + 9);
  REQUIRE(writer.write_body(reply));  // the held lines first, in order, then the reply
  CHECK(writer.held() == 0);
  REQUIRE(writer.hold(line3));
  CHECK(writer.held() == 4 + 5);
  REQUIRE(writer.flush());
  CHECK(writer.held() == 0);
  REQUIRE(writer.flush());  // nothing held: nothing written
  pipe.close_write();

  FrameReader reader{pipe.fds[0], 1024};
  FrameReader::Result last = FrameReader::Result::frame;
  CHECK(read_all(reader, last) == std::vector<std::vector<std::byte>>{line1, line2, reply, line3});
  CHECK(last == FrameReader::Result::end);
}

TEST_CASE("Held frames are written once they reach the held-bytes bound",
          "[cap:simulation-engine-embedding][req:Crash containment on desktop]") {
  Pipe pipe;
  FrameWriter writer{pipe.fds[1]};
  std::vector<std::vector<std::byte>> received;
  FrameReader::Result last = FrameReader::Result::frame;
  std::thread reader_thread{[&] {
    FrameReader reader{pipe.fds[0], FrameWriter::kHeldBytes};
    received = read_all(reader, last);
  }};
  const std::vector<std::byte> big = bytes(FrameWriter::kHeldBytes / 2, 'd');
  REQUIRE(writer.hold(big));
  CHECK(writer.held() == 4 + big.size());
  REQUIRE(writer.hold(big));  // past the bound: written without waiting for another frame
  CHECK(writer.held() == 0);
  pipe.close_write();
  reader_thread.join();
  CHECK(received == std::vector<std::vector<std::byte>>{big, big});
  CHECK(last == FrameReader::Result::end);
}

// Regression (PR #216, linux-tsan): the heartbeat thread's flush waited behind
// the engine thread's vector writes, and the beat after it waited again, so a
// large result on a slow host missed the 1.5 s heartbeat timeout of
// "a vector longer than one frame arrives in chunks". try_flush never waits.
TEST_CASE("try_flush returns at once while another thread is writing",
          "[cap:simulation-engine-embedding][req:Crash containment on desktop]") {
  Pipe pipe;
  FrameWriter writer{pipe.fds[1]};
  const std::vector<std::byte> big = bytes(std::size_t{4} << 20U, 'v');  // larger than any pipe buffer
  std::atomic<bool> writing{false};
  std::atomic<bool> wrote{false};
  std::thread engine{[&] {
    writing = true;
    wrote = writer.write_body(big);  // blocks in writev, holding the writer, until the pipe is read
  }};
  while (!writing) {
    std::this_thread::yield();
  }
  std::this_thread::sleep_for(std::chrono::milliseconds(50));  // inside the blocked writev
  auto flushed = std::async(std::launch::async, [&writer] { return writer.try_flush(); });
  const bool returned = flushed.wait_for(std::chrono::seconds(2)) == std::future_status::ready;
  std::vector<std::vector<std::byte>> received;
  FrameReader::Result last = FrameReader::Result::frame;
  std::thread reader_thread{[&] {
    FrameReader reader{pipe.fds[0], static_cast<std::uint32_t>(big.size())};
    received = read_all(reader, last);
  }};
  CHECK(returned);  // did not wait for the engine thread's write
  CHECK(flushed.get());
  engine.join();
  CHECK(wrote);
  pipe.close_write();
  reader_thread.join();
  CHECK(received == std::vector<std::vector<std::byte>>{big});
}

TEST_CASE("The frame reader reports empty and oversize frames, and a cut frame as the end",
          "[cap:hefesto-architecture][req:Long-lived worker processes]") {
  const auto feed = [](const std::vector<unsigned char>& raw, std::uint32_t limit, std::string& error) {
    Pipe pipe;
    REQUIRE(::write(pipe.fds[1], raw.data(), raw.size()) == static_cast<ssize_t>(raw.size()));
    pipe.close_write();
    FrameReader reader{pipe.fds[0], limit, 8};
    FrameReader::Result last = FrameReader::Result::frame;
    const auto frames = read_all(reader, last);
    error = reader.error();
    return std::make_pair(frames.size(), last);
  };
  std::string error;
  CHECK(feed({1, 0, 0, 0, 'x', 0, 0, 0, 0}, 100, error) == std::make_pair(std::size_t{1}, FrameReader::Result::error));
  CHECK(error == "empty frame");
  CHECK(feed({200, 0, 0, 0}, 100, error) == std::make_pair(std::size_t{0}, FrameReader::Result::error));
  CHECK(error == "oversize frame of 200 bytes (limit 100)");
  CHECK(feed({20, 0, 0, 0, 'a', 'b'}, 100, error) == std::make_pair(std::size_t{0}, FrameReader::Result::end));
  CHECK(feed({3, 0, 0, 0, 'a', 'b'}, 100, error) == std::make_pair(std::size_t{0}, FrameReader::Result::end));
  CHECK(feed({2, 0}, 100, error) == std::make_pair(std::size_t{0}, FrameReader::Result::end));
}
