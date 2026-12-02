// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Scaffold stub of xml/ (openspec/changes/m13-tapeout-signoff tasks.md 2.1):
// answers CORE-NOTIMPL-011 until LAYERS (task 8.1) replaces this file.
//
// Owner: LAYERS (scaffold stub: SCAFFOLD).

#include "hefesto/tapeout/signoff/not_implemented.hpp"
#include "hefesto/tapeout/signoff/xml/pull_reader.hpp"

namespace hefesto::tapeout::signoff::xml {

diag::Outcome<Event> PullReader::next() {
  (void)document_;
  (void)limits_;
  return signoff::not_implemented("signoff xml::PullReader::next");
}

}  // namespace hefesto::tapeout::signoff::xml
