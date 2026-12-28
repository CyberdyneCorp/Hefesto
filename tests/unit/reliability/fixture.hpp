// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Fixtures of the reliability tests: the technology
// tests/data/reliability/rel.tech (metal1..metal7, via1..via6, the metal1
// contacts, the resistor-terminal type rmetal2 and the fill type m2fill on
// metal2, the alias allm2), its extract style, and helpers.
//
// Owner: SCAFFOLD.

#pragma once

#include <catch2/catch_test_macros.hpp>

#include <fstream>
#include <memory>
#include <optional>
#include <sstream>
#include <string>
#include <vector>

#include "hefesto/compat/compat_settings.hpp"
#include "hefesto/diag/sink.hpp"
#include "hefesto/extract/tech/style.hpp"
#include "hefesto/mask/style/style.hpp"
#include "hefesto/platform/file_system.hpp"
#include "hefesto/tech/loader.hpp"
#include "hefesto/tech/technology.hpp"

namespace hefesto::test::rel {

struct Env {
  std::shared_ptr<const tech::Technology> technology;
  extract::ExtStyle style;
  std::optional<mask::OutputStyle> cif;

  [[nodiscard]] tech::TileType type(std::string_view name) const {
    const auto found = technology->find_type(name);
    REQUIRE(found.ok());
    return *found.id;
  }
};

inline std::string read_text(const std::string& path) {
  std::ifstream in(path, std::ios::binary);
  REQUIRE(in.good());
  std::stringstream ss;
  ss << in.rdbuf();
  return ss.str();
}

inline const Env& env() {
  static const Env e = [] {
    platform::MemoryFileSystem fs;
    diag::CollectingSink sink;
    auto loaded = tech::load_technology_text(read_text(std::string(HEFESTO_TEST_DATA_DIR) + "/rel.tech"),
                                             "/t/rel.tech", fs, tech::LoadOptions{}, sink);
    REQUIRE(loaded.ok());
    Env out;
    out.technology = loaded.value();
    for (const tech::RawSection& raw : out.technology->raw_sections()) {
      if (raw.name == "extract") {
        const extract::StyleTable table =
            extract::load_styles(raw, *out.technology, sink, compat::CompatSettings{});
        out.cif = mask::read_first_output_style(*out.technology);
        out.style = table.select(table.names().front())->micron_convert(out.cif ? &*out.cif : nullptr);
      }
    }
    return out;
  }();
  return e;
}

inline std::vector<std::string> codes_of(const std::vector<diag::Diagnostic>& diagnostics) {
  std::vector<std::string> out;
  for (const diag::Diagnostic& d : diagnostics) {
    out.push_back(d.code);
  }
  return out;
}

}  // namespace hefesto::test::rel
