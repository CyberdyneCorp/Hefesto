// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// results.md and results.xml (spec "Sign-off reports", "Run folders and
// report details"; design D11, Q-TAPEOUT-66). results.md has no timestamp
// or duration; results.xml carries durations only in its `time` attributes.
//
// JUnit mapping: a blocking `fail` gives <error>; a `fail` of a warning item
// and a `warning` give <system-out> with the messages; `not-run`,
// `not-applicable` and an unresolved `external` give <skipped>; `waived`
// is a passing test case with a `waived` property. The suite's `errors`
// equals the blocking failures.
//
// Owner: REPORT.

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <string>

#include "hefesto/tapeout/signoff/report/report.hpp"
#include "hefesto/tapeout/signoff/run/run.hpp"

namespace hefesto::tapeout::signoff {

namespace {

constexpr std::size_t kMdMessages = 50;
constexpr std::string_view kReplacement = "\xEF\xBF\xBD";  // U+FFFD

// The length of the valid UTF-8 sequence at the start of `s`, or 0.
// The sequence length a UTF-8 lead byte announces, or 0 for a non-lead byte.
std::size_t lead_length(unsigned char b0) noexcept {
  if (b0 < 0x80U) {
    return 1;
  }
  if ((b0 >> 5U) == 0x6U) {
    return 2;
  }
  if ((b0 >> 4U) == 0xEU) {
    return 3;
  }
  return (b0 >> 3U) == 0x1EU ? 4 : 0;
}

std::size_t utf8_length(std::string_view s) noexcept {
  const auto b0 = static_cast<unsigned char>(s[0]);
  const std::size_t n = lead_length(b0);
  if (n == 0 || s.size() < n) {
    return 0;
  }
  std::uint32_t cp = n == 1 ? b0 : (b0 & (0x7FU >> n));
  for (std::size_t i = 1; i < n; ++i) {
    const auto b = static_cast<unsigned char>(s[i]);
    if ((b & 0xC0U) != 0x80U) {
      return 0;
    }
    cp = (cp << 6U) | (b & 0x3FU);
  }
  constexpr std::uint32_t kMin[] = {0, 0, 0x80, 0x800, 0x10000};
  const bool ok = cp >= kMin[n] && cp <= 0x10FFFF && (cp < 0xD800 || cp > 0xDFFF) && cp != 0xFFFE && cp != 0xFFFF;
  return ok ? n : 0;
}

std::string_view entity(char c) noexcept {
  switch (c) {
    case '<': return "&lt;";
    case '>': return "&gt;";
    case '&': return "&amp;";
    case '"': return "&quot;";
    case '\'': return "&apos;";
    default: return {};
  }
}

bool is_control(char c) noexcept {
  const auto u = static_cast<unsigned char>(c);
  return u < 0x20 && c != '\t' && c != '\n' && c != '\r';
}

bool failed_blocking(const ItemResult& item) noexcept {
  return item.result == Result::fail && item.severity == Severity::blocking;
}

bool skipped(const ItemResult& item) noexcept {
  return item.result == Result::not_run || item.result == Result::not_applicable || item.result == Result::external;
}

std::string messages_text(const ItemResult& item) {
  std::string out;
  for (const auto& m : item.messages) {
    out += m.code + ": " + m.text + "\n";
  }
  return out;
}

std::string seconds(std::chrono::nanoseconds duration) {
  char buffer[32];
  std::snprintf(buffer, sizeof buffer, "%.3f", static_cast<double>(duration.count()) / 1e9);
  return buffer;
}

std::string skip_reason(const ItemResult& item) {
  return item.messages.empty() ? std::string{to_string(item.result)} : item.messages.front().text;
}

void write_testcase_body(const ItemResult& item, std::ostream& out) {
  if (failed_blocking(item)) {
    const std::string first = item.messages.empty() ? std::string{"failed"} : item.messages.front().text;
    out << "      <error type=\"blocking\" message=\"" << xml_escape(first) << "\">" << xml_escape(messages_text(item))
        << "</error>\n";
  } else if (item.result == Result::fail || item.result == Result::warning) {
    out << "      <system-out>" << xml_escape(messages_text(item)) << "</system-out>\n";
  } else if (skipped(item)) {
    out << "      <skipped message=\"" << xml_escape(skip_reason(item)) << "\"/>\n";
  }
}

// The ids of the item's lapsed waivers, comma-separated (empty: none).
std::string lapsed_ids(const WaiverEvaluation& waivers, std::string_view item_id) {
  std::string out;
  if (const auto* state = waivers.item_state(item_id)) {
    for (const auto& id : state->lapsed) {
      out += (out.empty() ? "" : ",") + id;
    }
  }
  return out;
}

void write_testcase(const ItemResult& item, const WaiverEvaluation& waivers, std::ostream& out) {
  const std::string& name = item.program_name.empty() ? item.title : item.program_name;
  out << "    <testcase name=\"" << xml_escape(name) << "\" classname=\"signoff." << xml_escape(item.id)
      << "\" time=\"" << seconds(item.timing.duration) << "\">\n";
  // A failure covered by a waiver on a waivable item passes, with the property.
  const bool covered =
      waivers.covers(item.id) && item.waivable && (item.result == Result::fail || item.result == Result::warning);
  const std::string lapsed = lapsed_ids(waivers, item.id);
  if (covered || item.result == Result::waived) {
    out << "      <properties>\n        <property name=\"waived\" value=\"true\"/>\n      </properties>\n";
  } else {
    if (!lapsed.empty()) {
      out << "      <properties>\n        <property name=\"lapsed_waivers\" value=\"" << xml_escape(lapsed)
          << "\"/>\n      </properties>\n";
    }
    write_testcase_body(item, out);
  }
  out << "    </testcase>\n";
}

std::string md_cell(std::string_view text) {
  std::string out;
  for (const char c : text) {
    if (c == '|') {
      out += "\\|";
    } else if (c == '\n' || c == '\r') {
      out += ' ';
    } else {
      out += c;
    }
  }
  return out;
}

// The waivers of the run: covered items and lapsed waivers (round 3).
void write_md_waivers(const RunResult& run, const WaiverEvaluation& waivers, std::ostream& out) {
  if (waivers.items.empty()) {
    return;
  }
  out << "\n## Waivers\n\n| Check | Waiver | State |\n|---|---|---|\n";
  for (const auto& item : run.items) {
    const auto* state = waivers.item_state(item.id);
    if (state == nullptr) {
      continue;
    }
    for (const auto& id : state->active) {
      out << "| " << md_cell(item.title) << " | `" << id << "` | active |\n";
    }
    for (const auto& id : state->lapsed) {
      out << "| " << md_cell(item.title) << " | `" << id << "` | lapsed |\n";
    }
  }
}

void write_md_details(const ItemResult& item, std::ostream& out) {
  out << "\n## " << md_cell(item.title) << " (" << to_string(item.result) << ")\n\n";
  const std::size_t shown = std::min(item.messages.size(), kMdMessages);
  for (std::size_t i = 0; i < shown; ++i) {
    out << "- `" << item.messages[i].code << "` " << md_cell(item.messages[i].text) << "\n";
  }
  if (item.messages.size() > shown) {
    out << "- ... and " << item.messages.size() - shown << " more\n";
  }
  if (item.unlisted_markers > 0) {
    out << "- " << item.markers.size() << " markers listed, " << item.unlisted_markers << " more counted\n";
  }
}

}  // namespace

Result reported_result(const ItemResult& item, const WaiverEvaluation& waivers) noexcept {
  const bool failing = item.result == Result::fail || item.result == Result::warning;
  return failing && item.waivable && waivers.covers(item.id) ? Result::waived : item.result;
}

std::string xml_escape(std::string_view text) {
  std::string out;
  out.reserve(text.size());
  for (std::size_t i = 0; i < text.size();) {
    const std::size_t n = utf8_length(text.substr(i));
    if (n == 0 || is_control(text[i])) {
      out += kReplacement;
      i += n == 0 ? 1 : n;
      continue;
    }
    const std::string_view escaped = n == 1 ? entity(text[i]) : std::string_view{};
    out += escaped.empty() ? text.substr(i, n) : escaped;
    i += n;
  }
  return out;
}

void write_results_md(const RunResult& run, const ChecklistProfile& profile, const WaiverEvaluation& waivers,
                      std::ostream& out) {
  const Readiness readiness = evaluate_ready(run, profile, waivers);
  out << "# Sign-off " << run.run_id << "\n\n";
  out << "- Input: `" << md_cell(run.input_name) << "`, SHA-256 `" << run.key.input_sha256 << "`\n";
  out << "- PDK: " << run.key.pdk.family << " " << run.key.pdk.variant << " `" << run.key.pdk.version_hash << "`\n";
  out << "- Profile: " << run.key.profile.id << " version " << run.key.profile.version << "\n";
  out << "- State: " << to_string(run.state) << "; ready: " << (readiness.ready ? "yes" : "no") << "\n\n";
  out << "| Check | Result |\n|---|---|\n";
  for (const auto& item : run.items) {
    out << "| " << md_cell(item.title) << " | " << to_string(reported_result(item, waivers)) << " |\n";
  }
  write_md_waivers(run, waivers, out);
  for (const auto& item : run.items) {
    if (item.result != Result::pass) {
      write_md_details(item, out);
    }
  }
}

void write_results_xml(const RunResult& run, const ChecklistProfile& profile, const WaiverEvaluation& waivers,
                       std::ostream& out) {
  const Readiness readiness = evaluate_ready(run, profile, waivers);
  std::size_t errors = 0;
  std::size_t skips = 0;
  for (const auto& item : run.items) {
    errors += failed_blocking(item) && !(item.waivable && waivers.covers(item.id)) ? 1U : 0U;
    skips += skipped(item) ? 1U : 0U;
  }
  const std::string counts = "tests=\"" + std::to_string(run.items.size()) + "\" failures=\"0\" errors=\"" +
                             std::to_string(errors) + "\" skipped=\"" + std::to_string(skips) + "\"";
  out << "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n";
  out << "<testsuites name=\"signoff\" " << counts << " time=\"" << seconds(run.timing.duration) << "\">\n";
  out << "  <testsuite name=\"" << xml_escape(run.key.profile.id) << "\" " << counts << " time=\""
      << seconds(run.timing.duration) << "\">\n";
  out << "    <properties>\n";
  out << "      <property name=\"run_id\" value=\"" << xml_escape(run.run_id) << "\"/>\n";
  out << "      <property name=\"input_sha256\" value=\"" << xml_escape(run.key.input_sha256) << "\"/>\n";
  out << "      <property name=\"state\" value=\"" << to_string(run.state) << "\"/>\n";
  out << "      <property name=\"ready\" value=\"" << (readiness.ready ? "true" : "false") << "\"/>\n";
  out << "    </properties>\n";
  for (const auto& item : run.items) {
    write_testcase(item, waivers, out);
  }
  out << "  </testsuite>\n</testsuites>\n";
}

}  // namespace hefesto::tapeout::signoff
