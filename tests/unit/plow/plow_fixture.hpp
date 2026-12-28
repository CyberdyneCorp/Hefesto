// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Shared helpers of the plow unit tests: tests/data/plow/plow.tech with a
// `plowing` and a `drc` section appended, its DRC style compiled in one
// magic-compat mode, and the plow rule tables of that style.
// Owner: SCAFFOLD (openspec/changes/m12-plowing design D3).

#pragma once

#include <catch2/catch_test_macros.hpp>

#include <filesystem>
#include <fstream>
#include <memory>
#include <sstream>
#include <string>
#include <string_view>
#include <vector>

#include "hefesto/compat/compat_settings.hpp"
#include "hefesto/diag/sink.hpp"
#include "hefesto/drc/rules/cif_catalog.hpp"
#include "hefesto/drc/rules/style.hpp"
#include "hefesto/drc/types.hpp"
#include "hefesto/platform/file_system.hpp"
#include "hefesto/plow/tech/rules.hpp"
#include "hefesto/tech/loader.hpp"
#include "hefesto/tech/technology.hpp"

namespace hefesto::plow::test {

inline std::string read_text(const std::filesystem::path& path) {
  std::ifstream in(path, std::ios::binary);
  std::ostringstream out;
  out << in.rdbuf();
  return out.str();
}

struct Loaded {
  std::shared_ptr<const tech::Technology> tech;
  std::vector<diag::Diagnostic> messages;

  [[nodiscard]] bool ok() const noexcept { return tech != nullptr; }
  [[nodiscard]] std::size_t count(std::string_view code) const {
    std::size_t n = 0;
    for (const auto& d : messages) {
      n += d.code == code ? 1U : 0U;
    }
    return n;
  }
  [[nodiscard]] bool said(std::string_view code, std::string_view text) const {
    for (const auto& d : messages) {
      if (d.code == code && d.text == text) {
        return true;
      }
    }
    return false;
  }
  [[nodiscard]] tech::TileType type(std::string_view name) const {
    const auto found = tech->find_type(name);
    REQUIRE(found.ok());
    return *found.id;
  }
  [[nodiscard]] tech::PlaneId plane(std::string_view name) const {
    const auto found = tech->find_plane(name);
    REQUIRE(found.ok());
    return *found.id;
  }
  [[nodiscard]] tech::TypeMask mask(std::initializer_list<std::string_view> names) const {
    tech::TypeMask m;
    for (const auto name : names) {
      m.set(type(name));
    }
    return m;
  }
};

inline Loaded load_text(const std::string& text, bool magic_compat = true) {
  platform::MemoryFileSystem fs;
  diag::CollectingSink sink;
  tech::LoadOptions options;
  options.magic_compat = magic_compat;
  auto loaded = tech::load_technology_text(text, "/t/plow.tech", fs, options, sink);
  Loaded out;
  out.messages = sink.take();
  if (loaded.ok()) {
    out.tech = loaded.value();
  } else {
    for (const auto& d : out.messages) {
      UNSCOPED_INFO(d.code << ": " << d.text);
    }
  }
  return out;
}

/// plow.tech with `plowing` (when given) and `drc` sections appended.
inline Loaded plow_tech(std::string_view plowing, std::string_view drc = {}, bool magic_compat = true) {
  std::string text = read_text(std::filesystem::path{HEFESTO_TEST_DATA_DIR} / "plow.tech");
  if (!plowing.empty()) {
    text += "\nplowing\n" + std::string{plowing} + "end\n";
  }
  text += "\ndrc\n" + std::string{drc} + "end\n\nextract\nend\n";
  return load_text(text, magic_compat);
}

inline compat::CompatSettings compat_mode(bool magic_compat) {
  compat::CompatSettings c;
  c.magic_compat = magic_compat;
  return c;
}

/// The default DRC style of `technology` compiled in one mode, at `grid`.
inline std::shared_ptr<const drc::RuleSet> compile(const tech::Technology& technology, bool magic_compat,
                                                   tech::GridScale grid = {}) {
  diag::CollectingSink sink;
  const drc::CifCatalog cif = drc::CifCatalog::from_technology(technology, sink);
  auto rules = drc::load_style(technology, drc::style_list(technology).default_style(), grid, cif,
                               compat_mode(magic_compat), sink);
  REQUIRE(rules != nullptr);
  REQUIRE(rules->plow_rules() != nullptr);
  return rules;
}

}  // namespace hefesto::plow::test
