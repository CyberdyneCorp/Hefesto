// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The per-plugin allocation accounts of Tcl patch 0003 (Q-PLUGIN-27): the
// C declarations are in script/tcl/alloc_account.hpp, this header adds the
// scope and reset helpers script plugins use.
//
// Owner: SCRIPT (m13-plugins design D3).

#pragma once

#include "script/tcl/alloc_account.hpp"

namespace hefesto::plugin::script {

/// Makes `account` (null: none) the calling thread's current account for
/// the scope, restoring the previous one after.
class AccountScope {
 public:
  explicit AccountScope(TclAllocAccount* account) noexcept : previous_(TclSetAllocAccount(account)) {}
  ~AccountScope() { (void)TclSetAllocAccount(previous_); }
  AccountScope(const AccountScope&) = delete;
  AccountScope& operator=(const AccountScope&) = delete;

 private:
  TclAllocAccount* previous_;
};

/// A fresh account: balance 0, `limit` bytes, `on_exceeded(data)` at the
/// first command boundary past it.
inline void reset_account(TclAllocAccount& account, long long limit, void (*on_exceeded)(void*), void* data) noexcept {
  account = TclAllocAccount{0, limit, 0, 0, on_exceeded, data};
}

}  // namespace hefesto::plugin::script
