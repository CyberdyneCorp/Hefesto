// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The bundled LibreLane variable catalogue (capability digital-flow-run
// "Configuration editor"; Q-DIGITAL-20): `assets/digital/librelane-<version>-
// variables.json`, generated in CI from the pinned LibreLane release and
// embedded in the core, gives each variable's type, default, units and
// documentation. Values are checked against the type before they are saved
// (DIGITAL-CONFIG-003) and keys that are no variable of the version are
// warnings (DIGITAL-CONFIG-004), only for a version with a catalogue (an
// untested version has none: no types, no unknown-key warnings). No process
// is started to describe variables. Values that are LibreLane preprocessor
// expressions (`expr::`, `ref::`, `refg::`, `pdk_dir::`, `dir::`) are not
// evaluated and not type-checked (Hefesto never evaluates them).
//
// Owner: CONFIG.

#pragma once

#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "hefesto/diag/outcome.hpp"
#include "hefesto/digital/config/config.hpp"

namespace hefesto::digital::config {

/// The LibreLane version whose catalogue the editor uses when no
/// installation is selected (Q-DIGITAL-59), and the default flow.
inline constexpr std::string_view kNewestTestedVersion = "3.0.17";
inline constexpr std::string_view kDefaultFlow = "Classic";

struct VariableInfo {
  std::string name;
  std::string type;          // as the catalogue writes it, e.g. "Decimal", "List[Path]?", "'a'｜'b'"
  std::string default_text;  // the default as JSON text ("null" when none)
  std::string units;
  std::string description;
  bool optional = false;
  bool pdk = false;
  std::vector<std::string> deprecated_names;
};

class VariableCatalogue {
 public:
  [[nodiscard]] const std::string& version() const noexcept { return version_; }
  [[nodiscard]] const std::string& flow() const noexcept { return flow_; }
  /// The variable `name` (a deprecated name finds its variable), or nullptr.
  [[nodiscard]] const VariableInfo* find(std::string_view name) const;
  /// The flow's variables in catalogue order (the editor's key table).
  [[nodiscard]] const std::vector<const VariableInfo*>& flow_variables() const noexcept { return flow_variables_; }

 private:
  friend const VariableCatalogue* load_catalogue(std::string_view, std::string_view);
  std::string version_;
  std::string flow_;
  std::map<std::string, VariableInfo, std::less<>> variables_;
  std::map<std::string, std::string, std::less<>> deprecated_;  // old name -> variable
  std::vector<const VariableInfo*> flow_variables_;
};

/// The catalogue of LibreLane `version` and `flow`; nullptr when Hefesto has
/// none for that version (untested) or the flow is unknown to it.
[[nodiscard]] const VariableCatalogue* load_catalogue(std::string_view version,
                                                      std::string_view flow = kDefaultFlow);

/// The embedded text of a bundled file of assets/digital/ (for example
/// "librelane-3.0.17-steps.json"), or nullopt.
[[nodiscard]] std::optional<std::string_view> bundled_digital_asset(std::string_view file_name) noexcept;

/// The flow a configuration names (`meta.flow`), else kDefaultFlow.
[[nodiscard]] std::string config_flow(const ConfigDocument& doc);

/// Checks `value` against the type of variable `info`: DIGITAL-CONFIG-003
/// naming the variable and the expected type when it does not fit.
[[nodiscard]] diag::Status check_value(const VariableInfo& info, const ConfigNode& value);

/// Type errors (DIGITAL-CONFIG-003) and unknown keys (DIGITAL-CONFIG-004
/// warnings) of a whole document, top level and `pdk::`/`scl::` sections;
/// nothing without a catalogue or for a read-only document.
[[nodiscard]] std::vector<diag::Diagnostic> validate(const ConfigDocument& doc, const VariableCatalogue* catalogue);

/// Sets the variable at `path` after checking its type (the editor's save
/// path): refused with DIGITAL-CONFIG-003 on a wrong type (the document is
/// unchanged); a key unknown to the catalogue is set with a DIGITAL-CONFIG-004
/// warning, returned. Without a catalogue nothing is checked.
[[nodiscard]] diag::Outcome<std::vector<diag::Diagnostic>> set_variable(ConfigDocument& doc, const ConfigPath& path,
                                                                        const ConfigNode& value,
                                                                        const VariableCatalogue* catalogue);

/// The value a script word stands for, by the variable's type (Q-DIGITAL-59):
/// numbers when the word is a JSON number, booleans from true/false/yes/no/
/// on/off/1/0, lists from a Tcl list, otherwise a string; without a type a
/// JSON number, true/false or null as such and anything else a string.
/// A list word that is not a Tcl list gives DIGITAL-CONFIG-003.
[[nodiscard]] diag::Outcome<ConfigNode> value_from_word(std::string_view word, const VariableInfo* info);

}  // namespace hefesto::digital::config
