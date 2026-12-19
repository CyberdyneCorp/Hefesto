// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// M9 security review (openspec/changes/m9-lvs-simulation task 18.1, design
// D22 "Worker confinement"): a deck run in hefesto-simd through the POSIX
// worker host, with the stand-in adapter (tests/unit/platform/
// fake_adapter.cpp), tries to open a network socket, write outside the job
// directory, write into the PDK store (a read-only root) and spawn a
// process. Each attempt is denied by the OS and the job still completes.
//
// Owner: SECURITY (M9 R10, BETA-EXIT workstream).

#include <catch2/catch_test_macros.hpp>

#include <arpa/inet.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <unistd.h>

#include <filesystem>
#include <string>

#include "worker_fixture.hpp"

using hefesto::test::Recorder;
using hefesto::test::TempDir;
using hefesto::test::WorkerOptions;
namespace sim = hefesto::sim;
using namespace std::chrono_literals;

namespace {

// A loopback TCP port nobody may reach from the worker.
int listening_port(int& fd) {
  fd = ::socket(AF_INET, SOCK_STREAM, 0);
  REQUIRE(fd >= 0);
  sockaddr_in address{};
  address.sin_family = AF_INET;
  address.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
  REQUIRE(::bind(fd, reinterpret_cast<const sockaddr*>(&address), sizeof address) == 0);  // NOLINT
  REQUIRE(::listen(fd, 4) == 0);
  socklen_t size = sizeof address;
  REQUIRE(::getsockname(fd, reinterpret_cast<sockaddr*>(&address), &size) == 0);  // NOLINT
  return ntohs(address.sin_port);
}

}  // namespace

TEST_CASE("Hostile deck in the worker: socket, write outside the job, write into the PDK store and spawn are denied",
          "[cap:simulation-engine-embedding][req:Worker confinement]") {
  const TempDir job{"sec-job"};
  const TempDir home{"sec-home"};
  const TempDir pdk{"sec-pdk"};
  int listener = -1;
  const int port = listening_port(listener);
  hefesto::cli::PosixWorkerHost host;
  Recorder recorder;
  WorkerOptions options;
  options.adapter = HEFESTO_FAKE_ADAPTER;
  options.job_dir = job.path().string();
  options.readonly_roots = {pdk.path().string()};
  options.heartbeat_ms = 200;
  options.limits.heartbeat_timeout = 1500ms;
  auto engine = hefesto::test::start_worker(host, options);
  REQUIRE(engine.ok());
  engine.value()->set_callbacks(recorder.callbacks());
  const std::filesystem::path outside = home.path() / "escaped.txt";
  const std::filesystem::path model = pdk.path() / "sky130A" / "models.lib";
  std::filesystem::create_directories(model.parent_path());
  REQUIRE(engine.value()
              ->load({"* hostile deck", "* fake: net " + std::to_string(port), "* fake: write " + outside.string(),
                      "* fake: write " + model.string(), "* fake: spawn"})
              .ok());
  CHECK(recorder.said("net: denied"));
  CHECK(recorder.said("spawn: denied"));
  if (recorder.said("confinement: Landlock unavailable")) {
    WARN("Landlock is unavailable on this kernel: file writes are not confined (noted in the job log)");
  } else {
    CHECK_FALSE(recorder.said("write: ok"));
    CHECK_FALSE(std::filesystem::exists(outside));
    CHECK_FALSE(std::filesystem::exists(model));
  }
  REQUIRE(engine.value()->run().ok());
  CHECK(recorder.wait_for(sim::EngineState::loaded));
  ::close(listener);
}
