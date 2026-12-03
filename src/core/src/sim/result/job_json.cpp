// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// `job.json` (job_json.hpp).
//
// Added in M9 R7 (SIMCORE, task 13.3). Owner: SIMRES.

#include "hefesto/sim/result/job_json.hpp"

#include <array>
#include <cctype>
#include <ctime>

#include <nlohmann/json.hpp>

#include "hefesto/sim/result/raw.hpp"

#if defined(__APPLE__)
#include <TargetConditionals.h>
#endif

namespace hefesto::sim {

namespace {

using Json = nlohmann::ordered_json;

/// The analysis of a plot name: its leading letters (`tran1` -> `tran`).
std::string plot_type(std::string_view name) {
  std::size_t end = 0;
  while (end < name.size() && std::isalpha(static_cast<unsigned char>(name[end])) != 0) {
    ++end;
  }
  return std::string{name.substr(0, end)};
}

Json plot_json(const Plot& plot, const std::string& title) {
  Json vectors = Json::array();
  for (const Vector& v : plot.vectors) {
    vectors.push_back(Json{{"name", v.name}, {"displayName", display_name(v)}, {"type", v.type}, {"complex", v.complex}});
  }
  return Json{{"name", plot.name},
              {"type", plot_type(plot.name)},
              {"title", title},
              {"scale", plot.vectors.empty() ? std::string{} : plot.vectors.front().name},
              {"vectors", std::move(vectors)}};
}

Json net_map_json(const NetNameMap* map) {
  if (map == nullptr || map->empty()) {
    return nullptr;
  }
  Json entries = Json::array();
  for (const NetNameEntry& e : map->entries()) {
    entries.push_back(Json{{"layoutName", e.layout_name},
                           {"spiceName", e.spice_name},
                           {"simName", e.sim_name},
                           {"rnode", e.rnode},
                           {"point", Json{{"usePath", e.point.use_path}, {"x", e.point.point.x}, {"y", e.point.point.y}}}});
  }
  return entries;
}

Json time_json(const std::optional<std::chrono::system_clock::time_point>& when) {
  return when ? Json(iso8601_local(*when)) : Json(nullptr);
}

Json pdk_json(const JobMetadata& job) {
  if (job.pdk.empty()) {
    return nullptr;
  }
  return Json{{"name", job.pdk}, {"version", job.pdk_version.empty() ? Json(nullptr) : Json(job.pdk_version)}};
}

}  // namespace

std::string_view host_platform() noexcept {
#if defined(__APPLE__) && TARGET_OS_IOS
  return "ipados-arm64";
#elif defined(__APPLE__) && defined(__aarch64__)
  return "macos-arm64";
#elif defined(__linux__) && defined(__x86_64__)
  return "linux-x86_64";
#elif defined(__linux__) && defined(__aarch64__)
  return "linux-aarch64";
#else
  return "unknown";
#endif
}

std::string iso8601_local(std::chrono::system_clock::time_point when) {
  const std::time_t t = std::chrono::system_clock::to_time_t(when);
  std::tm local{};
#ifdef _WIN32
  localtime_s(&local, &t);
#else
  localtime_r(&t, &local);
#endif
  std::array<char, 40> buffer{};
  const std::size_t n = std::strftime(buffer.data(), buffer.size(), "%Y-%m-%dT%H:%M:%S%z", &local);
  std::string text(buffer.data(), n);
  if (text.size() >= 5) {
    text.insert(text.size() - 2, ":");  // `+0100` -> `+01:00`
  }
  return text;
}

std::string render_job_json(const JobMetadata& job) {
  Json plots = Json::array();
  for (const Plot& plot : job.plots) {
    plots.push_back(plot_json(plot, job.title));
  }
  const Json out{{"id", job.id},
                 {"testbench", job.testbench},
                 {"corner", job.corner},
                 {"state", job.state},
                 {"partial", job.partial},
                 {"deckSha256", job.deck_sha256},
                 {"pdk", pdk_json(job)},
                 {"engineVersion", job.engine_version},
                 {"hefestoVersion", job.hefesto_version},
                 {"platform", job.platform},
                 {"started", time_json(job.started)},
                 {"finished", time_json(job.finished)},
                 {"plots", std::move(plots)},
                 {"netMap", net_map_json(job.net_map)}};
  // Names come from user files; invalid UTF-8 is replaced, never thrown.
  return out.dump(2, ' ', false, Json::error_handler_t::replace) + "\n";
}

}  // namespace hefesto::sim
