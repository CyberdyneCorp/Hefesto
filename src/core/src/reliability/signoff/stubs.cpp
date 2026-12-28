// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Scaffold stubs of reliability/signoff: CORE-NOTIMPL-017 until the workstream
// lands it.
//
// Owner: SIGNOFF (stubs by SCAFFOLD).

#include "hefesto/reliability/signoff/signoff.hpp"

#include "hefesto/reliability/not_implemented.hpp"

namespace hefesto::reliability {

diag::Status register_signoff_item() {
  return not_implemented("the reliability sign-off item");
}

}  // namespace hefesto::reliability
