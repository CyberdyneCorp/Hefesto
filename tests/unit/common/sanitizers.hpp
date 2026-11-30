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
