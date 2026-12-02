// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Scaffold stub of providers/ (openspec/changes/m13-tapeout-signoff
// tasks.md 2.1): CORE-NOTIMPL-011 until PROVIDERS (tasks 10.1-10.3)
// replaces this file.
//
// Owner: PROVIDERS (scaffold stub: SCAFFOLD).

#include "hefesto/tapeout/signoff/not_implemented.hpp"
#include "hefesto/tapeout/signoff/providers/provider.hpp"

namespace hefesto::tapeout::signoff {

diag::Status register_builtin_providers(ProviderRegistry& /*registry*/) {
  return signoff::not_implemented("signoff register_builtin_providers");
}

}  // namespace hefesto::tapeout::signoff
