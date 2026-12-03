// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// tapeout-shuttle-packages: profile validation, with the inputs of
// TAPEOUT-SHUTTLE-01 (tests/data/tapeout/shuttle/profile/shuttle01/) and the
// package path rules of Q-TAPEOUT-24, in both magic-compat modes.

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <string>
#include <vector>

#include "hefesto/pdk/catalog.hpp"
#include "hefesto/tapeout/shuttle/profile/codes.hpp"
#include "hefesto/tapeout/shuttle/profile/reader.hpp"
#include "hefesto/tapeout/shuttle/profile/validate.hpp"
#include "profile_test_support.hpp"

namespace shuttle = hefesto::tapeout::shuttle;
namespace codes = hefesto::tapeout::shuttle::profile_codes;
namespace pdk = hefesto::pdk;
using shuttle::test::data_dir;
using shuttle::test::in_both_modes;
using shuttle::test::minimal_profile;
using shuttle::test::read_text;

namespace {

shuttle::ProgramProfile minimal() {
  auto profile = shuttle::read_profile(minimal_profile());
  REQUIRE(profile);
  return profile.value();
}

/// The code of validate_profile on the TAPEOUT-SHUTTLE-01 input `file`,
/// read then validated, or "accepted".
std::string case01(const char* file) {
  auto profile = shuttle::read_profile(read_text(data_dir() / "shuttle01" / file));
  if (!profile) {
    return profile.error().code;
  }
  const auto valid = shuttle::validate_profile(profile.value());
  return valid ? std::string{"accepted"} : valid.error().code;
}

std::string path_code(std::string_view path) {
  const auto status = shuttle::check_package_path(path);
  return status ? std::string{"accepted"} : status.error().code;
}

}  // namespace

TEST_CASE("TAPEOUT-SHUTTLE-01: profile inputs accepted and refused, in both modes",
          "[cap:tapeout-shuttle-packages][req:Program profile format]") {
  in_both_modes([](const auto& /*settings*/) {
    CHECK(case01("unknown-key.json") == "accepted");
    CHECK(case01("schema-error.json") == std::string{codes::kSchema});
    CHECK(case01("non-manufacturable.json") == std::string{codes::kPdk});
    CHECK(case01("traversal.json") == std::string{codes::kPackagePath});
    CHECK(case01("over-deep.json") == std::string{codes::kDepthLimit});
  });
}

TEST_CASE("TAPEOUT-SHUTTLE-01: an unknown key is accepted and kept",
          "[cap:tapeout-shuttle-packages][req:Program profile format]") {
  const auto profile = shuttle::read_profile(read_text(data_dir() / "shuttle01" / "unknown-key.json"));
  REQUIRE(profile);
  std::vector<std::string> paths;
  for (const auto& member : profile.value().extra) {
    paths.push_back(member.path);
  }
  std::sort(paths.begin(), paths.end());
  CHECK(paths == std::vector<std::string>{"/future_key", "/package/0/compress_level", "/pdk/foundry_note"});
}

TEST_CASE("TAPEOUT-SHUTTLE-01: a schema error names the member",
          "[cap:tapeout-shuttle-packages][req:Program profile format]") {
  const auto profile = shuttle::read_profile(read_text(data_dir() / "shuttle01" / "schema-error.json"));
  REQUIRE_FALSE(profile);
  CHECK(profile.error().text == "profile member /version: expected a positive integer");
}

TEST_CASE("Path traversal in a profile: the profile is refused, naming the path",
          "[cap:tapeout-shuttle-packages][req:Package input limits]") {
  const auto profile = shuttle::read_profile(read_text(data_dir() / "shuttle01" / "traversal.json"));
  REQUIRE(profile);
  in_both_modes([&](const auto& /*settings*/) {
    const auto valid = shuttle::validate_profile(profile.value());
    REQUIRE_FALSE(valid);
    CHECK(valid.error().code == codes::kPackagePath);
    CHECK(valid.error().text == "package path \"../../.ssh/config\" refused: '..' segment");
  });
}

TEST_CASE("a non-manufacturable PDK is refused", "[cap:tapeout-shuttle-packages][req:Program profile format]") {
  auto catalog = pdk::Catalog::from_json(R"({"families": [
      {"name": "sky130", "variants": [{"name": "sky130A", "libraries": [], "default": []}]},
      {"name": "edu45", "manufacturable": false, "variants": [{"name": "edu45", "libraries": [], "default": []}]}]})");
  REQUIRE(catalog);
  shuttle::ProgramProfile profile = minimal();
  profile.pdk = shuttle::PdkRule{"edu45", {"edu45"}, std::nullopt, std::nullopt};
  in_both_modes([&](const auto& /*settings*/) {
    const auto valid = shuttle::validate_profile(profile, &catalog.value());
    REQUIRE_FALSE(valid);
    CHECK(valid.error().code == codes::kPdk);
    CHECK(valid.error().text == "PDK family \"edu45\" is not manufacturable");
  });
  profile.pdk = shuttle::PdkRule{"sky130", {"sky130A"}, std::nullopt, std::nullopt};
  CHECK(shuttle::validate_profile(profile, &catalog.value()));
}

TEST_CASE("the PDK variants must belong to the family", "[cap:tapeout-shuttle-packages][req:Program profile format]") {
  shuttle::ProgramProfile profile = minimal();
  profile.pdk.variants = {"gf180mcuD"};
  auto valid = shuttle::validate_profile(profile);
  REQUIRE_FALSE(valid);
  CHECK(valid.error().code == codes::kPdk);
  CHECK(valid.error().text == "PDK variant \"gf180mcuD\" is not a variant of \"sky130\"");
  profile.pdk.variants.clear();
  valid = shuttle::validate_profile(profile);
  REQUIRE_FALSE(valid);
  CHECK(valid.error().code == codes::kPdk);
}

TEST_CASE("package path rules, in both modes", "[cap:tapeout-shuttle-packages][req:Package input limits]") {
  const std::string pkg = std::string{codes::kPackagePath};
  in_both_modes([&](const auto& /*settings*/) {
    for (const char* ok : {"info.yaml", "gds/{top}.gds", "a/b/c.txt", ".github/workflows/gds.yaml", "a..b", "..a"}) {
      INFO(ok);
      CHECK(path_code(ok) == "accepted");
    }
    const std::vector<std::string_view> refused{"",     "/etc/passwd", "../x", "a/../b", "a/./b",
                                                "./a",  "a//b",        "a/",   "a\\b",   "c:/x",
                                                std::string_view{"a\0b", 3}};
    for (const std::string_view bad : refused) {
      INFO(std::string{bad});
      CHECK(path_code(bad) == pkg);
    }
    CHECK(path_code(std::string(255, 's')) == "accepted");
    CHECK(path_code(std::string(256, 's')) == pkg);
    std::string at_total;
    while (at_total.size() + 101 <= 1024) {
      at_total += std::string(100, 'p') + "/";
    }
    at_total += std::string(1024 - at_total.size(), 'f');
    CHECK(at_total.size() == 1024);
    CHECK(path_code(at_total) == "accepted");
    CHECK(path_code(at_total + "f") == pkg);
  });
  CHECK(shuttle::check_package_path("a\\b").error().text == "package path \"a\\b\" refused: backslash");
  CHECK(shuttle::check_package_path("a:b").error().text == "package path \"a:b\" refused: colon");
  CHECK(shuttle::check_package_path("a//b").error().text == "package path \"a//b\" refused: empty segment");
}

TEST_CASE("package entry limit: 256 entries, in both modes", "[cap:tapeout-shuttle-packages][req:Package input limits]") {
  shuttle::ProgramProfile profile = minimal();
  profile.package.clear();
  for (int i = 0; i < 256; ++i) {
    profile.package.push_back(shuttle::PackageEntry{"f" + std::to_string(i), shuttle::Generator::copy, true, {}});
  }
  in_both_modes([&](const auto& /*settings*/) {
    CHECK(shuttle::validate_profile(profile));
    shuttle::ProgramProfile over = profile;
    over.package.push_back(shuttle::PackageEntry{"f256", shuttle::Generator::copy, true, {}});
    const auto valid = shuttle::validate_profile(over);
    REQUIRE_FALSE(valid);
    CHECK(valid.error().code == codes::kPackageEntries);
    CHECK(valid.error().text.find("package entry limit") != std::string::npos);
  });
}

TEST_CASE("a copy source follows the package path rules", "[cap:tapeout-shuttle-packages][req:Package input limits]") {
  shuttle::ProgramProfile profile = minimal();
  profile.package.push_back(shuttle::PackageEntry{"docs/info.md", shuttle::Generator::copy, true, "/etc/shadow"});
  const auto valid = shuttle::validate_profile(profile);
  REQUIRE_FALSE(valid);
  CHECK(valid.error().code == codes::kPackagePath);
  CHECK(valid.error().text == "package path \"/etc/shadow\" refused: absolute path");
}

TEST_CASE("ids, aliases, slots, checks and package paths are unique",
          "[cap:tapeout-shuttle-packages][req:Program profile format]") {
  const auto duplicate = [](const shuttle::ProgramProfile& p) {
    const auto valid = shuttle::validate_profile(p);
    return valid ? std::string{} : valid.error().text;
  };
  shuttle::ProgramProfile profile = minimal();
  profile.aliases = {"test-minimal"};
  CHECK(duplicate(profile) == "profile id or alias \"test-minimal\" appears more than once");
  profile = minimal();
  profile.aliases = {"a", "a"};
  CHECK(duplicate(profile) == "profile id or alias \"a\" appears more than once");
  profile = minimal();
  profile.slots = {shuttle::Slot{"1x1", 1.0, 1.0, {}, {}}, shuttle::Slot{"1x1", 2.0, 2.0, {}, {}}};
  CHECK(duplicate(profile) == "slot name \"1x1\" appears more than once");
  profile = minimal();
  profile.checks = {shuttle::CheckItem{"drc", "A", {}, false, {}, {}, {}}, shuttle::CheckItem{"drc", "B", {}, false, {}, {}, {}}};
  CHECK(duplicate(profile) == "check id \"drc\" appears more than once");
  profile = minimal();
  profile.package.push_back(profile.package.front());
  CHECK(duplicate(profile) == "package path \"gds/{top}.gds\" appears more than once");
}

TEST_CASE("top rule forms", "[cap:tapeout-shuttle-packages][req:Program profile format]") {
  shuttle::ProgramProfile profile = minimal();
  const auto code = [&profile] {
    const auto valid = shuttle::validate_profile(profile);
    return valid ? std::string{"accepted"} : valid.error().code;
  };
  const std::string top = std::string{codes::kTopRule};
  profile.top = shuttle::TopRule{shuttle::TopRule::Kind::literal, {}, "", "", false, ""};
  CHECK(code() == top);
  profile.top.literals = {"a", ""};
  CHECK(code() == top);
  profile.top.literals = {"user_project_wrapper", "user_analog_project_wrapper"};
  CHECK(code() == "accepted");
  profile.top.default_name = "user_analog_project_wrapper";
  CHECK(code() == "accepted");
  profile.top.default_name = "chip_top";  // a literal rule's default must be one of its names
  CHECK(code() == top);
  profile.top = shuttle::TopRule{shuttle::TopRule::Kind::pattern, {}, "", "", true, "chip_top"};
  CHECK(code() == top);
  profile.top.pattern = "tt_um_*";
  CHECK(code() == "accepted");
  profile.top = shuttle::TopRule{shuttle::TopRule::Kind::from_field, {}, "", "", false, ""};
  CHECK(code() == top);
  profile.top.from_field = "top_cell_name";
  CHECK(code() == "accepted");
}

TEST_CASE("id and version are required", "[cap:tapeout-shuttle-packages][req:Program profile format]") {
  shuttle::ProgramProfile profile = minimal();
  profile.id.clear();
  CHECK(shuttle::validate_profile(profile).error().code == codes::kSchema);
  profile = minimal();
  profile.version = 0;
  CHECK(shuttle::validate_profile(profile).error().code == codes::kSchema);
}
