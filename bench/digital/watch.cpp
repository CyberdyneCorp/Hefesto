// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The run watcher workload (design D18 "Run watcher on a live run"): a
// RunWatcher polls the run directory every --poll-ms (250 ms, the desktop
// job host's period) while the fake librelane (tools/golden/fake_librelane)
// grows it, until the --until file exists. Measured:
//   - cpu_fraction: the thread CPU time spent in poll() over the wall time
//     (D18: <= 1 % of one core); process_cpu_fraction for information (it
//     includes the sampler below);
//   - latency_ms: for each step, the time from the moment its state_out.json
//     appeared (a sampler thread lists the run directory every 5 ms; the
//     fake replays fixture files whose modification times are old) to the
//     poll that counted the step finished (D18: <= 500 ms from
//     state_out.json to the UI; the UI update itself is the shell's).
//
// Owner: PERF.

#include <algorithm>
#include <atomic>
#include <chrono>
#include <ctime>
#include <filesystem>
#include <map>
#include <mutex>
#include <set>
#include <string>
#include <thread>
#include <vector>

#include "hefesto/digital/run/host.hpp"
#include "hefesto/digital/run/progress.hpp"
#include "hefesto/platform/file_system.hpp"
#include "workloads.hpp"

namespace hefesto::bench_digital {

namespace {

using nlohmann::json;
namespace fs = std::filesystem;
using Clock = std::chrono::steady_clock;

double thread_cpu_seconds() {
  timespec ts{};
  (void)clock_gettime(CLOCK_THREAD_CPUTIME_ID, &ts);
  return static_cast<double>(ts.tv_sec) + static_cast<double>(ts.tv_nsec) * 1e-9;
}

double process_cpu_seconds() {
  timespec ts{};
  (void)clock_gettime(CLOCK_PROCESS_CPUTIME_ID, &ts);
  return static_cast<double>(ts.tv_sec) + static_cast<double>(ts.tv_nsec) * 1e-9;
}

/// When each step folder's state_out.json first appeared (5 ms resolution).
class Sampler {
 public:
  explicit Sampler(fs::path run_dir) : run_dir_(std::move(run_dir)), thread_([this] { loop(); }) {}
  Sampler(const Sampler&) = delete;
  Sampler& operator=(const Sampler&) = delete;
  ~Sampler() {
    stop_ = true;
    thread_.join();
  }

  /// The steps that appeared and were not taken yet.
  std::map<std::string, Clock::time_point> take_new() {
    std::lock_guard lock{mutex_};
    std::map<std::string, Clock::time_point> out;
    for (const auto& [name, at] : seen_) {
      if (taken_.insert(name).second) {
        out.emplace(name, at);
      }
    }
    return out;
  }

 private:
  void scan() {
    std::error_code ec;
    for (const auto& entry : fs::directory_iterator{run_dir_, ec}) {
      const std::string name = entry.path().filename().string();
      std::lock_guard lock{mutex_};
      if (seen_.count(name) == 0 && fs::exists(entry.path() / "state_out.json", ec)) {
        seen_.emplace(name, Clock::now());
      }
    }
  }

  void loop() {
    while (!stop_) {
      scan();
      std::this_thread::sleep_for(std::chrono::milliseconds{5});
    }
  }

  fs::path run_dir_;
  std::mutex mutex_;
  std::map<std::string, Clock::time_point> seen_;
  std::set<std::string> taken_;
  std::atomic<bool> stop_{false};
  std::thread thread_;
};

json latency_report(std::vector<double> ms) {
  json j;
  j["count"] = ms.size();
  std::sort(ms.begin(), ms.end());
  j["max"] = ms.empty() ? 0.0 : ms.back();
  j["median"] = ms.empty() ? 0.0 : ms[ms.size() / 2];
  j["p95"] = ms.empty() ? 0.0 : ms[std::min(ms.size() - 1, ms.size() * 95 / 100)];
  return j;
}

/// The latencies of the steps the sampler saw before this poll counted them.
void add_latencies(Sampler& sampler, Clock::time_point counted, std::vector<double>& out) {
  for (const auto& [name, appeared] : sampler.take_new()) {
    (void)name;
    out.push_back(std::max(0.0, std::chrono::duration<double, std::milli>(counted - appeared).count()));
  }
}

}  // namespace

json watch_run(const Options& o) {
  platform::LocalFileSystem files;
  digital::run::SystemPacer pacer;
  const fs::path run_dir{o.input};
  digital::run::RunWatcher watcher{files, pacer, run_dir, digital::run::bundled_steps("3.0.17", "Classic")};
  Sampler sampler{run_dir};
  std::vector<double> latencies;
  double poll_cpu = 0.0;
  std::size_t polls = 0;
  std::size_t finished = 0;
  const auto start = Clock::now();
  const double process_start = process_cpu_seconds();
  const auto deadline = start + std::chrono::seconds{o.max_seconds};
  bool last = false;
  while (!last && Clock::now() < deadline) {
    last = fs::exists(fs::path{o.until});  // one more poll after the run ended
    const double before = thread_cpu_seconds();
    const digital::run::WatchUpdate update = watcher.poll();
    poll_cpu += thread_cpu_seconds() - before;
    ++polls;
    if (update.progress.finished != finished) {
      finished = update.progress.finished;
      add_latencies(sampler, Clock::now(), latencies);
    }
    if (!last) {
      std::this_thread::sleep_for(std::chrono::milliseconds{o.poll_ms});
    }
  }
  const double wall = std::chrono::duration<double>(Clock::now() - start).count();
  json j;
  j["seconds"] = timing({wall});
  j["items"] = finished;
  j["polls"] = polls;
  j["poll_cpu_s"] = poll_cpu;
  j["cpu_fraction"] = wall > 0.0 ? poll_cpu / wall : 0.0;
  j["process_cpu_fraction"] = wall > 0.0 ? (process_cpu_seconds() - process_start) / wall : 0.0;
  j["latency_ms"] = latency_report(std::move(latencies));
  j["ended"] = last;
  return j;
}

}  // namespace hefesto::bench_digital
