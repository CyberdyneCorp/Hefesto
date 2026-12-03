// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// A run over an in-memory file system and a fixed clock, with fake item
// evaluators (tapeout/signoff/run tests).
//
// Owner: MODEL.

#pragma once

#include <chrono>
#include <functional>
#include <map>
#include <memory>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

#include "hefesto/platform/clock.hpp"
#include "hefesto/platform/file_system.hpp"
#include "hefesto/tapeout/signoff/run/order.hpp"
#include "hefesto/tapeout/signoff/run/run.hpp"

namespace signoff_test {

namespace so = hefesto::tapeout::signoff;
namespace platform = hefesto::platform;

/// 2026-12-02T10:20:30Z.
inline std::chrono::system_clock::time_point fixed_time() {
  return std::chrono::system_clock::time_point{std::chrono::seconds{1'796'206'830}};
}

struct RunFixture {
  platform::MemoryFileSystem files;
  platform::FixedClock clock{fixed_time()};
  so::RunContext context{files, clock};
  so::RunRequest request;
  std::vector<std::string> evaluated;

  RunFixture() {
    request.input = "/proj/top.gds";
    request.out_base = "/proj/signoff";
    request.profile.id = "test";
    request.profile.version = 1;
    request.profile.pdk.family = "sky130";
    request.pdk = so::PdkPin{"sky130", "sky130A", "0fe599b2"};
    context.hefesto_version = "0.0.1";
    (void)files.create_directories("/proj");
    (void)files.write_atomic("/proj/top.gds", "GDS bytes");
  }

  /// Every default item passes, except those in `results`.
  void evaluators(std::map<std::string, so::Result> results = {}) {
    for (const auto& spec : so::default_checks()) {
      const std::string id = spec.id;
      const so::Result result = results.count(id) != 0 ? results.at(id) : so::Result::pass;
      context.evaluators[std::string{so::item_kind(id)}] = [this, id, result](so::ItemContext& item) {
        evaluated.push_back(item.spec.id);
        so::ItemOutcome outcome;
        outcome.result = result;
        if (result == so::Result::fail) {
          outcome.messages.push_back(so::Message{"TEST-ITEM-001", id + " failed", std::nullopt});
        }
        clock.advance(std::chrono::milliseconds{5});
        return outcome;
      };
    }
  }

  [[nodiscard]] const so::ItemResult& item(const so::RunResult& run, std::string_view id) const {
    for (const auto& i : run.items) {
      if (i.id == id) {
        return i;
      }
    }
    throw std::runtime_error("no item " + std::string{id});
  }
};

}  // namespace signoff_test
