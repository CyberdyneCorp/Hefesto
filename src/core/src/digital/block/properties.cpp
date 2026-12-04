// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The HEFESTO_BLOCK_SUPPLY and HEFESTO_BLOCK_STALE codec (Q-DIGITAL-15;
// block/properties.hpp). Tcl lists through pcell::split_tcl_list and
// merge_tcl_list, so the text is what Tcl's `list` would build.
//
// Owner: SCAFFOLD (BLOCK).

#include "hefesto/digital/block/properties.hpp"

#include <string>
#include <utility>
#include <vector>

#include "hefesto/digital/codes.hpp"
#include "hefesto/pcell/framework/tcl_list.hpp"

namespace hefesto::digital {

namespace {

diag::Diagnostic malformed(std::string_view property, std::string_view why) {
  return diag::make(codes::kBadManifest,
                    "malformed " + std::string{property} + " property: " + std::string{why});
}

// One `{<instance> {<pin> <net> ...}}` element.
diag::Status decode_instance(std::string_view element, SupplyMaps& maps) {
  auto parts = pcell::split_tcl_list(element);
  if (!parts || parts.value().size() != 2) {
    return malformed(kSupplyProperty, "an element is not {<instance> {<pin> <net> ...}}");
  }
  auto pairs = pcell::split_tcl_list(parts.value()[1]);
  if (!pairs || pairs.value().size() % 2 != 0) {
    return malformed(kSupplyProperty, "the pin list of instance \"" + parts.value()[0] + "\" is not pin/net pairs");
  }
  SupplyMap map;
  for (std::size_t i = 0; i + 1 < pairs.value().size(); i += 2) {
    map[pairs.value()[i]] = pairs.value()[i + 1];
  }
  maps[parts.value()[0]] = std::move(map);
  return diag::Done{};
}

}  // namespace

std::string encode_supply_maps(const SupplyMaps& maps) {
  std::vector<std::string> elements;
  for (const auto& [instance, map] : maps) {
    if (map.empty()) {
      continue;
    }
    std::vector<std::string> pairs;
    for (const auto& [pin, net] : map) {
      pairs.push_back(pin);
      pairs.push_back(net);
    }
    const std::vector<std::string> element{instance, pcell::merge_tcl_list(pairs)};
    elements.push_back(pcell::merge_tcl_list(element));
  }
  return pcell::merge_tcl_list(elements);
}

diag::Outcome<SupplyMaps> decode_supply_maps(std::string_view text) {
  auto elements = pcell::split_tcl_list(text);
  if (!elements) {
    return malformed(kSupplyProperty, "not a Tcl list");
  }
  SupplyMaps maps;
  for (const std::string& element : elements.value()) {
    if (auto done = decode_instance(element, maps); !done) {
      return done.error();
    }
  }
  return maps;
}

std::string encode_stale(const StaleInstances& instances) {
  const std::vector<std::string> names(instances.begin(), instances.end());
  return pcell::merge_tcl_list(names);
}

diag::Outcome<StaleInstances> decode_stale(std::string_view text, std::uint64_t max_bytes) {
  if (text.size() > max_bytes) {
    return diag::make(codes::kBlockLimit, std::string{kStaleProperty} + " value of " + std::to_string(text.size()) +
                                              " bytes exceeds the limit of " + std::to_string(max_bytes) + " bytes");
  }
  auto names = pcell::split_tcl_list(text);
  if (!names) {
    return malformed(kStaleProperty, "not a Tcl list");
  }
  return StaleInstances(names.value().begin(), names.value().end());
}

}  // namespace hefesto::digital
