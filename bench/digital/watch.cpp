// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The run watcher workload (design D18 "Run watcher on a live run"): a
// RunWatcher polls the run directory every --poll-ms (250 ms, the desktop
// job host's period) while the fake librelane (tools/golden/fake_librelane)
// grows it, until the --until file exists. Measured:
//   - cpu_fraction: the thread CPU time spent in poll() over the wall time
//     (D18: <= 1 % of one core); process_cpu_fraction for information;
//   - latency_ms: for each step whose state_out.json appeared, the time from
//     the file's modification time to the poll that counted it finished
//     (D18: <= 500 ms from state_out.json to the UI; the UI update itself
//     is the shell's and is not included).
//
// Owner: PERF.

#include <sys/stat.h>

#include <algorithm>
#include <chrono>
#include <ctime>
#include <filesystem>
#include <optional>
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

/// Seconds since the epoch of a file's modification time; nullopt when absent.
std::optional<double> mtime_seconds(const fs::path& path) {
  struct stat st{};
  if (stat(path.c_str(), &st) != 0) {
    return std::nullopt;
  }
#if defined(__APPLE__)
  const timespec t = st.st_mtimespec;
#else
  const timespec t = st.st_mtim;
#endif
  return static_cast<double>(t.tv_sec) + static_cast<double>(t.tv_nsec) * 1e-9;
}

double now_seconds() {
  return std::chrono::duration<double>(std::chrono::system_clock::now().time_since_epoch()).count();
}

/// The latencies of the state_out.json files not seen before (outside the
/// timed poll: the watcher itself never lists them).
void new_latencies(const fs::path& run_dir, std::set<std::string>& seen, std::vector<double>& out) {
  std::error_code ec;
  const double now = now_seconds();
  for (const auto& entry : fs::directory_iterator{run_dir, ec}) {
    const std::string name = entry.path().filename().string();
    if (seen.count(name) != 0 || !entry.is_directory(ec)) {
      continue;
    }
    if (const auto modified = mtime_seconds(entry.path() / "state_out.json")) {
      seen.insert(name);
      out.push_back(std::max(0.0, now - *modified) * 1000.0);
    }
  }
}

json latency_report(std::vector<double> ms) {
  json j;
  j["count"] = ms.size();
  std::sort(ms.begin(), ms.end());
  j["max"] = ms.empty() ? 0.0 : ms.back();
  j["median"] = ms.empty() ? 0.0 : ms[ms.size() / 2];
  j["p95"] = ms.empty() ? 0.0 : ms[std::min(ms.size() - 1, ms.size() * 95 / 100)];
  return j;
}

}  // namespace

json watch_run(const Options& o) {
  platform::LocalFileSystem files;
  digital::run::SystemPacer pacer;
  const fs::path run_dir{o.input};
  digital::run::RunWatcher watcher{files, pacer, run_dir, digital::run::bundled_steps("3.0.17", "Classic")};
  std::set<std::string> seen;
  std::vector<double> latencies;
  double poll_cpu = 0.0;
  std::size_t polls = 0;
  std::size_t finished = 0;
  const auto start = std::chrono::steady_clock::now();
  const double process_start = process_cpu_seconds();
  const auto deadline = start + std::chrono::seconds{o.max_seconds};
  bool last = false;
  while (!last && std::chrono::steady_clock::now() < deadline) {
    last = fs::exists(fs::path{o.until});  // one more poll after the run ended
    const double before = thread_cpu_seconds();
    const digital::run::WatchUpdate update = watcher.poll();
    poll_cpu += thread_cpu_seconds() - before;
    ++polls;
    if (update.progress.finished != finished) {
      finished = update.progress.finished;
      new_latencies(run_dir, seen, latencies);
    }
    if (!last) {
      std::this_thread::sleep_for(std::chrono::milliseconds{o.poll_ms});
    }
  }
  const double wall = std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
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
