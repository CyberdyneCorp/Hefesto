// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The allocation account of Tcl patch 0003
// (third_party/patches/tcl/0003-alloc-accounting.patch; Q-PLUGIN-27), seen
// from C++ without tcl.h (only src/core/src/script/tcl/ includes it): the
// patch's TclAllocAccount layout and TclSetAllocAccount, declared here with
// C linkage exactly as tclInt.h declares them.
//
// The calling thread's current account is charged every byte Tcl allocates
// (Tcl_Obj storage included) and credited every byte it frees while the
// account is current. Passing `limit` marks it `exceeded`; at the next
// command boundary Tcl calls `exceededProc` once (outside its allocator and
// locks), which cancels the evaluation.
//
// Owner: SCRIPT (m13-plugins design D3).

#pragma once

extern "C" {

// NOLINTBEGIN(readability-identifier-naming,modernize-use-using): the C layout of the Tcl patch
struct TclAllocAccount {
  long long balance;  // bytes charged minus bytes credited while current
  long long limit;    // bytes; <= 0: no limit
  int exceeded;       // the balance passed the limit
  int signalled;      // exceededProc was called
  void (*exceededProc)(void* clientData);
  void* clientData;
};

TclAllocAccount* TclSetAllocAccount(TclAllocAccount* account);
// NOLINTEND(readability-identifier-naming,modernize-use-using)
}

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
