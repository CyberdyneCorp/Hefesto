// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The IPC server of hefesto-simd (openspec/changes/m9-lvs-simulation design
// D9 "Worker", D10; capability simulation-engine-embedding "Crash
// containment on desktop", "Worker channel limits", "Engine threading
// model", "Single engine instance per address space").
//
// Three threads:
//   - the reader (the caller of run()) decodes frames from standard input
//     and queues load and cmd requests;
//   - the engine thread makes every call into the adapter, in order, and
//     after a run ends sends the vectors and then the new state;
//   - the heartbeat thread writes a beat every interval and never touches
//     the engine, so a long deck load or analysis cannot stop it; between
//     beats it writes the held job-log lines every kHeldOutputDelay.
//
// Job-log lines (the adapter's on_output) are held by the FrameWriter and go
// out ahead of the next frame of any kind, so a burst of lines is one write
// and every frame keeps its order.
//
// Reuse between jobs: `reset` (and a load that follows a loaded job without
// one) clears the circuit and every plot; the first load frame's init
// commands and `setseed <seed>` are sent before the deck.
//
// Streamed points (the adapter's on_data, ABI 2) are decimated: at most one
// point per kDataInterval is sent as a `data` event, in frames of at most
// frames::kMaxDataValues values; the stored results come from the final
// vectors, so a skipped point loses nothing.
//
// Result vectors while a transient runs (ABI 3, protocol 2, Q-SIM-33): at
// each progress report of `tran` the engine thread sends the points the
// adapter's stored_vectors reports (a prefix of the final vectors), and after
// the run only the rest, so most of a large result crosses the pipe while
// the analysis goes on instead of after it. The chunks of one send are
// gathered into whole-frame writes of up to 1 MiB (FrameBatch).
//
// Every plot of a run (ABI 4, protocol 3, M9 R13): the final send holds every
// plot the run created, oldest first, and each chunk names its plot; what was
// streamed is voided only when the final send does not start with its plot.
//
// Exit statuses: 0 quit or end of input, 3 engine fault, 5 protocol error.
//
// Owner: SIMD.

#pragma once

#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <deque>
#include <functional>
#include <mutex>
#include <string>
#include <unordered_map>
#include <vector>

#include "abi/hefesto_engine_v1.h"
#include "ipc/frame_io.hpp"

namespace hefesto::simd {

/// What the current run has sent of its vectors (Q-SIM-33): their plot and
/// the values sent of each vector, by plot and name (protocol 3).
struct SentVectors {
  std::string plot;
  std::unordered_map<std::string, std::size_t> values;
};

inline constexpr int kExitOk = 0;
inline constexpr int kExitFault = 3;
inline constexpr int kExitStartup = 4;
inline constexpr int kExitProtocol = 5;
/// The shortest time between two forwarded data points (100 per second).
inline constexpr std::chrono::milliseconds kDataInterval{10};
/// The longest a job-log line waits in FrameWriter's held frames before the
/// heartbeat thread writes it (sim-bench sweep: ngspice prints ~500 lines
/// at each transient's start, which went out as one write each).
inline constexpr std::chrono::milliseconds kHeldOutputDelay{50};

class Server {
 public:
  /// `live_data` false (hefesto-simd --no-live-data): the engine gets no
  /// on_data callback, so no `data` event is sent (M9 R10, sim-bench).
  Server(const hefesto_engine_api& api, FrameWriter& out, std::chrono::milliseconds heartbeat, bool live_data = true);
  Server(const Server&) = delete;
  Server& operator=(const Server&) = delete;
  ~Server();

  /// Creates the engine, says hello (with `notes` as job-log lines), serves
  /// frames from `in_fd` and returns the exit status.
  int run(int in_fd, const std::vector<std::string>& notes);

 private:
  using Task = std::function<void()>;

  static void on_output(void* user, const char* text, std::size_t size, int is_error);
  static void on_progress(void* user, const char* status, std::size_t size, double point);
  static void on_state(void* user, int state);
  static void on_data(void* user, const hefesto_engine_value* values, std::size_t count);

  void post(Task task);
  void engine_loop();
  void heartbeat_loop();
  bool dispatch(const std::vector<std::byte>& body);

  void handle_load(sim::frames::Load chunk);
  void handle_command(sim::frames::Command command);
  void finish_run(int state);
  void send_vectors();
  void send_stored_vectors();
  void reply(std::uint8_t request, int status);
  void fault();
  void clear_if_loaded();

  const hefesto_engine_api& api_;
  FrameWriter& out_;
  FrameBatch batch_;  // the engine thread's vector frames (send_vectors, send_stored_vectors)
  std::chrono::milliseconds heartbeat_;
  bool live_data_;
  hefesto_engine* engine_ = nullptr;

  std::mutex mutex_;
  std::condition_variable wake_;
  std::deque<Task> tasks_;
  bool stopping_ = false;

  std::atomic<bool> stream_pending_{false};  // a send_stored_vectors task is queued

  std::mutex data_mutex_;
  std::chrono::steady_clock::time_point last_data_{};  // under data_mutex_

  // Engine thread only.
  bool loaded_ = false;
  std::vector<std::string> pending_lines_;
  bool loading_ = false;
  SentVectors sent_;
};

}  // namespace hefesto::simd
