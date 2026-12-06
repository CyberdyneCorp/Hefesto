// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// hf_value across the ABI (capability plugin-api, requirements "Stable C
// ABI", "Plugin command arguments and results", "Plugin input limits"):
// the call arguments handed to a plugin, a plugin's result read back
// within the result caps, and host-owned value trees returned to plugins
// (snapshot queries), released through host->release.
//
// Owner: CMD (openspec/changes/m13-plugins design D3, D5).

#pragma once

#include <cstddef>
#include <deque>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

#include "hefesto/cmd/value.hpp"
#include "hefesto/diag/outcome.hpp"
#include "hefesto/plugin.h"
#include "hefesto/plugin/bridge/schema.hpp"

namespace hefesto::plugin::bridge {

/// Nesting of list results (not in the Q-PLUGIN-16 table; proposed with the
/// round-1 report under the input-limit rule): a deeper list fails the call
/// with PLUGIN-CMD-004 like the other result caps.
inline constexpr std::size_t kMaxResultDepth = 32;

/// The hf_value array of one call (schema order; NONE for an argument that
/// was neither given nor defaulted). Strings borrow from `args`, which must
/// outlive it.
[[nodiscard]] std::vector<hf_value> to_plugin_args(const ArgList& args);

/// A plugin's result read within its struct_size, within the result caps
/// (PLUGIN-CMD-004 past any of them) and checked for UTF-8 without NUL
/// (PLUGIN-CMD-004 too). BOOL becomes the integer 0 or 1.
[[nodiscard]] hefesto::diag::Outcome<hefesto::cmd::Value> from_plugin_value(const hf_value* value,
                                                                            std::string_view command);

/// A host-owned hf_value tree built from a cmd::Value: every string and
/// list stays alive, at a fixed address, as long as the tree lives.
class ValueTree {
 public:
  explicit ValueTree(const hefesto::cmd::Value& value);
  ValueTree(const ValueTree&) = delete;
  ValueTree& operator=(const ValueTree&) = delete;

  [[nodiscard]] const hf_value& root() const noexcept { return root_; }

 private:
  hf_value convert(const hefesto::cmd::Value& value);

  std::deque<std::string> strings_;
  std::deque<std::unique_ptr<hf_value[]>> lists_;  // NOLINT(cppcoreguidelines-avoid-c-arrays)
  hf_value root_{};
};

/// An hf_value of `kind` with struct_size set.
[[nodiscard]] hf_value make_value(std::int32_t kind) noexcept;

}  // namespace hefesto::plugin::bridge
