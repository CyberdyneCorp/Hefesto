// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The hefesto-crash/1 builder (design D2, D6; Q-TAPEOUT-128, -132). Every
// field below is typed; the only strings are the BuildInfo strings, the
// crashed build's version and module basenames (both sanitized to
// [A-Za-z0-9._+-], so a record never puts a path in the report), Hefesto's
// own symbols and code names looked up in the code table by index. Nothing
// else is reachable.
//
// Owner: CRASH.

#include "hefesto/ops/crash/report.hpp"

#include <algorithm>
#include <array>
#include <cstdio>

#include <nlohmann/json.hpp>

#include "hefesto/diag/codes.hpp"
#include "hefesto/ops/crash/codes.hpp"
#include "hefesto/ops/ports.hpp"
#include "hefesto/version.hpp"
#include "ops/crash/utc.hpp"

#ifndef HEFESTO_OPS_COMMIT
#define HEFESTO_OPS_COMMIT "unknown"
#endif
#ifndef HEFESTO_OPS_BUILD_TYPE
#define HEFESTO_OPS_BUILD_TYPE "unknown"
#endif

namespace hefesto::ops::crash {

namespace {

using Json = nlohmann::ordered_json;

/// Longest symbol kept (a demangled template name can be long).
constexpr std::size_t kMaxSymbol = 256;

/// `text` with every character outside [A-Za-z0-9._+-] replaced by '_'.
std::string safe_token(std::string_view text) {
  std::string out{text};
  for (char& c : out) {
    const bool keep = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '.' ||
                      c == '_' || c == '+' || c == '-';
    c = keep ? c : '_';
  }
  return out;
}

std::string safe_basename(const std::array<char, kModuleNameSize>& name) {
  std::string_view text{name.data()};
  const auto slash = text.rfind('/');
  if (slash != std::string_view::npos) {
    text.remove_prefix(slash + 1);
  }
  std::string out = safe_token(text);
  return out.empty() ? std::string{"unknown"} : out;
}

std::string hex(std::uint64_t value) {
  std::array<char, 24> buffer{};
  std::snprintf(buffer.data(), buffer.size(), "0x%llx", static_cast<unsigned long long>(value));
  return buffer.data();
}

const RawModule* module_of(const RawRecord& record, std::uint64_t address) {
  const auto& b = record.body;
  for (std::uint32_t i = 0; i < b.header.module_count; ++i) {
    const RawModule& m = b.modules[i];
    if (address >= m.base && address - m.base < m.size) {
      return &m;
    }
  }
  return nullptr;
}

std::string symbol_of(const RawModule& module, std::string_view name, std::uint64_t offset, bool same_build,
                      const Symbolizer& symbolizer) {
  if (!same_build || (module.flags & kModuleHefesto) == 0 || !is_hefesto_module(name)) {
    return {};
  }
  std::string symbol = symbolizer.symbol(name, offset).value_or(std::string{});
  if (symbol.size() > kMaxSymbol) {
    symbol.resize(kMaxSymbol);
  }
  return symbol;
}

Json frames_json(const RawRecord& record, const BuildInfo& build, const Symbolizer& symbolizer) {
  const auto& b = record.body;
  const bool same_build = std::string_view{b.header.app_version.data()} == build.app_version;
  Json frames = Json::array();
  for (std::uint32_t i = 0; i < b.header.frame_count; ++i) {
    const std::uint64_t address = b.frames[i];
    const RawModule* module = module_of(record, address);
    if (module == nullptr) {
      frames.push_back(Json{{"module", "unknown"}, {"offset", "0x0"}, {"symbol", ""}});
      continue;
    }
    const std::string name = safe_basename(module->name);
    const std::uint64_t offset = address - module->base;
    frames.push_back(Json{{"module", name},
                          {"offset", hex(offset)},
                          {"symbol", symbol_of(*module, name, offset, same_build, symbolizer)}});
  }
  return frames;
}

/// The crashed build: its version from the record, sanitized like a module
/// basename (the record is untrusted bytes: a '/' in it would put a path in
/// the report); commit and build type only when the reporting build is the
/// same version (they are not in the record), else empty.
Json app_json(const RawHeader& h, const BuildInfo& build) {
  const std::string_view crashed{h.app_version.data()};
  const bool same_build = crashed == build.app_version;
  return Json{{"version", safe_token(crashed)},
              {"commit", same_build ? build.commit : std::string{}},
              {"build_type", same_build ? build.build_type : std::string{}}};
}

Json codes_json(const RawRecord& record) {
  const auto& h = record.body.header;
  const auto table = diag::code_table();
  const bool same_table = h.code_table_size == table.size();
  Json codes = Json::array();
  for (std::uint32_t i = 0; i < h.code_count; ++i) {
    const RawCode& entry = record.body.codes[i];
    const bool known = same_table && entry.code_index < table.size() && entry.severity <= 3;
    codes.push_back(Json{
        {"code", known ? std::string{table[entry.code_index].code} : std::string{"unknown"}},
        {"severity", known ? std::string{diag::severity_name(static_cast<diag::Severity>(entry.severity))}
                           : std::string{"unknown"}}});
  }
  return codes;
}

}  // namespace

BuildInfo this_build() {
  BuildInfo info;
  info.app_version = std::string{version()};
  info.commit = HEFESTO_OPS_COMMIT;
  info.build_type = HEFESTO_OPS_BUILD_TYPE;
  return info;
}

bool is_hefesto_module(std::string_view basename) noexcept {
  return basename == "hefesto" || basename == "hefesto-cli" || basename == "hefesto-simd" ||
         basename.starts_with("libhefesto_");
}

std::optional<std::uint32_t> code_index(std::string_view code) noexcept {
  const auto table = diag::code_table();
  const auto it = std::lower_bound(table.begin(), table.end(), code,
                                   [](const diag::CodeInfo& info, std::string_view c) { return info.code < c; });
  if (it == table.end() || it->code != code) {
    return std::nullopt;
  }
  return static_cast<std::uint32_t>(it - table.begin());
}

std::string_view crash_kind_name(std::int32_t kind) noexcept {
  static constexpr std::array<std::string_view, 8> kNames = {
      "unknown", "SIGSEGV", "SIGBUS", "SIGILL", "SIGFPE", "SIGABRT", "SIGTRAP", "uncaught-exception"};
  return kind >= 1 && kind <= kMaxCrashKind ? kNames[static_cast<std::size_t>(kind)] : kNames[0];
}

diag::Outcome<std::string> build_report(const RawRecord& record, const BuildInfo& build, const Symbolizer& symbolizer,
                                        std::string_view report_id) {
  const RawHeader& h = record.body.header;
  Json report;
  report["format"] = "hefesto-crash/1";
  report["id"] = std::string{report_id};
  report["time"] = detail::utc_timestamp(h.time_unix);
  report["app"] = app_json(h, build);
  report["os"] = Json{{"name", build.os_name}, {"version", build.os_version}, {"arch", build.arch}};
  report["gpu"] = Json{{"device", build.gpu_device}, {"driver", build.gpu_driver}};
  report["process"] = std::string{process_name(static_cast<ProcessKind>(h.process <= 2 ? h.process : 0))};
  report["signal"] = std::string{crash_kind_name(h.kind)};
  report["uptime_ms"] = h.uptime_ms;
  report["peak_memory_bytes"] = h.peak_rss_bytes;
  report["frames"] = frames_json(record, build, symbolizer);
  report["codes"] = codes_json(record);
  std::string text = report.dump(-1, ' ', false, Json::error_handler_t::replace);
  if (text.size() > kReportLimit) {
    return diag::make(codes::kReportTooLarge, "crash report of " + std::to_string(text.size()) +
                                                  " bytes not written; the limit is 256 KiB");
  }
  return text;
}

}  // namespace hefesto::ops::crash
