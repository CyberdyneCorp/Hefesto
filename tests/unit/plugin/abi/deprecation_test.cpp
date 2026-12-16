// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The deprecation recorder (m13-plugins tasks.md 3.5): one PLUGIN-DEPR-001
// per plugin, function and session. The end-to-end case PLUGIN-VER-03 is
// round 2. Owner: ABI.

#include <string>

#include <catch2/catch_test_macros.hpp>

#include "abi/test_slot.hpp"
#include "hefesto/plugin/abi/deprecation.hpp"

using namespace hefesto::plugin;

#define DEPR_TAGS "[cap:plugin-api][req:Deprecation policy]"

TEST_CASE("Deprecated call reported once", DEPR_TAGS) {
  // A fresh recorder: the session one is shared by every test.
  abi::DeprecationRecorder recorder;
  int reports = 0;
  for (int i = 0; i < 10'000; ++i) {
    reports += recorder.record("org.example.viafix", "hf_layout_get_paint", "snapshot_paint_begin") ? 1 : 0;
  }
  CHECK(reports == 1);
  CHECK(recorder.reported() == 1);
  const auto other_function = recorder.record("org.example.viafix", "hf_other", "hf_new");
  REQUIRE(other_function.has_value());
  CHECK(other_function->code == "PLUGIN-DEPR-001");
  CHECK(other_function->severity == hefesto::diag::Severity::info);
  CHECK(other_function->text == "plugin org.example.viafix called deprecated hf_other; use hf_new");
  CHECK(recorder.record("org.example.other", "hf_layout_get_paint", "snapshot_paint_begin").has_value());
  CHECK(recorder.reported() == 3);
}

TEST_CASE("note_deprecated_call emits through the plugin's emitter once", DEPR_TAGS) {
  test::TestSlot slot{true, "org.example.deprtest"};
  for (int i = 0; i < 100; ++i) {
    abi::note_deprecated_call(*slot, "hf_layout_get_paint", "snapshot_paint_begin");
  }
  REQUIRE(slot.count("PLUGIN-DEPR-001") == 1);
  CHECK(slot.seen->front().origin == "plugin:org.example.deprtest@1.2.0");
  CHECK(slot.seen->front().diagnostic.text.find("snapshot_paint_begin") != std::string::npos);
}

TEST_CASE("Deprecated call reported once: the test-only deprecated host function", DEPR_TAGS) {
  // PLUGIN-VER-03 at the ABI (task 3.5): HF_FN_TEST_DEPRECATED is marked
  // HF_DEPRECATED("has_fn"); 10 000 calls give one PLUGIN-DEPR-001.
  test::TestSlot slot{true, "org.example.testdeprecated"};
  HEFESTO_PLUGIN_ALLOW_DEPRECATED_BEGIN
  for (int i = 0; i < 10'000; ++i) {
    REQUIRE(slot.host().test_deprecated(slot.ctx()) == HF_OK);
  }
  HEFESTO_PLUGIN_ALLOW_DEPRECATED_END
  REQUIRE(slot.count("PLUGIN-DEPR-001") == 1);
  CHECK(slot.seen->front().diagnostic.text ==
        "plugin org.example.testdeprecated called deprecated test_deprecated; use has_fn");
  bool has = false;
  CHECK(slot.host().has_fn(slot.ctx(), HF_FN_TEST_DEPRECATED, &has) == HF_OK);
  CHECK(has);
}
