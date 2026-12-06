// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The preview model (capability hefesto-product-operations "Operations
// settings and consent", "Crash report storage and preview";
// openspec/changes/m13-operations tasks.md 4.2; Q-TAPEOUT-134): the bytes
// shown are the builders' bytes.
//
// Owner: CONSENT.

#include <catch2/catch_test_macros.hpp>

#include <string>

#include "hefesto/ops/consent/consent.hpp"
#include "hefesto/ops/consent/preview.hpp"
#include "hefesto/ops/crash/raw_record.hpp"
#include "hefesto/ops/crash/report.hpp"
#include "hefesto/ops/update/policy.hpp"

namespace consent = hefesto::ops::consent;
namespace crash = hefesto::ops::crash;
namespace update = hefesto::ops::update;

#define CONSENT_TAGS "[cap:hefesto-product-operations][req:Operations settings and consent]"
#define STORE_TAGS "[cap:hefesto-product-operations][req:Crash report storage and preview]"

namespace {

consent::PreviewInputs inputs(std::string feed) {
  consent::PreviewInputs in;
  in.build.app_version = "0.0.1";
  in.build.commit = "abc";
  in.build.build_type = "Debug";
  in.build.os_name = "Linux";
  in.build.os_version = "6.8.0";
  in.build.arch = "x86_64";
  in.update_feed_url = std::move(feed);
  return in;
}

}  // namespace

TEST_CASE("the preview of a synthetic record equals the builder's output for it", STORE_TAGS) {
  const auto in = inputs("");
  const auto preview = consent::build_preview(consent::Consent{}, in);
  const crash::NullSymbolizer none;
  const auto built = crash::build_report(crash::synthetic_record(), in.build, none, consent::kExampleReportId);
  REQUIRE(built.ok());
  CHECK(preview.crash_report == built.value());
  CHECK_FALSE(preview.crash_report.empty());
}

TEST_CASE("the preview shows the update requests only when a feed is configured", CONSENT_TAGS) {
  const auto none = consent::build_preview(consent::Consent{}, inputs(""));
  CHECK_FALSE(none.update_feed_configured);
  CHECK(none.update_request.empty());
  consent::Consent beta;
  beta.channel = consent::Channel::beta;
  const auto in = inputs("https://127.0.0.1:8443/feed");
  const auto shown = consent::build_preview(beta, in);
  CHECK(shown.update_feed_configured);
  CHECK(shown.update_request ==
        update::feed_request_text(in.update_feed_url, consent::Channel::beta,
                                  update::user_agent("0.0.1", "Linux", "x86_64"))
            .value());
  CHECK(shown.update_request.find("GET /feed/channels/beta.json HTTP/1.1\r\n") == 0);
}

TEST_CASE("the preview shows the telemetry queue's exact bytes (empty in round 1)", CONSENT_TAGS) {
  auto in = inputs("");
  CHECK(consent::build_preview(consent::Consent{}, in).telemetry_queue.empty());
  in.telemetry_queue = "{\"day\":1}\n";
  CHECK(consent::build_preview(consent::Consent{}, in).telemetry_queue == "{\"day\":1}\n");
}
