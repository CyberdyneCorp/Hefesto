// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The allocation account of Tcl patch 0003
// (third_party/patches/tcl/0003-alloc-accounting.patch; Q-PLUGIN-27), seen
// from C++ without tclInt.h: the patch's TclAllocAccount layout and
// TclSetAllocAccount, declared here with C linkage exactly as tclInt.h
// declares them. Script plugins own the accounts
// (plugin/script/accounting.hpp); the sandbox's sized commands
// (sandbox_sizes.cpp) read the current one.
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

namespace hefesto::script::tcl_detail {

/// The calling thread's current account, or null (the patch has no getter:
/// it is read by setting it again).
[[nodiscard]] inline TclAllocAccount* current_alloc_account() noexcept {
  TclAllocAccount* account = TclSetAllocAccount(nullptr);
  (void)TclSetAllocAccount(account);
  return account;
}

}  // namespace hefesto::script::tcl_detail
