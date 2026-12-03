// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Scaffold stubs of pins/ (openspec/changes/m13-tapeout-signoff tasks.md
// 2.1): `not-run` with CORE-NOTIMPL-011 until PINS (tasks 11.1, 11.2)
// replaces this file.
//
// Owner: PINS (scaffold stubs: SCAFFOLD).

#include "hefesto/tapeout/signoff/not_implemented.hpp"
#include "hefesto/tapeout/signoff/pins/pins.hpp"

namespace hefesto::tapeout::signoff {

namespace {

ItemResult not_run(std::string id, std::string_view what) {
  const auto error = signoff::not_implemented(what);
  ItemResult item;
  item.id = std::move(id);
  item.result = Result::not_run;
  item.messages.push_back(Message{error.code, error.text, std::nullopt});
  return item;
}

}  // namespace

ItemResult check_pins(SignoffSession& /*session*/, const ChecklistProfile& /*profile*/, const PinInputs& /*inputs*/) {
  return not_run("pins", "signoff check_pins");
}

ItemResult check_power_pins(SignoffSession& /*session*/, const ChecklistProfile& /*profile*/,
                            const PinInputs& /*inputs*/) {
  return not_run("power-pins", "signoff check_power_pins");
}

}  // namespace hefesto::tapeout::signoff
