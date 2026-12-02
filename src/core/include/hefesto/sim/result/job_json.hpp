// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// `job.json` of a stored job (capability simulation-analyses-and-results
// "Result storage"): the job's metadata, its plots' vector lists and its
// net-name map.
//
// Added in M9 R7 (SIMCORE, task 13.3). Owner: SIMRES.

#pragma once

#include <chrono>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "hefesto/sim/engine/job.hpp"
#include "hefesto/sim/probe/net_name_map.hpp"
#include "hefesto/sim/result/result_store.hpp"

namespace hefesto::sim {

/// What `job.json` records.
struct JobMetadata {
  JobId id;
  std::string testbench;
  std::string corner;
  std::string state;  // `completed`, `failed` or `cancelled`
  bool partial = false;
  std::string deck_sha256;
  std::string pdk;          // empty: none (JSON null)
  std::string pdk_version;  // the descriptor's version; empty: none
  std::string engine_version;
  std::string hefesto_version;
  std::string platform;  // host_platform()
  std::optional<std::chrono::system_clock::time_point> started;
  std::optional<std::chrono::system_clock::time_point> finished;
  std::string title;        // the deck's title line without its leading `*`
  std::vector<Plot> plots;  // names and vectors (only names and types are written)
  const NetNameMap* net_map = nullptr;  // nullptr or empty: `netMap` is null
};

/// `linux-x86_64`, `linux-aarch64`, `macos-arm64` or `ipados-arm64` (the
/// build's target; decision D-12: there is no `macos-x86_64`); `unknown`
/// on any other target.
[[nodiscard]] std::string_view host_platform() noexcept;

/// ISO 8601 local time with its UTC offset, e.g. `2026-11-05T14:30:00+01:00`.
[[nodiscard]] std::string iso8601_local(std::chrono::system_clock::time_point when);

/// The `job.json` text (UTF-8, two-space indent, a final newline): `id`,
/// `testbench`, `corner`, `state`, `partial`, `deckSha256`, `pdk` (`{name,
/// version}` or null), `engineVersion`, `hefestoVersion`, `platform`,
/// `started`, `finished` (null when unknown), `plots` (`{name, type, title,
/// scale, vectors: [{name, displayName, type, complex}]}`; `type` is the
/// analysis of the plot name, `tran1` -> `tran`) and `netMap` (an array of
/// `{layoutName, spiceName, simName, rnode, point: {usePath, x, y}}`, or
/// null).
[[nodiscard]] std::string render_job_json(const JobMetadata& job);

}  // namespace hefesto::sim
