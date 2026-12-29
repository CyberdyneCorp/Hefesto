// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Option parsing of `irdrop` and `emcheck` (capability reliability-ir-drop
// "The irdrop command", reliability-em-check "The emcheck command";
// internal to the reliability area). Unknown options and malformed values
// give REL-CMD-001 with the synopsis.
//
// Owner: IR (`irdrop`), EM (`emcheck`).

#pragma once

#include <string>
#include <string_view>
#include <vector>

#include "hefesto/diag/outcome.hpp"
#include "hefesto/reliability/em/run.hpp"
#include "hefesto/reliability/ir/ir.hpp"

namespace hefesto::reliability::cmdopt {

inline constexpr std::string_view kIrdropUsage =
    "irdrop [-net <name>[=<V>][:power|:ground]]... [-source sim|cosim|estimate|table] [-job <job-id>] "
    "[-current <net>=<A>]... [-table <file>] [-mode static|dynamic] [-window <t1> <t2>] [-step <h>] "
    "[-method be|trap] [-budget <net>=<V>]... [-cell <name>] [-prepare] [--fail-on-violation]";
inline constexpr std::string_view kEmcheckUsage =
    "emcheck [-net <name>]... [-supplies] [-all] [-source irdrop|cosim|redistribute] [-run <irdrop-run-id>] "
    "[-job <job-id>] [-window <t1> <t2>] [-temp <C>] [-warn <ratio>] [-cell <name>] [--fail-on-violation]";

template <typename Options>
struct Parsed {
  Options options;
  bool fail_on_violation = false;
};

[[nodiscard]] diag::Outcome<Parsed<IrOptions>> parse_irdrop(const std::vector<std::string>& args);
[[nodiscard]] diag::Outcome<Parsed<EmOptions>> parse_emcheck(const std::vector<std::string>& args);

}  // namespace hefesto::reliability::cmdopt
