// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Diagnostics from plugins (m13-plugins tasks.md 3.4, Q-PLUGIN-17): code
// validation and the PLUGIN-DIAG-001 rewrite, the origin, the severity map,
// and the 10 000-per-callback cap with PLUGIN-DIAG-002, at and one past the
// cap in both magic-compat modes. Owner: ABI.

#include <algorithm>
#include <string>
#include <variant>

#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>

#include "abi/test_slot.hpp"
#include "hefesto/plugin/diag/emitter.hpp"

using namespace hefesto::plugin;

#define DIAG_TAGS "[cap:plugin-api][req:Diagnostics from plugins]"
#define LIMIT_TAGS "[cap:plugin-api][req:Plugin input limits]"

namespace {

hf_diagnostic record(std::int32_t severity, std::string_view code, std::string_view text) {
  hf_diagnostic d{};
  d.struct_size = sizeof d;
  d.severity = severity;
  d.code = abi::to_hf_str(code);
  d.text = abi::to_hf_str(text);
  return d;
}

}  // namespace

TEST_CASE("Plugin imitates a host code", DIAG_TAGS "[PLUGIN-DIAG-01]") {
  const bool magic_compat = GENERATE(true, false);
  test::TestSlot slot{magic_compat};
  const hf_diagnostic d = record(HF_SEVERITY_WARNING, "DRC-RULE-001", "spacing too small");
  CHECK(slot.host().emit_diagnostic(slot.ctx(), &d) == HF_OK);
  REQUIRE(slot.seen->size() == 1);
  const auto& got = slot.seen->front();
  CHECK(got.diagnostic.code == "PLUGIN-DIAG-001");
  CHECK(got.diagnostic.severity == hefesto::diag::Severity::warning);
  CHECK(got.diagnostic.text.find("DRC-RULE-001") != std::string::npos);
  CHECK(got.diagnostic.text.find("spacing too small") != std::string::npos);
  CHECK(got.origin.find("org.example.viafix") != std::string::npos);
  CHECK(got.origin == "plugin:org.example.viafix@1.2.0");
}

TEST_CASE("a code with the plugin's prefix is kept", DIAG_TAGS) {
  test::TestSlot slot;
  const hf_diagnostic d = record(HF_SEVERITY_ERROR, "VIAFIX-PITCH-001", "pitch below minimum");
  hf_diagnostic located = d;
  located.cell = abi::to_hf_str("inv");
  located.x = -10;
  located.y = 25;
  located.has_location = 1;
  CHECK(slot.host().emit_diagnostic(slot.ctx(), &located) == HF_OK);
  REQUIRE(slot.seen->size() == 1);
  const auto& got = slot.seen->front().diagnostic;
  CHECK(got.code == "VIAFIX-PITCH-001");
  CHECK(got.text == "pitch below minimum");
  CHECK(got.severity == hefesto::diag::Severity::error);
  CHECK(got.location == hefesto::diag::Location{hefesto::diag::LayoutLocation{"inv", -10, 25}});
}

TEST_CASE("the code form <PREFIX>-<WORD>-<nnn>", DIAG_TAGS) {
  using diag::valid_plugin_code;
  CHECK(valid_plugin_code("VIAFIX-PITCH-001", "viafix"));
  CHECK(valid_plugin_code("VIAFIX-A-999", "viafix"));
  CHECK(valid_plugin_code("VIAFIX-A234567890123456-001", "viafix"));    // WORD of 16
  CHECK_FALSE(valid_plugin_code("VIAFIX-A2345678901234567-001", "viafix"));  // 17
  CHECK_FALSE(valid_plugin_code("VIAFIX-1PITCH-001", "viafix"));
  CHECK_FALSE(valid_plugin_code("VIAFIX-pitch-001", "viafix"));
  CHECK_FALSE(valid_plugin_code("VIAFIX-PITCH-01", "viafix"));
  CHECK_FALSE(valid_plugin_code("VIAFIX-PITCH-0001", "viafix"));
  CHECK_FALSE(valid_plugin_code("VIAFIX-PITCH-00a", "viafix"));
  CHECK_FALSE(valid_plugin_code("VIAFIX--001", "viafix"));
  CHECK_FALSE(valid_plugin_code("viafix-PITCH-001", "viafix"));
  CHECK_FALSE(valid_plugin_code("OTHER-PITCH-001", "viafix"));
  CHECK_FALSE(valid_plugin_code("PLUGIN-DIAG-001", "viafix"));
  CHECK_FALSE(valid_plugin_code("VIAFIX-PITCH-001", ""));
  CHECK(valid_plugin_code("HELLOCPP-GREET-001", "hellocpp"));
}

TEST_CASE("severities outside info, warning and error are recorded as error", DIAG_TAGS) {
  CHECK(diag::map_severity(HF_SEVERITY_INFO) == hefesto::diag::Severity::info);
  CHECK(diag::map_severity(HF_SEVERITY_WARNING) == hefesto::diag::Severity::warning);
  CHECK(diag::map_severity(HF_SEVERITY_ERROR) == hefesto::diag::Severity::error);
  CHECK(diag::map_severity(3) == hefesto::diag::Severity::error);
  CHECK(diag::map_severity(-1) == hefesto::diag::Severity::error);
  const auto rewritten = diag::normalize(42, "BAD", "x", "viafix");
  CHECK(rewritten.code == "PLUGIN-DIAG-001");
  CHECK(rewritten.severity == hefesto::diag::Severity::error);
  CHECK(rewritten.text == "[BAD] x");
}

TEST_CASE("a malformed record is refused and nothing is recorded", DIAG_TAGS) {
  test::TestSlot slot;
  CHECK(slot.host().emit_diagnostic(slot.ctx(), nullptr) == HF_E_INVALID_ARG);
  const std::string with_nul{"a\0b", 3};
  hf_diagnostic bad = record(HF_SEVERITY_INFO, "VIAFIX-A-001", with_nul);
  CHECK(slot.host().emit_diagnostic(slot.ctx(), &bad) == HF_E_INVALID_ARG);
  bad = record(HF_SEVERITY_INFO, "VIAFIX-A-001", "ok");
  bad.struct_size = 2;
  CHECK(slot.host().emit_diagnostic(slot.ctx(), &bad) == HF_E_INVALID_ARG);
  CHECK(slot.seen->empty());
  // An older plugin's shorter record: the location fields default to none.
  hf_diagnostic old = record(HF_SEVERITY_INFO, "VIAFIX-A-001", "ok");
  old.has_location = 1;
  old.struct_size = offsetof(hf_diagnostic, cell);
  CHECK(slot.host().emit_diagnostic(slot.ctx(), &old) == HF_OK);
  REQUIRE(slot.seen->size() == 1);
  CHECK(std::holds_alternative<std::monostate>(slot.seen->front().diagnostic.location));
}

TEST_CASE("diagnostic code and text strings are capped", LIMIT_TAGS) {
  const bool magic_compat = GENERATE(true, false);
  test::TestSlot slot{magic_compat};
  const std::string code_at(abi::kMaxDescriptorString, 'A');
  const std::string code_past(abi::kMaxDescriptorString + 1, 'A');
  const std::string text_at(abi::kMaxHelpText, 't');
  const std::string text_past(abi::kMaxHelpText + 1, 't');
  hf_diagnostic d = record(HF_SEVERITY_INFO, code_at, "x");
  CHECK(slot.host().emit_diagnostic(slot.ctx(), &d) == HF_OK);  // kept, rewritten
  d = record(HF_SEVERITY_INFO, code_past, "x");
  CHECK(slot.host().emit_diagnostic(slot.ctx(), &d) == HF_E_INVALID_ARG);
  d = record(HF_SEVERITY_INFO, "VIAFIX-A-001", text_at);
  CHECK(slot.host().emit_diagnostic(slot.ctx(), &d) == HF_OK);
  d = record(HF_SEVERITY_INFO, "VIAFIX-A-001", text_past);
  CHECK(slot.host().emit_diagnostic(slot.ctx(), &d) == HF_E_INVALID_ARG);
  CHECK(slot.seen->size() == 2);
}

TEST_CASE("10 000 diagnostics per callback, then one PLUGIN-DIAG-002", LIMIT_TAGS "[PLUGIN-LIM-02]") {
  const bool magic_compat = GENERATE(true, false);
  const std::size_t emitted = GENERATE(std::size_t{10'000}, std::size_t{10'001}, std::size_t{12'345});
  INFO("magic-compat " << magic_compat << ", " << emitted << " emitted");
  test::TestSlot slot{magic_compat};
  const hf_diagnostic d = record(HF_SEVERITY_INFO, "VIAFIX-A-001", "x");
  slot->emitter.begin_callback();
  for (std::size_t i = 0; i < emitted; ++i) {
    REQUIRE(slot.host().emit_diagnostic(slot.ctx(), &d) == HF_OK);
  }
  const auto records = slot->emitter.end_callback();
  const std::size_t dropped = emitted - std::min(emitted, diag::kMaxDiagnosticsPerCallback);
  CHECK(slot.count("VIAFIX-A-001") == std::min(emitted, diag::kMaxDiagnosticsPerCallback));
  CHECK(slot.count("PLUGIN-DIAG-002") == (dropped > 0 ? 1U : 0U));
  CHECK(records.size() == slot.seen->size());
  if (dropped > 0) {
    CHECK(records.back().diagnostic.code == "PLUGIN-DIAG-002");
    CHECK(records.back().diagnostic.text.find(std::to_string(dropped) + " more diagnostics") != std::string::npos);
    CHECK(records.back().origin == "plugin:org.example.viafix@1.2.0");
  }

  // The next callback starts from zero.
  slot->emitter.begin_callback();
  CHECK(slot.host().emit_diagnostic(slot.ctx(), &d) == HF_OK);
  CHECK(slot->emitter.kept() == 1);
  CHECK(slot->emitter.end_callback().size() == 1);
}

TEST_CASE("nested callbacks share the outermost count; host records are not capped", LIMIT_TAGS) {
  test::TestSlot slot;
  const hf_diagnostic d = record(HF_SEVERITY_INFO, "VIAFIX-A-001", "x");
  slot->emitter.begin_callback();
  for (int i = 0; i < 6000; ++i) {
    (void)slot.host().emit_diagnostic(slot.ctx(), &d);
  }
  slot->emitter.begin_callback();  // run_command reaching another of its commands
  for (int i = 0; i < 6000; ++i) {
    (void)slot.host().emit_diagnostic(slot.ctx(), &d);
  }
  CHECK(slot->emitter.end_callback().empty());  // inner: nothing returned yet
  slot->emitter.emit_host(hefesto::diag::make("PLUGIN-SEC-001", "host record"));
  const auto records = slot->emitter.end_callback();
  CHECK(slot->emitter.dropped() == 2000);
  CHECK(records.size() == 10'000 + 1 + 1);  // kept, the host record, PLUGIN-DIAG-002
  CHECK(slot.count("PLUGIN-SEC-001") == 1);
}
