// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The model lines of the bundled PDK descriptors, as far as the `sim`
// command needs them before task 13.2 lands the descriptors in the PDK
// store (simulation-netlist-preparation "Model library resolution",
// Q-SIM-13; design D11 "Model descriptors"):
//   - sky130A/B: `.lib <variant>/libs.tech/combined/sky130.lib.spice <proc>`
//     (the continuous models, Q-SIMADV-2);
//   - gf180mcuC/D: `.include <variant>/libs.tech/ngspice/design.ngspice`, then
//     `.lib .../sm141064.ngspice <mos>`;
//   - ihp-sg13g2 (sg13g2): `.lib <variant>/libs.tech/ngspice/models/cornerMOSlv.lib <mos>`
//     (the OSDI modules are built into the worker, NGBUILD 5.2).
// The section word is the corner's word of the descriptor's always-used
// variable (sim/runset corner tables). A line is produced only when its
// file exists under one of the PDK roots, so a deck never names a library
// the PDK store does not hold; the root found becomes DeckContext::pdk_store
// (`.lib` files outside it are refused, SIM-DECK-016).
//
// Owner: SIMCMD (to be replaced by ModelDescriptor::load, task 13.2).

#include <filesystem>
#include <string>
#include <vector>

#include "hefesto/sim/runset/corners.hpp"
#include "sim/cmd/sim_command.hpp"

namespace hefesto::sim::cmdimpl {

namespace {

struct ModelFile {
  bool include;      // `.include` (no section) or `.lib`
  const char* path;  // under <root>/<variant>/
};

struct Family {
  const char* table;    // the corner table's PDK name
  const char* variant;  // the PDK folder
  std::vector<ModelFile> files;
};

std::optional<Family> family_of(std::string_view pdk) {
  if (pdk == "sky130A" || pdk == "sky130B") {
    return Family{pdk == "sky130A" ? "sky130A" : "sky130B", pdk == "sky130A" ? "sky130A" : "sky130B",
                  {{false, "libs.tech/combined/sky130.lib.spice"}}};
  }
  if (pdk == "gf180mcuC" || pdk == "gf180mcuD") {
    const char* name = pdk == "gf180mcuC" ? "gf180mcuC" : "gf180mcuD";
    return Family{name, name,
                  {{true, "libs.tech/ngspice/design.ngspice"}, {false, "libs.tech/ngspice/sm141064.ngspice"}}};
  }
  if (pdk == "sg13g2" || pdk == "ihp-sg13g2") {
    return Family{"sg13g2", "ihp-sg13g2", {{false, "libs.tech/ngspice/models/cornerMOSlv.lib"}}};
  }
  return std::nullopt;
}

/// The section word of the always-used variable at `corner` (the default
/// corner when empty or unknown).
std::string section_word(const CornerTable& table, std::string_view corner) {
  const CornerDefinition* c = table.corner(corner);
  if (c == nullptr) {
    c = table.corner(table.default_corner);
  }
  if (c == nullptr) {
    return {};
  }
  for (const auto& [var, word] : table.words_of(*c)) {
    const SectionVariable* v = table.variable(var);
    if (v != nullptr && v->always_used) {
      return word;
    }
  }
  return {};
}

/// The `.include` / `.lib` lines of `family` under the store folder `base`;
/// empty when one of its model files is missing there.
std::vector<std::string> root_model_lines(platform::FileSystem& files, const Family& family,
                                          const std::filesystem::path& base, const std::string& word) {
  std::vector<std::string> lines;
  for (const ModelFile& f : family.files) {
    const std::filesystem::path file = base / f.path;
    if (!files.exists(file)) {
      return {};
    }
    lines.push_back((f.include ? ".include \"" : ".lib \"") + file.generic_string() + "\"" +
                    (f.include ? std::string{} : " " + word));
  }
  return lines;
}

}  // namespace

std::vector<std::string> descriptor_model_lines(platform::FileSystem& files, std::string_view pdk,
                                                std::string_view corner, const std::vector<std::string>& roots,
                                                std::string& store) {
  const auto family = family_of(pdk);
  const auto table = family ? bundled_corner_table(family->table) : diag::Outcome<CornerTable>{diag::make("SIM-RUNSET-007", "")};
  if (!family || !table.ok()) {
    return {};
  }
  const std::string word = section_word(table.value(), corner);
  for (const std::string& root : roots) {
    auto lines = root_model_lines(files, *family, std::filesystem::path{root} / family->variant, word);
    if (!lines.empty()) {
      store = root;
      return lines;
    }
  }
  return {};
}

}  // namespace hefesto::sim::cmdimpl
