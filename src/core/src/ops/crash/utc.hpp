// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Private: UTC calendar text for crash reports and sent.log, computed
// without the C library's time zone state (deterministic everywhere).
//
// Owner: CRASH.

#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

namespace hefesto::ops::crash::detail {

/// Days since 1970-01-01 of a proleptic Gregorian date.
[[nodiscard]] std::int64_t days_from_civil(std::int64_t year, unsigned month, unsigned day) noexcept;

/// `YYYY-MM-DDTHH:MM:SSZ` of seconds since 1970.
[[nodiscard]] std::string utc_timestamp(std::int64_t unix_seconds);

/// `YYYY-MM-DD` of seconds since 1970.
[[nodiscard]] std::string utc_date(std::int64_t unix_seconds);

/// Days since 1970 of `YYYY-MM-DD`; nullopt when malformed.
[[nodiscard]] std::optional<std::int64_t> days_of_date(std::string_view text);

}  // namespace hefesto::ops::crash::detail
