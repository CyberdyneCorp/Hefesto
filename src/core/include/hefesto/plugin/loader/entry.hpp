// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The type of a plugin's entry point as the loader handles it
// (`hf_plugin_entry`, or `hf_plugin_entry_<prefix>` for a built-in), and the
// API version this host provides (hefesto/plugin.h, design D5).
// Owner: LOADER (m13-plugins design D3).

#pragma once

#include "hefesto/plugin.h"

namespace hefesto::plugin::loader {

using EntryFunction = hf_plugin_entry_fn;

inline constexpr char kEntrySymbol[] = "hf_plugin_entry";

inline constexpr int kHostApiMajor = HF_API_VERSION_MAJOR;
inline constexpr int kHostApiMinor = HF_API_VERSION_MINOR;

}  // namespace hefesto::plugin::loader
