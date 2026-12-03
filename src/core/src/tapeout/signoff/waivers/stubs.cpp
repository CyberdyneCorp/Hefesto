// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Scaffold stubs of waivers/ (openspec/changes/m13-tapeout-signoff
// tasks.md 2.1). WaiverEvaluation::covers is the minimal lookup run/ needs
// for `ready` in round 1; the store answers CORE-NOTIMPL-011 until WAIVE
// (tasks 12.1, 12.2) replaces this file.
//
// Owner: WAIVE (scaffold stubs: SCAFFOLD).

#include <algorithm>

#include "hefesto/tapeout/signoff/not_implemented.hpp"
#include "hefesto/tapeout/signoff/waivers/waivers.hpp"

namespace hefesto::tapeout::signoff {

bool WaiverEvaluation::covers(std::string_view item_id) const noexcept {
  return std::find(covered.begin(), covered.end(), item_id) != covered.end();
}

diag::Outcome<WaiverStore> WaiverStore::load(gds::ByteSource& /*source*/, const WaiverLimits& /*limits*/) {
  return signoff::not_implemented("signoff WaiverStore::load");
}

diag::Status WaiverStore::add(Waiver /*waiver*/) {
  return signoff::not_implemented("signoff WaiverStore::add");
}

diag::Status WaiverStore::remove(std::string_view /*waiver_id*/) {
  return signoff::not_implemented("signoff WaiverStore::remove");
}

diag::Status WaiverStore::save(platform::FileSystem& /*files*/, const platform::Path& /*path*/) const {
  return signoff::not_implemented("signoff WaiverStore::save");
}

diag::Outcome<WaiverEvaluation> evaluate(const WaiverStore& /*store*/, const RunResult& /*run*/,
                                         const ChecklistProfile& /*profile*/) {
  return signoff::not_implemented("signoff waiver evaluate");
}

}  // namespace hefesto::tapeout::signoff
