// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// hefesto-bench-digital: the in-process workloads of the digital-flow
// benchmark (openspec/changes/m10-digital-flow design D18, task 15.1;
// workloads.hpp lists them). bench/digital/digital_bench.py generates the
// inputs and runs one workload per process, so each peak resident set is
// its own.
//
//   hefesto-bench-digital --workload NAME --input PATH [--repeat N] [--until FILE]
//                         [--poll-ms N] [--max-seconds N] [--json FILE]
//
// Exit status: 0 when the workload ran, 1 when it reported an error, 2 on a
// usage error.
//
// Owner: PERF.

#include <algorithm>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <optional>
#include <string_view>

#include "workloads.hpp"

namespace {

namespace bench = hefesto::bench_digital;

void usage() {
  std::cerr << "usage: hefesto-bench-digital --workload NAME --input PATH [--repeat N] [--until FILE]\n"
               "                             [--poll-ms N] [--max-seconds N] [--json FILE]\n";
}

bool apply_option(bench::Options& o, std::string_view flag, const char* value) {
  if (flag == "--workload") {
    o.workload = value;
  } else if (flag == "--input") {
    o.input = value;
  } else if (flag == "--until") {
    o.until = value;
  } else if (flag == "--repeat") {
    o.repeat = std::max(1, std::atoi(value));
  } else if (flag == "--poll-ms") {
    o.poll_ms = std::max(1, std::atoi(value));
  } else if (flag == "--max-seconds") {
    o.max_seconds = std::max(1, std::atoi(value));
  } else if (flag == "--json") {
    o.json_path = value;
  } else {
    return false;
  }
  return true;
}

std::optional<bench::Options> parse(int argc, char** argv) {
  bench::Options o;
  for (int i = 1; i < argc; i += 2) {
    if (i + 1 >= argc || !apply_option(o, argv[i], argv[i + 1])) {
      return std::nullopt;
    }
  }
  if (o.workload.empty() || o.input.empty() || (o.workload == "watch" && o.until.empty())) {
    return std::nullopt;
  }
  return o;
}

}  // namespace

int main(int argc, char** argv) {
  const auto options = parse(argc, argv);
  if (!options) {
    usage();
    return 2;
  }
  const nlohmann::json report = bench::run_workload(*options);
  const std::string text = report.dump(2);
  if (!options->json_path.empty()) {
    std::ofstream{options->json_path} << text << '\n';
  }
  std::cout << text << '\n';
  return report.contains("error") ? 1 : 0;
}
