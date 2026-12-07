// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Reading a plugin's hf_format_desc (capability plugin-api, requirements
// "Importers and exporters", "Plugin input limits"): within struct_size,
// strings checked (4 KiB), at most 32 extensions, a known data kind, then
// FormatRegistry::validate. Used by register_importer/register_exporter
// and fuzz_plugin_abi_desc. Owner: IO (openspec/changes/m13-plugins
// design D3, D11).

#pragma once

#include <string_view>

#include "hefesto/diag/outcome.hpp"
#include "hefesto/plugin.h"
#include "hefesto/plugin/io/format_registry.hpp"

namespace hefesto::plugin::io {

[[nodiscard]] hefesto::diag::Outcome<FormatInfo> read_format_desc(const hf_format_desc& raw, std::string_view prefix);

}  // namespace hefesto::plugin::io
