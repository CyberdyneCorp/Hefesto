// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Shared helpers of the round-2 sign-off tests (LAYERS, ENGINE, KLAYOUT,
// PROVIDERS, PINS, WAIVE, CMD): a run over an in-memory file system with
// the default evaluator table, and small builders.
//
// Owner: CMD (shared by the round-2 workstreams of m13-tapeout-signoff).

#pragma once

#include <chrono>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

#include "hefesto/platform/clock.hpp"
#include "hefesto/platform/file_system.hpp"
#include "hefesto/tapeout/signoff/cmd/command.hpp"
#include "hefesto/tapeout/signoff/run/run.hpp"
#include "structure/structure_fixture.hpp"

namespace signoff_test {

namespace so = hefesto::tapeout::signoff;
namespace platform = hefesto::platform;

inline std::string text_of(const Bytes& bytes) {
  return std::string{reinterpret_cast<const char*>(bytes.data()), bytes.size()};  // NOLINT(*-reinterpret-cast)
}

/// One `top` cell with a 1 x 1 um rectangle on `layer`/`datatype`.
inline Bytes one_rect_gds(std::string_view top = "top", int layer = 68, int datatype = 20) {
  GdsBuilder b;
  b.begin(top).rect(layer, datatype, 0, 0, 1000, 1000).end();
  return b.finish();
}

/// A run with the default evaluators over a MemoryFileSystem.
struct DefaultRun {
  platform::MemoryFileSystem files;
  platform::FixedClock clock{std::chrono::system_clock::time_point{std::chrono::seconds{1'796'206'830}}};
  so::RunContext context{files, clock};
  so::RunRequest request;

  explicit DefaultRun(so::ChecklistProfile profile, const Bytes& gds = one_rect_gds()) {
    request.input = "/proj/top.gds";
    request.out_base = "/proj/signoff";
    request.profile = std::move(profile);
    request.pdk = so::PdkPin{request.profile.pdk.family, "sky130A", "0fe599b2"};
    request.pdk_root = "/pdk";
    context.hefesto_version = "0.0.1";
    (void)files.create_directories("/proj");
    (void)files.write_atomic("/proj/top.gds", text_of(gds));
    so::add_default_evaluators(context);
  }

  so::RunResult run() {
    auto r = so::run_signoff(request, context);
    if (!r.ok()) {
      throw std::runtime_error(r.error().text);
    }
    return std::move(r).value();
  }

  static const so::ItemResult& item(const so::RunResult& run, std::string_view id) {
    for (const auto& i : run.items) {
      if (i.id == id) {
        return i;
      }
    }
    throw std::runtime_error("no item " + std::string{id});
  }
};

/// A profile of `family` listing only `ids` (plus the required items 1-8,
/// which run_order inserts back).
inline so::ChecklistProfile profile_with(std::string family, const std::vector<std::string>& ids) {
  so::ChecklistProfile p;
  p.id = "test";
  p.version = 1;
  p.pdk.family = std::move(family);
  for (const auto& id : ids) {
    so::ItemSpec spec;
    spec.id = id;
    spec.title = id;
    p.checks.push_back(spec);
  }
  return p;
}

inline bool has_message(const so::ItemResult& item, std::string_view fragment) {
  for (const auto& m : item.messages) {
    if (m.text.find(fragment) != std::string::npos) {
      return true;
    }
  }
  return false;
}

}  // namespace signoff_test
