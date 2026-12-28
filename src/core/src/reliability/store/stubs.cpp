// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Scaffold stubs of reliability/store: CORE-NOTIMPL-016 until the workstream
// lands it.
//
// Owner: IR, VIS (stubs by SCAFFOLD).

#include "hefesto/reliability/store/store.hpp"

#include "hefesto/reliability/not_implemented.hpp"

namespace hefesto::reliability {

diag::Outcome<StoredRun> read_run(platform::FileSystem& /*files*/, const platform::Path& /*folder*/,
                                    const Limits& /*limits*/) {
  return not_implemented("reading a reliability run");
}

}  // namespace hefesto::reliability
