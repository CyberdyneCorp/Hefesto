// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Sanitizer detection for tests whose assertions do not hold under a
// sanitizer. ThreadSanitizer slows code about 10-20x, so a wall-clock bound
// that proves a regression fix is near-linear (e.g. "< 10 s" for work that
// takes well under a second in a Debug build) fails on the linux-tsan leg
// without any bug. Such tests start with HEFESTO_SKIP_UNDER_TSAN(); every
// other build, sanitized by ASan/UBSan included, keeps the bound.

#pragma once

#if defined(__SANITIZE_THREAD__)
#define HEFESTO_UNDER_THREAD_SANITIZER 1
#elif defined(__has_feature)
#if __has_feature(thread_sanitizer)
#define HEFESTO_UNDER_THREAD_SANITIZER 1
#endif
#endif

#ifdef HEFESTO_UNDER_THREAD_SANITIZER
#define HEFESTO_SKIP_UNDER_TSAN() SKIP("wall-clock bound: does not hold under ThreadSanitizer")
#else
#define HEFESTO_SKIP_UNDER_TSAN() static_cast<void>(0)
#endif

// AddressSanitizer slows code about 2-3x. A near-linear bound that a Debug
// build meets with little margin (e.g. LVS parallel merging of 200 000
// devices, about 9 s per pass under ASan in CI) takes the longer bound
// there; a quadratic regression still exceeds it by orders of magnitude.
#if defined(__SANITIZE_ADDRESS__)
#define HEFESTO_UNDER_ADDRESS_SANITIZER 1
#elif defined(__has_feature)
#if __has_feature(address_sanitizer)
#define HEFESTO_UNDER_ADDRESS_SANITIZER 1
#endif
#endif

#include <chrono>

namespace hefesto::test {

/// Wall-clock bound for a near-linear check: 10 s, 60 s under ASan.
#ifdef HEFESTO_UNDER_ADDRESS_SANITIZER
inline constexpr std::chrono::seconds kLinearTimeBound{60};
#else
inline constexpr std::chrono::seconds kLinearTimeBound{10};
#endif

/// A scaling check that does not depend on the runner's speed: the same
/// work timed at N and at 4N. Linear work grows about 4x, quadratic about
/// 16x; more than 8x fails. Below kScalingFloor at 4N the times are too
/// short to tell noise from growth, and the check passes (size N so that
/// a quadratic run is far above the floor).
inline constexpr std::chrono::seconds kScalingFloor{1};

[[nodiscard]] inline bool grows_linearly(std::chrono::nanoseconds at_n, std::chrono::nanoseconds at_4n) {
  return at_4n < kScalingFloor || at_4n < 8 * at_n;
}

}  // namespace hefesto::test
