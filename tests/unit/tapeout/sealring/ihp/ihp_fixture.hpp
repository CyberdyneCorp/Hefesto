// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// IHP test fixtures: a console session whose technology is the pinned
// ihp-sg13g2 PDK's (copied from .cache/pdks into the in-memory file system
// at /pdk/ihp-sg13g2/libs.tech/magic and loaded as the PDK's magicrc does:
// `scalegrid 1 2`, `tech load`), and the captured golden outputs of the
// TAPEOUT-SEAL IHP cases. Tests skip when the pinned `ihp` set is absent.
// Owner: IHP.

#pragma once

#include <catch2/catch_test_macros.hpp>

#include <filesystem>
#include <memory>
#include <optional>
#include <string>
#include <string_view>

#include "hefesto/platform/file_system.hpp"
#include "hefesto/tapeout/sealring/ihp/ihp.hpp"
#include "reference_data.hpp"
#include "sealring_fixture.hpp"

namespace hefesto::tapeout::sealring::test {

inline const platform::Path kIhpMagic{"/pdk/ihp-sg13g2/libs.tech/magic"};

/// The PDK files the IHP generator reads.
inline constexpr std::string_view kIhpFiles[] = {
    "ihp-sg13g2.tech",         "ihp-sg13g2-cifout.tech",  "ihp-sg13g2-cifin.tech", "ihp-sg13g2-drc.tech",
    "ihp-sg13g2-extract.tech", "sealring_side.tcl",       "sealring_corner.tcl"};

/// A console on the pinned ihp-sg13g2 technology, or nullptr (with a SKIP)
/// when the pinned `ihp` set is not in .cache/pdks.
inline std::unique_ptr<Console> ihp_console() {
  const auto variant = hefesto::test::pinned_ihp_sg13g2();
  if (!variant) {
    return nullptr;
  }
  auto c = std::make_unique<Console>("ihp-sg13g2", false);
  platform::LocalFileSystem disk;
  for (const std::string_view name : kIhpFiles) {
    auto text = disk.read(*variant / "libs.tech/magic" / std::string{name});
    REQUIRE(text.ok());
    REQUIRE(c->fs().write_atomic(kIhpMagic / std::string{name}, text.value()).ok());
  }
  REQUIRE(c->run("scalegrid 1 2").ok());
  const auto loaded = c->run("tech load " + (kIhpMagic / "ihp-sg13g2.tech").string());
  INFO(first_code(loaded) << ": " << first_text(loaded));
  REQUIRE(loaded.ok());
  return c;
}

/// A captured expected file of a golden case, if present.
inline std::optional<std::string> golden_expected(std::string_view case_id, std::string_view file) {
  platform::LocalFileSystem disk;
  const auto text = disk.read(std::filesystem::path{HEFESTO_SOURCE_DIR} / "tests/golden/TAPEOUT/cases" /
                              std::string{case_id} / "expected" / std::string{file});
  return text.ok() ? std::optional{text.value()} : std::nullopt;
}

/// A .mag text without its `timestamp` lines (the mag-timestamp mask).
inline std::string without_timestamps(std::string_view text) {
  std::string out;
  std::size_t at = 0;
  while (at < text.size()) {
    std::size_t end = text.find('\n', at);
    end = end == std::string_view::npos ? text.size() : end + 1;
    const std::string_view line = text.substr(at, end - at);
    if (!line.starts_with("timestamp ")) {
      out += line;
    }
    at = end;
  }
  return out;
}

}  // namespace hefesto::tapeout::sealring::test
