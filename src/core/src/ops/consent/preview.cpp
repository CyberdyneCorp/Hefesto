// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The preview of what would be sent (design D5; Q-TAPEOUT-134): built with
// the same builders as the real bytes.
//
// Owner: CONSENT.

#include "hefesto/ops/consent/preview.hpp"

#include <utility>

#include "hefesto/ops/crash/raw_record.hpp"
#include "hefesto/ops/update/policy.hpp"

namespace hefesto::ops::consent {

Preview build_preview(const Consent& consent, const PreviewInputs& inputs) {
  Preview preview;
  const crash::NullSymbolizer no_symbols;
  if (auto report = crash::build_report(crash::synthetic_record(), inputs.build, no_symbols, kExampleReportId)) {
    preview.crash_report = std::move(report).value();
  }
  preview.telemetry_queue = inputs.telemetry_queue;
  const std::string agent = update::user_agent(inputs.build.app_version, inputs.build.os_name, inputs.build.arch);
  if (auto request = update::feed_request_text(inputs.update_feed_url, consent.channel, agent)) {
    preview.update_request = std::move(*request);
    preview.update_feed_configured = true;
  }
  return preview;
}

}  // namespace hefesto::ops::consent
