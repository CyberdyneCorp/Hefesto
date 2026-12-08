// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The preview model (capability hefesto-product-operations "Operations
// settings and consent", "Crash report storage and preview";
// openspec/changes/m13-operations design D5, Q-TAPEOUT-134): what would be
// sent in each category, as the exact bytes, for the first-launch sheet
// and Settings > Privacy & Updates. It reuses the builders that produce
// the real bytes, so the preview cannot drift from them.
//
// Owner: CONSENT.

#pragma once

#include <string>

#include "hefesto/ops/consent/consent.hpp"
#include "hefesto/ops/crash/report.hpp"

namespace hefesto::ops::consent {

struct PreviewInputs {
  crash::BuildInfo build;
  std::string update_feed_url;   // the effective updates.feed-url (empty: none)
  std::string telemetry_queue;   // the queue's bytes (empty until TELEMETRY, round 2)
};

struct Preview {
  /// The report built from crash::synthetic_record() with the example id
  /// kExampleReportId (empty if the builder failed).
  std::string crash_report;
  std::string telemetry_queue;
  /// The feed-check requests; empty when no feed is configured (nothing is
  /// sent, `update_feed_configured` false).
  std::string update_request;
  bool update_feed_configured = false;
};

inline constexpr std::string_view kExampleReportId = "00000000000000000000000000000000";

[[nodiscard]] Preview build_preview(const Consent& consent, const PreviewInputs& inputs);

}  // namespace hefesto::ops::consent
