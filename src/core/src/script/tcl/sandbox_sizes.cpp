// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Sized commands of the script sandbox (capability
// plugin-security-and-platforms, Requirement "Script plugin memory
// accounting"; Q-PLUGIN-27, Q-PLUGIN-69).
//
// The memory account of Tcl patch 0003 stops an evaluation at the command
// boundary after its balance passes the limit, so one command can overshoot
// by whatever it allocates itself. Four commands size their result from a
// number in their words rather than from data the script already holds:
//
//   lrepeat count ?value ...?        count x values list slots
//   string repeat string count       count x the string's bytes
//   format spec ?value ...?          the fields' widths and precisions
//   binary format spec ?arg ...?     the a/A/x/@ counts, b/B bits, h/H digits
//
// `lrepeat 200000000 x` asks for 1.6 GB in one allocation, whatever the
// limit. Here each of them is wrapped: while an account with a limit is
// current (a script plugin's callback), a call whose result would need more
// than the bytes left under the limit allocates nothing; the account is
// marked exceeded, so the evaluation stops at the next command boundary and
// the plugin's interpreter is reset as for any other excess, and the
// command fails with a Tcl error. Without an account (the console's and the
// schematic scripts' interpreters) the commands run as Tcl's own.
//
// The wrappers replace the commands (Tcl_CreateObjCommand), which drops
// their compile procedures: Tcl folds a `format` whose words are all
// literals into a constant while compiling a body, out of reach of a
// wrapper. `interp` is wrapped too, so a safe child interpreter, and its own
// children, get the same commands.
//
// Owner: SCRIPT (m13-plugins design D3).

#include <tcl.h>

#include <algorithm>
#include <array>
#include <cstdint>
#include <limits>
#include <string>
#include <string_view>

#include "script/tcl/alloc_account.hpp"
#include "script/tcl/sandbox_runtime.hpp"

namespace hefesto::script::tcl_detail {

namespace {

constexpr std::uint64_t kHuge = std::numeric_limits<std::uint64_t>::max();

std::uint64_t add(std::uint64_t a, std::uint64_t b) noexcept {
  return a > kHuge - b ? kHuge : a + b;
}

std::uint64_t times(std::uint64_t a, std::uint64_t b) noexcept {
  return b != 0 && a > kHuge / b ? kHuge : a * b;
}

// A non-negative count word (Tcl's own error, or a negative count, asks for nothing).
std::uint64_t count_of(Tcl_Obj* word) {
  Tcl_WideInt value = 0;
  return Tcl_GetWideIntFromObj(nullptr, word, &value) == TCL_OK && value > 0 ? static_cast<std::uint64_t>(value) : 0;
}

// ---- estimates ------------------------------------------------------------------

// lrepeat count ?value ...?
std::uint64_t lrepeat_bytes(int objc, Tcl_Obj* const objv[]) {
  if (objc < 3) {
    return 0;
  }
  return times(times(count_of(objv[1]), static_cast<std::uint64_t>(objc - 2)), sizeof(Tcl_Obj*));
}

// string repeat string count
std::uint64_t repeat_bytes(int objc, Tcl_Obj* const objv[]) {
  if (objc != 3) {
    return 0;
  }
  int length = 0;
  (void)Tcl_GetStringFromObj(objv[1], &length);
  return times(count_of(objv[2]), static_cast<std::uint64_t>(std::max(length, 0)));
}

// A cursor over a `format` spec and its values.
struct FormatCursor {
  std::string_view text;
  std::size_t at = 0;
  int value = 0;  // the next value, as an index into `values`
  int count = 0;
  Tcl_Obj* const* values = nullptr;

  [[nodiscard]] char peek() const noexcept { return at < text.size() ? text[at] : '\0'; }
};

std::uint64_t digits(FormatCursor& c) {
  std::uint64_t n = 0;
  for (; c.peek() >= '0' && c.peek() <= '9'; ++c.at) {
    n = add(times(n, 10), static_cast<std::uint64_t>(c.peek() - '0'));
  }
  return n;
}

// A width or precision: digits, or `*` (the next value, its magnitude).
std::uint64_t field_number(FormatCursor& c) {
  if (c.peek() != '*') {
    return digits(c);
  }
  ++c.at;
  Tcl_WideInt n = 0;
  const bool read = c.value < c.count && Tcl_GetWideIntFromObj(nullptr, c.values[c.value], &n) == TCL_OK;
  ++c.value;
  if (!read || n == std::numeric_limits<Tcl_WideInt>::min()) {
    return read ? kHuge : 0;
  }
  return static_cast<std::uint64_t>(n < 0 ? -n : n);
}

// One field after its `%`: the larger of its width and precision. The
// position (`n$`) and flags are skipped as Tcl reads them.
std::uint64_t format_field(FormatCursor& c) {
  if (c.peek() == '%') {
    ++c.at;
    return 0;
  }
  const std::size_t start = c.at;
  const std::uint64_t position = digits(c);
  if (c.peek() == '$' && position > 0) {
    ++c.at;
    c.value = static_cast<int>(std::min<std::uint64_t>(position - 1, static_cast<std::uint64_t>(c.count)));
  } else {
    c.at = start;
  }
  while (c.peek() != '\0' && std::string_view{"-#0 +"}.find(c.peek()) != std::string_view::npos) {
    ++c.at;
  }
  const std::uint64_t width = field_number(c);
  std::uint64_t precision = 0;
  if (c.peek() == '.') {
    ++c.at;
    precision = field_number(c);
  }
  ++c.value;  // the value the field converts
  return std::max(width, precision);
}

// format spec ?value ...?
std::uint64_t format_bytes(int objc, Tcl_Obj* const objv[]) {
  if (objc < 2) {
    return 0;
  }
  FormatCursor c{as_view(objv[1]), 0, 0, objc - 2, objv + 2};
  std::uint64_t total = 0;
  for (c.at = c.text.find('%'); c.at != std::string_view::npos; c.at = c.text.find('%', c.at)) {
    ++c.at;
    total = add(total, format_field(c));
  }
  return total;
}

// The bytes one `binary format` field of `type` and `count` adds; numeric
// types take `count` elements of their list, so their size follows the data.
std::uint64_t binary_field_bytes(char type, std::uint64_t count) {
  switch (type) {
    case 'a':
    case 'A':
    case 'x':
    case '@':
      return count;
    case 'b':
    case 'B':
      return count / 8 + 1;
    case 'h':
    case 'H':
      return count / 2 + 1;
    default:
      return 0;
  }
}

// binary format spec ?arg ...?
std::uint64_t binary_format_bytes(int objc, Tcl_Obj* const objv[]) {
  if (objc < 2) {
    return 0;
  }
  FormatCursor c{as_view(objv[1])};
  std::uint64_t total = 0;
  while (c.at < c.text.size()) {
    const char type = c.text[c.at++];
    std::uint64_t count = 1;
    if (c.peek() == '*') {
      ++c.at;
      count = 0;  // the argument's own length
    } else if (c.peek() >= '0' && c.peek() <= '9') {
      count = digits(c);
    }
    total = add(total, binary_field_bytes(type, count));
  }
  return total;
}

// ---- the wrappers ---------------------------------------------------------------

using Estimate = std::uint64_t (*)(int objc, Tcl_Obj* const objv[]);

struct Sized {
  Tcl_ObjCmdProc* proc = nullptr;  // Tcl's own command
  ClientData data = nullptr;
  Estimate estimate = nullptr;
  std::string_view operation;
};

int refuse_size(Tcl_Interp* interp, TclAllocAccount& account, std::string_view operation, std::uint64_t needed,
                long long left) {
  account.exceeded = 1;  // stops the evaluation at the next command boundary, as an excess does
  const std::string text = std::string{operation} + ": the result needs " + std::to_string(needed) +
                           " bytes, more than the " + std::to_string(std::max(left, 0LL)) +
                           " left under the interpreter's memory limit";
  Tcl_SetObjResult(interp, Tcl_NewStringObj(text.data(), tcl_length(text)));
  Tcl_SetErrorCode(interp, "HEFESTO", "MEMORY", "LIMIT", nullptr);
  return TCL_ERROR;
}

int sized_call(ClientData data, Tcl_Interp* interp, int objc, Tcl_Obj* const objv[]) {
  const Sized& sized = *static_cast<const Sized*>(data);
  TclAllocAccount* account = current_alloc_account();
  if (account != nullptr && account->limit > 0) {
    const long long left = account->limit - account->balance;
    const std::uint64_t needed = sized.estimate(objc, objv);
    if (needed > static_cast<std::uint64_t>(std::max(left, 0LL))) {
      return refuse_size(interp, *account, sized.operation, needed, left);
    }
  }
  return sized.proc(sized.data, interp, objc, objv);
}

void delete_sized(ClientData data) {
  delete static_cast<Sized*>(data);
}

// Replaces the command `name` by its sized wrapper.
void wrap(Tcl_Interp* interp, const char* name, Estimate estimate, std::string_view operation) {
  Tcl_CmdInfo info;
  if (Tcl_GetCommandInfo(interp, name, &info) == 0 || info.objProc == nullptr || info.deleteProc != nullptr) {
    return;  // not Tcl's own command: nothing to wrap
  }
  auto* sized = new Sized{info.objProc, info.objClientData, estimate, operation};
  Tcl_CreateObjCommand(interp, name, sized_call, sized, delete_sized);
}

// `interp`: a child it creates gets the sized commands too.
struct ChildMaker {
  Tcl_CmdInfo original{};
};

int make_child(ClientData data, Tcl_Interp* interp, int objc, Tcl_Obj* const objv[]) {
  const ChildMaker& maker = *static_cast<const ChildMaker*>(data);
  const int code = maker.original.objProc(maker.original.objClientData, interp, objc, objv);
  if (code != TCL_OK || objc < 2 || std::string_view{"create"}.substr(0, as_view(objv[1]).size()) != as_view(objv[1])) {
    return code;
  }
  Tcl_Interp* child = Tcl_GetChild(interp, Tcl_GetString(Tcl_GetObjResult(interp)));
  if (child != nullptr) {
    install_size_guards(child);
  }
  return code;
}

void delete_child_maker(ClientData data) {
  auto* maker = static_cast<ChildMaker*>(data);
  if (maker->original.deleteProc != nullptr) {
    maker->original.deleteProc(maker->original.deleteData);
  }
  delete maker;
}

void wrap_interp(Tcl_Interp* interp) {
  Tcl_CmdInfo info;
  if (Tcl_GetCommandInfo(interp, "::interp", &info) == 0 || info.objProc == nullptr) {
    return;
  }
  auto* maker = new ChildMaker{info};
  Tcl_CmdInfo replaced = info;
  replaced.objProc = make_child;
  replaced.objClientData = maker;
  replaced.deleteProc = delete_child_maker;
  replaced.deleteData = maker;
  Tcl_SetCommandInfo(interp, "::interp", &replaced);  // keeps a guard already in front of it
}

}  // namespace

void install_size_guards(Tcl_Interp* interp) {
  wrap(interp, "::lrepeat", lrepeat_bytes, "lrepeat");
  wrap(interp, "::tcl::string::repeat", repeat_bytes, "string repeat");
  wrap(interp, "::format", format_bytes, "format");
  wrap(interp, "::tcl::binary::format", binary_format_bytes, "binary format");
  wrap_interp(interp);
}

}  // namespace hefesto::script::tcl_detail
