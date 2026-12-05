// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Owner: SCAFFOLD.

#include "hefesto/digital/platform.hpp"

#if defined(__APPLE__)
#include <TargetConditionals.h>
#endif

namespace hefesto::digital {

HostPlatform build_platform() noexcept {
#if defined(__APPLE__) && defined(TARGET_OS_IOS) && TARGET_OS_IOS
  return HostPlatform::ipados;
#else
  return HostPlatform::desktop;
#endif
}

}  // namespace hefesto::digital
