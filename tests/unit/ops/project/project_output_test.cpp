// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Deterministic `project new` output (m13-operations tasks 10.3, 10.4,
// 17.1; design D20):
// - every built-in template, instantiated for its PDK at the pinned version,
//   gives the digests of tests/data/ops/project/digests.txt, the same list on
//   every CI platform (Linux x86_64, Linux aarch64, macOS);
// - the inputs of the golden cases OPS-TPL-01..06 are exactly the files
//   `project new` writes (tools/golden/authoring/ops_cases.py).
//
// Owner: PROJECT.

#include <catch2/catch_test_macros.hpp>

#include <filesystem>
#include <sstream>
#include <string>

#include "hefesto/ops/project/project.hpp"
#include "hefesto/ops/templates/registry.hpp"
#include "hefesto/pdk/manager.hpp"
#include "project_support.hpp"

namespace project = hefesto::ops::project;
namespace templates = hefesto::ops::templates;
namespace fs = std::filesystem;
using hefesto::test::ops::FakePdks;
using hefesto::test::ops::read_file;
using hefesto::test::ops::TempDir;
using hefesto::test::ops::tree_files;

namespace {

struct Instance {
  const char* variant;
  const char* kind;
  const char* golden;  // OPS-TPL case
};

constexpr Instance kInstances[] = {
    {"sky130A", "empty-layout", "OPS-TPL-01"},    {"sky130A", "analog-block", "OPS-TPL-02"},
    {"gf180mcuD", "empty-layout", "OPS-TPL-03"},  {"gf180mcuD", "analog-block", "OPS-TPL-04"},
    {"ihp-sg13g2", "empty-layout", "OPS-TPL-05"}, {"ihp-sg13g2", "analog-block", "OPS-TPL-06"},
};

fs::path create_demo(const fs::path& parent, const Instance& instance) {
  static const auto registry = templates::Registry::builtin();
  project::NewProjectRequest request;
  request.template_id = instance.kind;
  request.pdk = instance.variant;
  request.folder = parent / "demo";
  hefesto::platform::LocalFileSystem files;
  const auto created = project::create(request, registry, FakePdks{}, files);
  REQUIRE(created.ok());
  return request.folder;
}

}  // namespace

TEST_CASE("project new output is byte-identical on every platform",
          "[cap:hefesto-onboarding-and-help][req:New-project command and atomic creation]") {
  std::ostringstream digests;
  for (const auto& instance : kInstances) {
    TempDir tmp;
    const auto folder = create_demo(tmp.path(), instance);
    for (const auto& name : tree_files(folder)) {
      digests << instance.variant << '/' << instance.kind << '/' << name << ' '
              << hefesto::pdk::sha256_hex(read_file(folder / name)) << '\n';
    }
  }
  const std::string expected = read_file(fs::path{HEFESTO_TEST_DATA_DIR} / "project" / "digests.txt");
  INFO("actual digest list (tests/data/ops/project/digests.txt):\n" << digests.str());
  CHECK(digests.str() == expected);
}

TEST_CASE("the OPS-TPL golden inputs are the files project new writes",
          "[cap:hefesto-onboarding-and-help][req:Templates and example designs]") {
  for (const auto& instance : kInstances) {
    CAPTURE(instance.golden);
    TempDir tmp;
    const auto folder = create_demo(tmp.path(), instance);
    const fs::path input = fs::path{HEFESTO_SOURCE_DIR} / "tests/golden/OPS/cases" / instance.golden / "input";
    for (const auto& name : tree_files(folder)) {
      if (name == "hefesto.project") {
        continue;  // no reference reads it (ops_cases.py)
      }
      CAPTURE(name);
      REQUIRE(fs::exists(input / name));
      CHECK(read_file(input / name) == read_file(folder / name));
    }
  }
}
