// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// M9 security review (openspec/changes/m9-lvs-simulation task 18.1, design
// D22 and D2 "Replaceability"): only hefesto-simd may carry the macOS
// library-validation entitlement, which lets it load a user-rebuilt,
// ad-hoc signed libngspice-hefesto. The source tree (not the docs, the
// build trees or the caches) must name the entitlement in exactly one file,
// src/simd/hefesto-simd.entitlements, and only src/simd/CMakeLists.txt may
// sign with an entitlements file. The macOS packaging scripts (M13
// tapeout, Q-TAPEOUT-143/144) are the one exception: make_app.sh re-signs
// hefesto-simd with that same file after install_name_tool, and
// check_bundle.sh checks that it kept it. Every entitlements signing line
// there must name src/simd/hefesto-simd.entitlements and nothing else.
//
// Owner: SECURITY (M9 R10, BETA-EXIT workstream).

#include <catch2/catch_test_macros.hpp>

#include <filesystem>
#include <fstream>
#include <iterator>
#include <set>
#include <string>
#include <vector>

namespace {

namespace fs = std::filesystem;

// Built at run time so that this file does not hold the text it looks for.
const std::string kEntitlement = std::string{"com.apple.security.cs."} + "disable-library-validation";
const std::string kSignWithEntitlements = std::string{"--"} + "entitlements";

bool skipped_directory(const fs::path& path) {
  const std::string name = path.filename().string();
  return name.empty() || name[0] == '.' || name == "build" || name == "docs" || name == "openspec" ||
         name == "node_modules";
}

bool text_file(const fs::path& path) {
  static const std::set<std::string> kSkipped{".md", ".png", ".jpg", ".gds", ".oas", ".gz", ".zip", ".pdf", ".raw"};
  return kSkipped.count(path.extension().string()) == 0;
}

// The source-relative paths of the files under the source tree that hold `needle`.
std::set<std::string> files_naming(const std::string& needle) {
  const fs::path root{HEFESTO_SOURCE_DIR};
  std::set<std::string> found;
  for (auto it = fs::recursive_directory_iterator(root, fs::directory_options::skip_permission_denied);
       it != fs::recursive_directory_iterator(); ++it) {
    if (it->is_directory() && skipped_directory(it->path())) {
      it.disable_recursion_pending();
      continue;
    }
    if (!it->is_regular_file() || !text_file(it->path()) || it->file_size() > (std::uintmax_t{4} << 20U)) {
      continue;
    }
    std::ifstream in{it->path(), std::ios::binary};
    const std::string text{std::istreambuf_iterator<char>{in}, std::istreambuf_iterator<char>{}};
    if (text.find(needle) != std::string::npos) {
      found.insert(fs::relative(it->path(), root).generic_string());
    }
  }
  return found;
}

// The lines of `relative` (under the source tree) that hold `needle`.
std::vector<std::string> lines_naming(const std::string& relative, const std::string& needle) {
  std::ifstream in{fs::path{HEFESTO_SOURCE_DIR} / relative};
  std::vector<std::string> found;
  for (std::string line; std::getline(in, line);) {
    if (line.find(needle) != std::string::npos) {
      found.push_back(line);
    }
  }
  return found;
}

}  // namespace

TEST_CASE("Only hefesto-simd carries the library-validation entitlement",
          "[cap:simulation-engine-embedding][req:Worker confinement]") {
  CHECK(files_naming(kEntitlement) ==
        std::set<std::string>{"packaging/macos/check_bundle.sh", "src/simd/hefesto-simd.entitlements"});
  CHECK(files_naming(kSignWithEntitlements) ==
        std::set<std::string>{"packaging/macos/check_bundle.sh", "packaging/macos/make_app.sh",
                              "src/simd/CMakeLists.txt"});
}

TEST_CASE("The macOS packaging scripts sign and check only hefesto-simd with its entitlements",
          "[cap:simulation-engine-embedding][req:Worker confinement]") {
  for (const char* script : {"packaging/macos/make_app.sh", "packaging/macos/check_bundle.sh"}) {
    const std::vector<std::string> lines = lines_naming(script, kSignWithEntitlements);
    CHECK_FALSE(lines.empty());
    for (const std::string& line : lines) {
      INFO(script << ": " << line);
      CHECK((line.find("hefesto-simd.entitlements") != std::string::npos ||
             line.find("MacOS/hefesto-simd") != std::string::npos));
    }
  }
}
