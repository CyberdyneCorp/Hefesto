// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The bundled model descriptors (task 13.2; simulation-netlist-preparation
// "Simulation model descriptor in the PDK store", "PDK initialisation
// commands"; Q-SIM-8, D-26, D-27 as their Verified lines select: sky130 on
// `libs.tech/combined` without `ng_nomodcheck`, gf180mcu in `hs`, sg13g2 with
// the six OSDI modules). The corner tables are the bundled ones of
// sim/runset (simulation-corners "Bundled corner tables").
//
// Added in M9 R7 (SIMCORE). Owner: SIMDECK.

#include <algorithm>
#include <array>
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include <nlohmann/json.hpp>

#include "hefesto/platform/file_system.hpp"
#include "hefesto/sim/deck/deck.hpp"
#include "hefesto/sim/deck/spice_text.hpp"
#include "hefesto/sim/runset/corners.hpp"

namespace hefesto::sim {

namespace {

/// The version job.json records with the PDK name.
constexpr std::string_view kBundledVersion = "hefesto-bundled-1";
constexpr std::string_view kBehaviourPrefix = "set ngbehavior=";

struct Bundled {
  std::string_view table;       // the corner table's PDK name
  std::string_view variant;     // the PDK folder
  std::string_view model_root;  // below the variant folder
  std::vector<std::string_view> includes;
  std::string_view behaviour;   // the ngbehavior value
  std::vector<std::string_view> osdi;
};

std::optional<Bundled> bundled(std::string_view pdk) {
  if (pdk == "sky130A" || pdk == "sky130B") {
    return Bundled{pdk, pdk, "libs.tech/combined", {}, "hsa", {}};
  }
  if (pdk == "gf180mcuC" || pdk == "gf180mcuD") {
    return Bundled{pdk, pdk, "libs.tech/ngspice", {"design.ngspice"}, "hs", {}};
  }
  if (pdk == "sg13g2" || pdk == "ihp-sg13g2") {
    return Bundled{"sg13g2",
                   "ihp-sg13g2",
                   "libs.tech/ngspice/models",
                   {},
                   "hsa",
                   {"psp103", "psp103_nqs", "r3_cmc", "mosvar", "cap_cmomi", "cap_cmomf"}};
  }
  return std::nullopt;
}

/// The `.lib` templates of a table: one per section variable, in table
/// order (gf180mcu's variables share one file).
std::vector<ModelLine> library_lines(const CornerTable& table) {
  std::vector<ModelLine> lines;
  for (const SectionVariable& v : table.variables) {
    lines.push_back(ModelLine{false, v.file, v.name});
  }
  return lines;
}

std::vector<std::string> library_files(const std::vector<ModelLine>& lines) {
  std::vector<std::string> files;
  for (const ModelLine& line : lines) {
    if (std::find(files.begin(), files.end(), line.file) == files.end()) {
      files.push_back(line.file);
    }
  }
  return files;
}

/// The section word of `variable` at `corner` (the default corner when
/// empty or unknown).
std::string section_word(const CornerTable& table, std::string_view corner, std::string_view variable) {
  const CornerDefinition* c = table.corner(corner);
  if (c == nullptr) {
    c = table.corner(table.default_corner);
  }
  if (c == nullptr) {
    return {};
  }
  for (const auto& [var, word] : table.words_of(*c)) {
    if (var == variable) {
      return word;
    }
  }
  return {};
}

/// A `.lib` line is written for an always-used variable only.
bool written(const ModelDescriptor& d, const ModelLine& line) {
  if (line.include || !d.corner_table) {
    return true;
  }
  const SectionVariable* v = d.corner_table->variable(line.variable);
  return v != nullptr && v->always_used;
}

bool is_behaviour(std::string_view command) {
  return command.starts_with(kBehaviourPrefix);
}

}  // namespace

diag::Outcome<ModelDescriptor> ModelDescriptor::load(std::string_view pdk) {
  const auto b = bundled(pdk);
  if (!b) {
    return diag::make("SIM-DECK-025", "no bundled model descriptor for PDK " + std::string{pdk});
  }
  auto table = bundled_corner_table(b->table);
  if (!table.ok()) {
    return table.error();
  }
  ModelDescriptor d;
  d.pdk = std::string{pdk};
  d.variant = std::string{b->variant};
  d.model_root = std::string{b->model_root};
  for (const std::string_view file : b->includes) {
    d.model_lines.push_back(ModelLine{true, std::string{file}, {}});
  }
  const std::vector<ModelLine> libraries = library_lines(table.value());
  d.model_lines.insert(d.model_lines.end(), libraries.begin(), libraries.end());
  d.model_libraries = library_files(d.model_lines);
  d.init_commands = {std::string{kBehaviourPrefix} + std::string{b->behaviour}};
  d.osdi.assign(b->osdi.begin(), b->osdi.end());
  d.version = std::string{kBundledVersion};
  for (const CornerDefinition& c : table.value().corners) {
    d.corners.push_back(c.name);
  }
  d.default_corner = table.value().default_corner;
  d.corner_table = std::move(table.value());
  return d;
}

std::string model_dir(const ModelDescriptor& descriptor, std::string_view root) {
  return (std::filesystem::path{std::string{root}} / descriptor.variant / descriptor.model_root)
      .lexically_normal()
      .generic_string();
}

std::vector<std::string> model_lines_at(const ModelDescriptor& descriptor, platform::FileSystem& files,
                                        std::string_view root, std::string_view corner) {
  const std::filesystem::path dir{model_dir(descriptor, root)};
  std::vector<std::string> lines;
  for (const ModelLine& line : descriptor.model_lines) {
    if (!written(descriptor, line)) {
      continue;
    }
    const std::filesystem::path file = dir / line.file;
    if (!files.exists(file)) {
      return {};
    }
    const std::string quoted = "\"" + file.generic_string() + "\"";
    if (line.include) {
      lines.push_back(".include " + quoted);
      continue;
    }
    const std::string word =
        descriptor.corner_table ? section_word(*descriptor.corner_table, corner, line.variable) : std::string{};
    lines.push_back(".lib " + quoted + (word.empty() ? std::string{} : " " + word));
  }
  return lines;
}

std::vector<std::string> engine_init_commands(const ModelDescriptor& descriptor) {
  std::vector<std::string> out;
  std::string behaviour = std::string{kBehaviourPrefix} + "hsa";
  for (const std::string& command : descriptor.init_commands) {
    if (is_behaviour(command)) {
      behaviour = command;
    } else {
      out.push_back(command);
    }
  }
  out.push_back(std::move(behaviour));
  return out;
}

diag::Status check_descriptor_commands(const ModelDescriptor& descriptor) {
  static constexpr std::array<std::string_view, 3> kAllowed{"set", "unset", "option"};
  for (const std::string& command : descriptor.init_commands) {
    const std::vector<std::string> words = spice_tokens(command);
    const std::string verb = words.empty() ? std::string{} : ascii_lower(words.front());
    if (std::find(kAllowed.begin(), kAllowed.end(), verb) == kAllowed.end()) {
      return diag::make("SIM-DECK-026", "PDK descriptor command not allowed: " + verb);
    }
  }
  return diag::Done{};
}

namespace {

/// The `initCommands` of a descriptor file's text; nullopt (with `reason`)
/// when the text is not a JSON object whose `initCommands` (optional) is an
/// array of strings.
std::optional<std::vector<std::string>> descriptor_commands(const std::string& text, std::string& reason) {
  const nlohmann::json json = nlohmann::json::parse(text, nullptr, false);
  if (json.is_discarded() || !json.is_object()) {
    reason = "not a JSON object";
    return std::nullopt;
  }
  std::vector<std::string> commands;
  const auto it = json.find("initCommands");
  if (it == json.end()) {
    return commands;
  }
  if (!it->is_array()) {
    reason = "initCommands is not an array";
    return std::nullopt;
  }
  for (const nlohmann::json& command : *it) {
    if (!command.is_string()) {
      reason = "initCommands holds a value that is not a string";
      return std::nullopt;
    }
    commands.push_back(command.get<std::string>());
  }
  return commands;
}

}  // namespace

diag::Status check_descriptor_file(platform::FileSystem& files, const std::filesystem::path& variant_dir) {
  const std::filesystem::path path = variant_dir / kDescriptorFile;
  if (!files.exists(path)) {
    return diag::Done{};
  }
  const auto malformed = [&path](const std::string& reason) {
    return diag::make("SIM-DECK-027", "PDK descriptor " + path.generic_string() + " is malformed: " + reason);
  };
  auto text = files.read_at_most(path, kMaxDescriptorBytes + 1);
  if (!text.ok()) {
    return malformed(text.error().text);
  }
  if (text.value().size() > kMaxDescriptorBytes) {
    return malformed("larger than " + std::to_string(kMaxDescriptorBytes) + " bytes");
  }
  std::string reason;
  auto commands = descriptor_commands(text.value(), reason);
  if (!commands) {
    return malformed(reason);
  }
  ModelDescriptor descriptor;
  descriptor.init_commands = std::move(*commands);
  return check_descriptor_commands(descriptor);
}

}  // namespace hefesto::sim
