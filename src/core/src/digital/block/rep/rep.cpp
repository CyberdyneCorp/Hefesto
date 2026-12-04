// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Scaffold stubs of the block representations (tasks.md 4.4, 4.7 replace
// them).
//
// Owner: IMPORT.

#include "hefesto/digital/block/rep/rep.hpp"

#include "hefesto/digital/not_implemented.hpp"

namespace hefesto::digital {

diag::Outcome<std::vector<diag::Diagnostic>> check_pdk(const PdkInfo& /*block*/, std::string_view /*project_pdk*/,
                                                       std::string_view /*project_version*/) {
  return not_implemented("digital::check_pdk");
}

diag::Status build_representation(editor::EditorState& /*editor*/, BlockRecord& /*record*/,
                                  Representation /*want*/) {
  return not_implemented("digital::build_representation");
}

diag::Status set_representation(editor::EditorState& /*editor*/, std::string_view /*block*/,
                                Representation /*representation*/) {
  return not_implemented("digital::set_representation");
}

}  // namespace hefesto::digital
