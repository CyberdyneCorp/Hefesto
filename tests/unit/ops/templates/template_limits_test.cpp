// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// hefesto-onboarding-and-help "Template format and limits" (Q-TAPEOUT-148;
// m13-operations task 10.1): the template.json format, the path rules and
// one test per limit. Every limit applies with magic-compat ON and OFF: each
// limit test runs `project new` in both modes on the refused template and
// checks that nothing is written.
//
// Owner: PROJECT.

#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>

#include <filesystem>
#include <string>

#include "../project/project_support.hpp"
#include "hefesto/ops/project/codes.hpp"
#include "hefesto/ops/project/project.hpp"
#include "hefesto/ops/templates/codes.hpp"
#include "hefesto/ops/templates/registry.hpp"
#include "hefesto/ops/templates/template.hpp"

namespace templates = hefesto::ops::templates;
namespace project = hefesto::ops::project;
namespace fs = std::filesystem;
using hefesto::test::ops::FakePdks;
using hefesto::test::ops::make_user_template;
using hefesto::test::ops::TempDir;
using hefesto::test::ops::write_file;

namespace {

constexpr const char* kTag = "[cap:hefesto-onboarding-and-help][req:Template format and limits]";

const std::string kOneFile = R"([{"source":"top.mag","dest":"{name}.mag"}])";

/// The registry of the built-in templates plus `<root>/user`.
templates::Registry registry_with(const fs::path& user) {
  auto registry = templates::Registry::builtin();
  registry.add_user_folder(user);
  return registry;
}

/// The refusal reason of the user template `id`, or an empty diagnostic.
hefesto::diag::Diagnostic refusal_of(const templates::Registry& registry, const fs::path& folder) {
  for (const auto& refused : registry.refused()) {
    if (refused.location == folder.string()) {
      return refused.reason;
    }
  }
  return {};
}

/// The refused template `id` is not offered, and `project new` with it
/// fails in both magic-compat modes with nothing written.
void expect_not_offered(const templates::Registry& registry, const std::string& id, const fs::path& root) {
  CHECK(registry.find(id, "sky130A") == nullptr);
  for (const bool magic_compat : {true, false}) {
    CAPTURE(magic_compat);
    hefesto::platform::LocalFileSystem files;
    FakePdks pdks;
    project::NewProjectRequest request{id,           "sky130A",    std::nullopt, root / "proj",
                                       std::nullopt, magic_compat, "none"};
    const auto created = project::create(request, registry, pdks, files);
    REQUIRE_FALSE(created.ok());
    CHECK(created.error().code == project::codes::kNoTemplate);
    CHECK_FALSE(fs::exists(root / "proj"));
  }
}

}  // namespace

TEST_CASE("every built-in template loads and is offered for its PDK", kTag) {
  const auto registry = templates::Registry::builtin();
  CHECK(registry.refused().empty());
  for (const char* variant : {"sky130A", "gf180mcuD", "ihp-sg13g2"}) {
    CAPTURE(variant);
    const auto offered = registry.list(variant);
    REQUIRE(offered.size() == 2);
    CHECK(offered[0]->manifest.id == "analog-block");
    CHECK(offered[1]->manifest.id == "empty-layout");
    CHECK(offered[0]->builtin);
    CHECK(offered[0]->manifest.kind == templates::Kind::analog_block);
    CHECK(offered[0]->manifest.top_cell == "{name}");
  }
}

TEST_CASE("template.json members are parsed", kTag) {
  const auto parsed = templates::parse_template(
      R"({"format":"hefesto-template/1","id":"blk","title":"T","description":"D","kind":"shuttle",
          "pdk":{"family":"sky130","variants":["sky130A","sky130B"]},"top_cell":"{name}_top",
          "files":[{"source":"a/b.txt","dest":"docs/{name}.txt","substitute":true}],
          "settings":{"units":"microns","magic-compat":false},"shuttle_program":"tinytapeout-sky130",
          "future":{"ignored":true}})",
      {}, "t");
  REQUIRE(parsed.ok());
  const auto& t = parsed.value();
  CHECK(t.id == "blk");
  CHECK(t.kind == templates::Kind::shuttle);
  CHECK(t.pdk_variants == std::vector<std::string>{"sky130A", "sky130B"});
  CHECK(t.serves("sky130B"));
  CHECK(t.files == std::vector<templates::TemplateFile>{{"a/b.txt", "docs/{name}.txt", true}});
  CHECK(t.settings == std::vector<std::pair<std::string, std::string>>{{"magic-compat", "off"}, {"units", "microns"}});
  CHECK(t.shuttle_program == "tinytapeout-sky130");
}

TEST_CASE("malformed template.json is refused with OPS-TEMPLATE-003", kTag) {
  for (const char* text : {
           "{", "[]", R"({"format":"hefesto-template/2"})",
           R"({"format":"hefesto-template/1","id":"x","kind":"bogus","top_cell":"t","pdk":{"family":"f","variants":["v"]},"files":[]})",
           R"({"format":"hefesto-template/1","id":"../x","kind":"shuttle","top_cell":"t","pdk":{"family":"f","variants":["v"]},"files":[]})",
           R"({"format":"hefesto-template/1","id":"x","kind":"shuttle","top_cell":"t","pdk":{"family":"f","variants":[]},"files":[]})",
           R"({"format":"hefesto-template/1","id":"x","kind":"shuttle","top_cell":"t","pdk":{"family":"f","variants":["v"]},"files":[{"source":"a","dest":"b","substitute":"yes"}]})",
       }) {
    CAPTURE(text);
    const auto parsed = templates::parse_template(text, {}, "t");
    REQUIRE_FALSE(parsed.ok());
    CHECK(parsed.error().code == templates::codes::kMalformed);
  }
}

TEST_CASE("Path traversal in a user template", kTag) {
  // Scenario: a user template whose file list has the destination ../../.profile
  // is refused with an OPS-TEMPLATE diagnostic naming the path, and is not offered.
  TempDir tmp;
  const auto folder =
      make_user_template(tmp.path() / "user", "evil", R"([{"source":"top.mag","dest":"../../.profile"}])");
  const auto registry = registry_with(tmp.path() / "user");
  const auto reason = refusal_of(registry, folder);
  CHECK(reason.code == templates::codes::kPath);
  CHECK(reason.text.find("../../.profile") != std::string::npos);
  REQUIRE(registry.refusal_warnings().size() == 1);
  CHECK(registry.refusal_warnings()[0].code == templates::codes::kRefused);
  for (const auto* offered : registry.list("sky130A")) {
    CHECK(offered->manifest.id != "evil");
  }
  expect_not_offered(registry, "evil", tmp.path());
}

TEST_CASE("limit: template.json over 64 KiB", kTag) {
  TempDir tmp;
  const auto folder = make_user_template(tmp.path() / "user", "big", kOneFile);
  std::string text = hefesto::test::ops::read_file(folder / "template.json");
  text.insert(text.size() - 1, ",\"pad\":\"" + std::string(64U * 1024U, 'x') + "\"");
  write_file(folder / "template.json", text);
  const auto registry = registry_with(tmp.path() / "user");
  const auto reason = refusal_of(registry, folder);
  CHECK(reason.code == templates::codes::kManifestSize);
  CHECK(reason.text.find("65536") != std::string::npos);
  expect_not_offered(registry, "big", tmp.path());
}

TEST_CASE("limit: template.json nesting deeper than 16", kTag) {
  TempDir tmp;
  const auto folder = make_user_template(tmp.path() / "user", "deep", kOneFile);
  std::string text = hefesto::test::ops::read_file(folder / "template.json");
  text.insert(text.size() - 1, ",\"pad\":" + std::string(16, '[') + std::string(16, ']'));
  write_file(folder / "template.json", text);
  const auto registry = registry_with(tmp.path() / "user");
  const auto reason = refusal_of(registry, folder);
  CHECK(reason.code == templates::codes::kDepth);
  CHECK(reason.text.find("16") != std::string::npos);
  expect_not_offered(registry, "deep", tmp.path());
  // Depth 16 exactly is accepted.
  const auto ok = templates::parse_template(
      R"({"format":"hefesto-template/1","id":"x","kind":"shuttle","top_cell":"t","pdk":{"family":"f","variants":["v"]},"files":[],"pad":)" +
          std::string(15, '[') + std::string(15, ']') + "}",
      {}, "t");
  CHECK(ok.ok());
}

TEST_CASE("limit: more than 256 files", kTag) {
  TempDir tmp;
  std::string list = "[";
  for (int i = 0; i < 257; ++i) {
    list += (i == 0 ? "" : ",") + std::string{R"({"source":"top.mag","dest":"f)"} + std::to_string(i) + "\"}";
  }
  list += "]";
  const auto folder = make_user_template(tmp.path() / "user", "many", list);
  const auto registry = registry_with(tmp.path() / "user");
  const auto reason = refusal_of(registry, folder);
  CHECK(reason.code == templates::codes::kFileCount);
  CHECK(reason.text.find("256") != std::string::npos);
  expect_not_offered(registry, "many", tmp.path());
}

TEST_CASE("limit: more than 16 MiB in all", kTag) {
  TempDir tmp;
  const std::string chunk(9U * 1024U * 1024U, 'x');
  const auto folder = make_user_template(tmp.path() / "user", "huge",
                                         R"([{"source":"a.bin","dest":"a.bin"},{"source":"b.bin","dest":"b.bin"}])",
                                         {{"a.bin", chunk}, {"b.bin", chunk}});
  const auto registry = registry_with(tmp.path() / "user");
  const auto reason = refusal_of(registry, folder);
  CHECK(reason.code == templates::codes::kTotalSize);
  CHECK(reason.text.find("16777216") != std::string::npos);
  expect_not_offered(registry, "huge", tmp.path());
}

TEST_CASE("limit: path rules on source and destination", kTag) {
  const std::string long_segment(256, 'a');
  std::string long_path;
  while (long_path.size() <= 1024) {
    long_path += "abcdefgh/";
  }
  long_path += "f";
  struct Case {
    std::string path;
    const char* rule;
  };
  const Case cases[] = {
      {"/etc/passwd", "is absolute"},          {"a/../b", "contains .."},
      {"a//b", "has an empty segment"},        {"a/", "has an empty segment"},
      {"./a", "has a . segment"},              {long_segment, "longer than 255"},
      {long_path, "longer than 1024"},         {"a\\b", "backslash"},
      {"", "is empty"},
  };
  for (const auto& c : cases) {
    for (const char* member : {"source", "dest"}) {
      CAPTURE(c.path, member);
      TempDir tmp;
      const std::string other = std::string{member} == "source" ? "dest" : "source";
      std::string escaped;
      for (const char ch : c.path) {
        if (ch == '\\') {
          escaped += "\\\\";
        } else {
          escaped += ch;
        }
      }
      const auto folder = make_user_template(tmp.path() / "user", "bad",
                                             "[{\"" + std::string{member} + "\":\"" + escaped + "\",\"" + other +
                                                 "\":\"top.mag\"}]");
      const auto registry = registry_with(tmp.path() / "user");
      const auto reason = refusal_of(registry, folder);
      CHECK(reason.code == templates::codes::kPath);
      CHECK(reason.text.find(c.rule) != std::string::npos);
      expect_not_offered(registry, "bad", tmp.path());
    }
  }
}

TEST_CASE("limit: no symbolic link in a template", kTag) {
  TempDir tmp;
  const auto user = tmp.path() / "user";
  // A listed file that is a symbolic link.
  const auto linked = make_user_template(user, "linkfile", R"([{"source":"top.mag","dest":"top.mag"}])", {});
  write_file(tmp.path() / "outside.mag", "magic\n<< end >>\n");
  fs::create_symlink(tmp.path() / "outside.mag", linked / "top.mag");
  // A listed file below a linked folder.
  const auto via_dir = make_user_template(user, "linkdir", R"([{"source":"sub/top.mag","dest":"top.mag"}])", {});
  write_file(tmp.path() / "real" / "top.mag", "magic\n<< end >>\n");
  fs::create_directory_symlink(tmp.path() / "real", via_dir / "sub");
  // The template folder itself is a link.
  const auto real = make_user_template(tmp.path() / "elsewhere", "linkself", kOneFile);
  fs::create_directory_symlink(real, user / "linkself");

  const auto registry = registry_with(user);
  for (const auto& folder : {linked, via_dir, user / "linkself"}) {
    CAPTURE(folder.string());
    const auto reason = refusal_of(registry, folder);
    CHECK(reason.code == templates::codes::kSymlink);
  }
  for (const char* id : {"linkfile", "linkdir", "linkself"}) {
    expect_not_offered(registry, id, tmp.path());
  }
}

TEST_CASE("duplicate and reserved destinations, missing files, taken ids", kTag) {
  TempDir tmp;
  const auto user = tmp.path() / "user";
  const auto dup = make_user_template(
      user, "dup", R"([{"source":"top.mag","dest":"x.mag"},{"source":"top.mag","dest":"x.mag"}])");
  const auto reserved = make_user_template(user, "reserved", R"([{"source":"top.mag","dest":"hefesto.project"}])");
  const auto missing = make_user_template(user, "missing", R"([{"source":"nope.mag","dest":"x.mag"}])");
  const auto taken = make_user_template(user, "analog-block", kOneFile);
  const auto registry = registry_with(user);
  CHECK(refusal_of(registry, dup).code == templates::codes::kDestination);
  CHECK(refusal_of(registry, reserved).code == templates::codes::kDestination);
  CHECK(refusal_of(registry, missing).code == templates::codes::kMissingFile);
  CHECK(refusal_of(registry, taken).code == templates::codes::kDuplicateId);
  CHECK(registry.find("analog-block", "sky130A")->builtin);
}

TEST_CASE("a valid user template is offered after the built-in ones", kTag) {
  TempDir tmp;
  make_user_template(tmp.path() / "user", "mine", kOneFile);
  const auto registry = registry_with(tmp.path() / "user");
  CHECK(registry.refused().empty());
  const auto offered = registry.list("sky130A");
  REQUIRE(offered.size() == 3);
  CHECK(offered[2]->manifest.id == "mine");
  CHECK_FALSE(offered[2]->builtin);
  CHECK(registry.list("gf180mcuD").size() == 2);
}
