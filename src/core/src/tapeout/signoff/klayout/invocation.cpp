// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Deck invocation, sidecars, attach matching and classification (see
// hefesto/tapeout/signoff/klayout/klayout.hpp; design D8, Q-TAPEOUT-61, -62).
//
// Owner: KLAYOUT.

#include <algorithm>
#include <nlohmann/json.hpp>
#include <string>
#include <utility>

#include "hefesto/diag/diagnostic.hpp"
#include "hefesto/tapeout/signoff/klayout/klayout.hpp"
#include "tapeout/signoff/klayout/codes.hpp"
#include "tapeout/signoff/model/codes.hpp"
#include "tapeout/signoff/model/json_text.hpp"

namespace hefesto::tapeout::signoff {

namespace {

constexpr std::size_t kMaxSidecarBytes = std::size_t{1} << 20U;

bool reserved(std::string_view name) noexcept {
  return std::find(std::begin(kReservedDeckVariables), std::end(kReservedDeckVariables), name) !=
         std::end(kReservedDeckVariables);
}

diag::Status check_deck_path(std::string_view deck_path) {
  const platform::Path path{std::string{deck_path}};
  const bool parent = std::any_of(path.begin(), path.end(), [](const platform::Path& part) { return part == ".."; });
  if (deck_path.empty() || path.is_absolute() || parent) {
    return diag::make(klayout_codes::kDeckPath, "deck path " + std::string{deck_path} +
                                                    " must be relative to the PDK variant and stay inside it");
  }
  return diag::Done{};
}

diag::Status check_variables(const DeckSpec& deck) {
  for (const auto& [name, value] : deck.variables) {
    if (reserved(name)) {
      return diag::make(profile_codes::kReservedVariable, "deck " + deck.deck_path + " sets reserved -rd variable " + name);
    }
    if (!is_valid_variable_name(name) || !is_valid_variable_value(value)) {
      return diag::make(profile_codes::kVariable, "deck " + deck.deck_path + " has an invalid -rd variable " + name);
    }
  }
  return diag::Done{};
}

bool informational_rule(std::string_view rule, const std::vector<std::string>& informational) {
  return std::any_of(informational.begin(), informational.end(), [rule](const std::string& category) {
    return rule == category || (rule.starts_with(category) && rule.size() > category.size() && rule[category.size()] == '.');
  });
}

}  // namespace

diag::Outcome<ToolOutcome> UnsupportedToolRunner::run(const ToolRequest& request, const std::atomic<bool>& /*cancel*/,
                                                      std::chrono::seconds /*timeout*/) {
  return diag::make(klayout_codes::kNeedsDesktop, "cannot start " + request.program + ": this platform runs no external tools");
}

diag::Outcome<ToolRequest> build_deck_invocation(const DeckSpec& deck, const RunPaths& paths, std::string_view top) {
  if (auto s = check_deck_path(deck.deck_path); !s.ok()) {
    return s.error();
  }
  if (auto s = check_variables(deck); !s.ok()) {
    return s.error();
  }
  if (top.empty() || !is_valid_variable_value(top)) {
    return diag::make(klayout_codes::kDeckPath, "no usable top cell for deck " + deck.deck_path);
  }
  ToolRequest request;
  request.working_directory = paths.working_directory;
  request.args = {"-b",  "-r", (paths.pdk_root / paths.variant / deck.deck_path).generic_string(),
                  "-rd", "input=" + paths.input.generic_string(),
                  "-rd", "report=" + paths.report.generic_string(),
                  "-rd", "topcell=" + std::string{top}};
  for (const auto& [name, value] : deck.variables) {
    request.args.emplace_back("-rd");
    request.args.push_back(name + "=" + value);
  }
  request.environment = {{"PDK_ROOT", paths.pdk_root.generic_string()}, {"PDK", paths.variant}};
  request.stdout_path = paths.working_directory / "stdout.log";
  request.stderr_path = paths.working_directory / "stderr.log";
  return request;
}

ToolRequest version_invocation(std::string_view executable, const platform::Path& working_directory) {
  ToolRequest request;
  request.program = std::string{executable};
  request.args = {"-v"};
  request.working_directory = working_directory;
  request.stdout_path = working_directory / "klayout-version.log";
  request.stderr_path = working_directory / "klayout-version.err.log";
  return request;
}

Result classify(const ReportDb& report, const std::vector<std::string>& informational) {
  const bool failing = std::any_of(report.markers.begin(), report.markers.end(),
                                   [&](const Marker& m) { return !informational_rule(m.rule, informational); });
  return failing ? Result::fail : Result::pass;
}

void apply_report(ItemResult& item, const ReportDb& report, const std::vector<std::string>& informational,
                  std::size_t max_listed) {
  item.result = classify(report, informational);
  item.markers.clear();
  item.unlisted_markers = 0;
  std::size_t failing = 0;
  for (const Marker& m : report.markers) {
    failing += informational_rule(m.rule, informational) ? 0U : 1U;
    if (item.markers.size() < max_listed) {
      item.markers.push_back(m);
    } else {
      ++item.unlisted_markers;
    }
  }
  item.messages.push_back(Message{std::string{klayout_codes::kImported},
                                  std::to_string(failing) + " violations, " +
                                      std::to_string(report.markers.size() - failing) + " informational, in " +
                                      std::to_string(report.categories.size()) + " categories (top cell " +
                                      report.top_cell + ")",
                                  std::nullopt});
}

platform::Path sidecar_path(const platform::Path& report) {
  platform::Path path = report;
  path += ".meta.json";
  return path;
}

diag::Status write_sidecar(platform::FileSystem& files, const platform::Path& path, const Sidecar& sidecar) {
  nlohmann::ordered_json doc;
  doc["schema"] = 1;
  doc["input_sha256"] = sidecar.input_sha256;
  doc["input_size"] = sidecar.input_size;
  auto written = files.write_atomic(path, doc.dump(2) + "\n");
  if (!written.ok()) {
    return diag::make(klayout_codes::kSidecar, "cannot write " + path.generic_string() + ": " + written.error().text);
  }
  return diag::Done{};
}

diag::Outcome<Sidecar> parse_sidecar(std::string_view json) {
  if (json.size() > kMaxSidecarBytes || detail::json_too_deep(json)) {
    return diag::make(klayout_codes::kSidecar, "report sidecar is larger than 1 MiB or nested too deeply");
  }
  const auto doc = nlohmann::json::parse(json, nullptr, false);
  if (doc.is_discarded() || !doc.is_object() || !detail::has_schema(doc, 1) || !doc.contains("input_sha256") ||
      !doc["input_sha256"].is_string() || !doc.contains("input_size") || !doc["input_size"].is_number_unsigned()) {
    return diag::make(klayout_codes::kSidecar,
                      "report sidecar is not JSON with schema 1, input_sha256 (text) and input_size (unsigned)");
  }
  return Sidecar{doc["input_sha256"].get<std::string>(), doc["input_size"].get<std::uint64_t>()};
}

diag::Outcome<Sidecar> read_sidecar(gds::ByteSource& source) {
  auto read = detail::read_capped(source, kMaxSidecarBytes);
  if (!read.ok()) {
    return read.error();
  }
  if (read.value().over_cap) {
    return diag::make(klayout_codes::kSidecar, "report sidecar is larger than 1 MiB");
  }
  return parse_sidecar(read.value().bytes);
}

std::string_view to_string(AttachMatch match) noexcept {
  switch (match) {
    case AttachMatch::by_hash:
      return "matched by input hash";
    case AttachMatch::by_top_and_size:
      return "matched by top cell and size";
    case AttachMatch::refused:
      break;
  }
  return "refused";
}

AttachDecision match_attached(const ReportDb& report, const std::optional<Sidecar>& sidecar,
                              std::optional<std::uint64_t> original_file_size, const RunResult& input) {
  if (sidecar && sidecar->input_sha256 == input.key.input_sha256) {
    return AttachDecision{AttachMatch::by_hash, {}};
  }
  if (report.top_cell != input.top) {
    return AttachDecision{AttachMatch::refused, "the report's top cell " + report.top_cell +
                                                    " differs from the input's top cell " + input.top};
  }
  const std::optional<std::uint64_t> size = sidecar ? std::optional<std::uint64_t>{sidecar->input_size} : original_file_size;
  if (!size) {
    return AttachDecision{AttachMatch::refused,
                          "the report has no sidecar and the file its <original-file> names cannot be read"};
  }
  if (*size != input.input_size) {
    return AttachDecision{AttachMatch::refused, "the report's file size " + std::to_string(*size) +
                                                    " differs from the input's size " + std::to_string(input.input_size)};
  }
  return AttachDecision{AttachMatch::by_top_and_size, {}};
}

}  // namespace hefesto::tapeout::signoff
