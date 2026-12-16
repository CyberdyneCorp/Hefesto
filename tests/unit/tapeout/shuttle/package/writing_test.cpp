// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// PACKAGE writing (openspec/changes/m13-tapeout-shuttle tasks.md 6.1-6.3):
// path templates with every placeholder and every rejected form, the target
// folder kinds, the atomic writer (symbolic links, interruption, re-export),
// MANIFEST.sha256 and the deterministic .zip with its limits. The
// capability has no magic-compat branch; the limits apply in both modes.
//
// Owner: PACKAGE.

#include <catch2/catch_test_macros.hpp>

#include <filesystem>
#include <optional>
#include <string>
#include <vector>

#include "hefesto/tapeout/shuttle/package/archive/manifest.hpp"
#include "hefesto/tapeout/shuttle/package/archive/zip.hpp"
#include "hefesto/tapeout/shuttle/package/fs/atomic_writer.hpp"
#include "hefesto/tapeout/shuttle/package/fs/paths.hpp"
#include "hefesto/tapeout/shuttle/package/fs/target.hpp"
#include "package_fixture.hpp"

using namespace shuttle_package_test;

namespace {

shuttle::Placeholders tt_values() {
  shuttle::Placeholders p;
  p.top = "tt_um_x";
  p.pdk = "sky130A";
  p.slot = "1x1";
  return p;
}

std::vector<std::string> paths_of(const std::vector<shuttle::PlannedFile>& files) {
  std::vector<std::string> out;
  for (const auto& f : files) {
    out.push_back(f.path);
  }
  return out;
}

shuttle::ProgramProfile one_entry(const std::string& path) {
  shuttle::ProgramProfile p = builtin("tinytapeout-sky130A");
  p.package = {shuttle::PackageEntry{path, shuttle::Generator::copy, true, std::nullopt}};
  return p;
}

}  // namespace

TEST_CASE("expand_paths fills {top}, {pdk} and {slot} of a Tiny Tapeout profile", "[cap:tapeout-shuttle-packages][req:Package layout templates]") {
  auto files = shuttle::expand_paths(builtin("tinytapeout-sky130A"), tt_values());
  REQUIRE(files.ok());
  CHECK(paths_of(files.value()) ==
        std::vector<std::string>{"info.yaml", "gds/tt_um_x.gds", "lef/tt_um_x.lef", "src/project.v", "docs/info.md"});
  auto pdk = shuttle::expand_template("tech/{pdk}/{slot}/{top}.def", tt_values());
  REQUIRE(pdk.ok());
  CHECK(pdk.value() == "tech/sky130A/1x1/tt_um_x.def");
}

TEST_CASE("expand_paths fills the IHP profile-defined placeholders", "[cap:tapeout-shuttle-packages][req:Package layout templates]") {
  shuttle::Placeholders p;
  p.top = "OPA1234";
  p.pdk = "ihp-sg13g2";
  p.extra = {{"version", "v.1.0.0"}, {"trl_kind", "Analog"}, {"netlist_ext", "spice"}};
  auto files = shuttle::expand_paths(builtin("ihp-openmpw"), p);
  REQUIRE(files.ok());
  CHECK(paths_of(files.value()) == std::vector<std::string>{"README.md", "doc/info.json", "doc/TRL-Analog.md",
                                                            "release/v.1.0.0/gds/OPA1234.gds",
                                                            "release/v.1.0.0/netlist/OPA1234.spice",
                                                            "release/v.1.0.0/doc/ReleaseNote.md"});
  CHECK(files.value()[2].source == std::optional<std::string>{"TRL-templates/TRL-Analog.md"});
  // A profile-defined placeholder with no value for this export is refused.
  p.extra.erase("netlist_ext");
  auto missing = shuttle::expand_paths(builtin("ihp-openmpw"), p);
  REQUIRE_FALSE(missing.ok());
  CHECK(missing.error().code == "TAPEOUT-SHUTTLE-301");
  CHECK(missing.error().text.find("{netlist_ext}") != std::string::npos);
}

TEST_CASE("expand_paths refuses every rejected form", "[cap:tapeout-shuttle-packages][req:Package input limits]") {
  struct Case {
    std::string path;
    std::string top;
    std::string code;
  };
  const std::vector<Case> cases{
      {"gds/{nope}.gds", "tt_um_x", "TAPEOUT-SHUTTLE-301"},   // unknown placeholder
      {"gds/{top.gds", "tt_um_x", "TAPEOUT-SHUTTLE-301"},     // unclosed
      {"gds/{top}.gds", "", "TAPEOUT-SHUTTLE-301"},           // no value
      {"gds/{top}.gds", "a/b", "TAPEOUT-SHUTTLE-300"},        // a value holding '/' (Q-TAPEOUT-159)
      {"{top}/x", "..", "TAPEOUT-SHUTTLE-300"},               // expands to a '..' segment
      {"{top}/x", ".", "TAPEOUT-SHUTTLE-300"},                // expands to a '.' segment
      {"gds/{top}.gds", "a:b", "TAPEOUT-SHUTTLE-300"},        // colon
      {"gds/{top}.gds", "a\\b", "TAPEOUT-SHUTTLE-300"},       // backslash
      {"gds/{top}.gds", std::string(300, 'x'), "TAPEOUT-SHUTTLE-300"},  // segment over 255 bytes
  };
  for (const Case& c : cases) {
    INFO(c.path << " top=" << c.top);
    shuttle::Placeholders p = tt_values();
    p.top = c.top;
    auto files = shuttle::expand_paths(one_entry(c.path), p);
    REQUIRE_FALSE(files.ok());
    CHECK(files.error().code == c.code);
  }
  shuttle::Placeholders nul = tt_values();
  nul.top = std::string{"a\0b", 3};
  CHECK(shuttle::expand_paths(one_entry("gds/{top}.gds"), nul).error().code == "TAPEOUT-SHUTTLE-300");
}

TEST_CASE("the layout format option rewrites the layout entry", "[cap:tapeout-shuttle-packages][req:Package layout templates]") {
  shuttle::Placeholders p;
  p.top = "chip_top";
  p.pdk = "gf180mcuD";
  p.slot = "0p5x1";
  for (const auto& [format, path] : std::vector<std::pair<std::string, std::string>>{
           {"gds", "chip_top.gds"}, {"gds.gz", "chip_top.gds.gz"}, {"oas", "chip_top.oas"}}) {
    p.layout_format = format;
    auto files = shuttle::expand_paths(builtin("waferspace-gf180mcu"), p);
    REQUIRE(files.ok());
    CHECK(files.value().front().path == path);
    CHECK(files.value().front().generator == *shuttle::layout_generator(format));
  }
  p.layout_format = "cif";
  CHECK(shuttle::expand_paths(builtin("waferspace-gf180mcu"), p).error().code == "TAPEOUT-SHUTTLE-329");
  shuttle::Placeholders q = tt_values();
  q.layout_format = "oas";
  CHECK(shuttle::expand_paths(one_entry("README.md"), q).error().code == "TAPEOUT-SHUTTLE-329");
}

TEST_CASE("inspect_target recognises empty, template clone and previous export folders",
          "[cap:tapeout-shuttle-packages][req:Package layout templates]") {
  const Scratch s;
  const auto profile = builtin("tinytapeout-sky130A");
  CHECK(shuttle::inspect_target(s / "missing", profile).value() == shuttle::TargetKind::empty);
  CHECK(shuttle::inspect_target(s.root, profile).value() == shuttle::TargetKind::empty);
  write_file(s / "clone/info.yaml", "project:\n");
  write_file(s / "clone/.github/workflows/gds.yaml", "on: push\n");
  CHECK(shuttle::inspect_target(s / "clone", profile).value() == shuttle::TargetKind::template_clone);
  write_file(s / "prev/MANIFEST.sha256", "# hefesto shuttle manifest tinytapeout-sky130A@1\n" + std::string(64, 'a') +
                                             "  gds/x.gds\n");
  auto prev = shuttle::inspect_target_info(s / "prev", profile);
  REQUIRE(prev.ok());
  CHECK(prev.value().kind == shuttle::TargetKind::previous_export);
  CHECK(prev.value().previous_files == std::vector<std::string>{"gds/x.gds"});
  write_file(s / "other/notes.txt", "mine\n");
  auto refused = shuttle::inspect_target(s / "other", profile);
  REQUIRE_FALSE(refused.ok());
  CHECK(refused.error().code == "TAPEOUT-SHUTTLE-302");
  // A manifest Hefesto did not write does not make a previous export.
  write_file(s / "foreign/MANIFEST.sha256", std::string(64, 'a') + "  x\n");
  CHECK(shuttle::inspect_target(s / "foreign", profile).error().code == "TAPEOUT-SHUTTLE-302");
  write_file(s / "file", "x");
  CHECK(shuttle::inspect_target(s / "file", profile).error().code == "TAPEOUT-SHUTTLE-302");
}

TEST_CASE("a manifest read back over its limits is not a previous export", "[cap:tapeout-shuttle-packages][req:Package input limits]") {
  const Scratch s;
  const auto profile = builtin("tinytapeout-sky130A");
  std::string big = "# hefesto shuttle manifest tinytapeout-sky130A@1\n";
  while (big.size() <= (std::size_t{1} << 20)) {
    big += std::string(64, 'b') + "  gds/x.gds\n";
  }
  write_file(s / "big/MANIFEST.sha256", big);
  CHECK(shuttle::inspect_target(s / "big", profile).error().code == "TAPEOUT-SHUTTLE-302");
  shuttle::ManifestLimits limits;
  limits.max_lines = 2;
  auto lines = shuttle::read_manifest("# hefesto shuttle manifest p@1\n" + std::string(64, 'c') + "  a\n" +
                                          std::string(64, 'c') + "  b\n",
                                      limits);
  REQUIRE_FALSE(lines.ok());
  CHECK(lines.error().code == "TAPEOUT-SHUTTLE-306");
  CHECK(shuttle::read_manifest("# hefesto shuttle manifest p@1\nxyz  a\n").error().code == "TAPEOUT-SHUTTLE-306");
  CHECK(shuttle::read_manifest("# hefesto shuttle manifest p@1\n" + std::string(64, 'c') + "  ../a\n").error().code ==
        "TAPEOUT-SHUTTLE-306");
}

TEST_CASE("a manifest path with a control character is refused", "[cap:tapeout-shuttle-packages][req:Package input limits]") {
  // Fuzz regression (fuzz_shuttle_manifest): a CR inside a path was read but
  // write_manifest refuses it, so the read-back could not be written again.
  for (const char c : {'\r', '\t', '\x01', '\x7f'}) {
    INFO(static_cast<int>(c));
    const std::string text = "# hefesto shuttle manifest p@1\n" + std::string(64, 'a') + "  docs/a" + c + "b\n";
    auto read = shuttle::read_manifest(text);
    REQUIRE_FALSE(read.ok());
    CHECK(read.error().code == "TAPEOUT-SHUTTLE-306");
    CHECK(read.error().text.find("control character") != std::string::npos);
  }
}

TEST_CASE("a manifest that lists a path twice is refused", "[cap:tapeout-shuttle-packages][req:Package input limits]") {
  // Fuzz regression (fuzz_shuttle_manifest): two digests for one path made
  // the reorder-invariant .zip of the read-back files differ by input order.
  const std::string twice = "# hefesto shuttle manifest p@1\n" + std::string(64, 'a') + "  docs/info.md\n" +
                            std::string(64, 'b') + "  gds/x.gds\n" + std::string(64, 'c') + "  docs/info.md\n";
  auto read = shuttle::read_manifest(twice);
  REQUIRE_FALSE(read.ok());
  CHECK(read.error().code == "TAPEOUT-SHUTTLE-306");
  CHECK(read.error().text.find("line 4") != std::string::npos);
}

TEST_CASE("inspect_target refuses a symbolic-link target", "[cap:tapeout-shuttle-packages][req:Package input limits]") {
  const Scratch s;
  fs::create_directories(s / "real");
  fs::create_directory_symlink(s / "real", s / "link");
  auto r = shuttle::inspect_target(s / "link", builtin("tinytapeout-sky130A"));
  REQUIRE_FALSE(r.ok());
  CHECK(r.error().code == "TAPEOUT-SHUTTLE-303");
}

TEST_CASE("the atomic writer writes files, then the sorted manifest last", "[cap:tapeout-shuttle-packages][req:Package layout templates]") {
  const Scratch s;
  {
    shuttle::AtomicPackageWriter w(s / "pkg", shuttle::ManifestHeader{"tinytapeout-sky130A", 1});
    REQUIRE(w.write("src/project.v", "module x;\nendmodule\n").ok());
    REQUIRE(w.write("gds/tt_um_x.gds", "GDS").ok());
    CHECK_FALSE(fs::exists(s / "pkg/MANIFEST.sha256"));
    auto sha = w.commit_manifest();
    REQUIRE(sha.ok());
    CHECK(sha.value() == shuttle::sha256_hex(read_file(s / "pkg/MANIFEST.sha256")));
  }
  CHECK(read_file(s / "pkg/MANIFEST.sha256") ==
        "# hefesto shuttle manifest tinytapeout-sky130A@1\n" + shuttle::sha256_hex("GDS") + "  gds/tt_um_x.gds\n" +
            shuttle::sha256_hex("module x;\nendmodule\n") + "  src/project.v\n");
  CHECK(tree(s / "pkg") == std::vector<std::string>{"MANIFEST.sha256", "gds/tt_um_x.gds", "src/project.v"});
}

TEST_CASE("the atomic writer never writes through a symbolic link", "[cap:tapeout-shuttle-packages][req:Package input limits]") {
  for (const bool compat : {true, false}) {
    INFO("magic-compat " << compat);  // the rule is the same in both modes
    const Scratch s;
    fs::create_directories(s / "pkg");
    fs::create_directories(s / "elsewhere");
    fs::create_directory_symlink(s / "elsewhere", s / "pkg/gds");
    shuttle::AtomicPackageWriter w(s / "pkg", shuttle::ManifestHeader{"p", 1});
    auto r = w.write("gds/tt_um_x.gds", "GDS");
    REQUIRE_FALSE(r.ok());
    CHECK(r.error().code == "TAPEOUT-SHUTTLE-303");
    CHECK(tree(s / "elsewhere").empty());
    CHECK(w.check("gds/tt_um_x.gds").error().code == "TAPEOUT-SHUTTLE-303");
    // A link as the final component is refused too.
    write_file(s / "elsewhere/target.v", "x");
    fs::create_symlink(s / "elsewhere/target.v", s / "pkg/project.v");
    CHECK(w.write("project.v", "y").error().code == "TAPEOUT-SHUTTLE-303");
    CHECK(read_file(s / "elsewhere/target.v") == "x");
  }
}

TEST_CASE("an interrupted write leaves no manifest and no temporary file", "[cap:tapeout-shuttle-packages][req:Package layout templates]") {
  const Scratch s;
  write_file(s / "pkg/MANIFEST.sha256", "# hefesto shuttle manifest p@1\n");
  {
    shuttle::AtomicPackageWriter w(s / "pkg", shuttle::ManifestHeader{"p", 1});
    REQUIRE(w.write("a.txt", "a").ok());
    // destroyed before commit_manifest(): the earlier manifest was removed
    // before the first write (Q-TAPEOUT-156) and no new one is written.
  }
  CHECK(tree(s / "pkg") == std::vector<std::string>{"a.txt"});
  // A stale temporary file of an earlier run is replaced, never followed.
  write_file(s / "pkg/b.txt.hefesto-tmp", "stale");
  {
    shuttle::AtomicPackageWriter w(s / "pkg", shuttle::ManifestHeader{"p", 1});
    REQUIRE(w.write("b.txt", "b").ok());
  }
  CHECK(tree(s / "pkg") == std::vector<std::string>{"a.txt", "b.txt"});
  CHECK(read_file(s / "pkg/b.txt") == "b");
}

TEST_CASE("keep lists a template clone's own file without rewriting it", "[cap:tapeout-shuttle-packages][req:Package layout templates]") {
  const Scratch s;
  write_file(s / "pkg/docs/info.md", "# My project\n");
  shuttle::AtomicPackageWriter w(s / "pkg", shuttle::ManifestHeader{"p", 1});
  REQUIRE(w.keep("docs/info.md").ok());
  REQUIRE(w.commit_manifest().ok());
  CHECK(read_file(s / "pkg/MANIFEST.sha256").find(shuttle::sha256_hex("# My project\n") + "  docs/info.md") !=
        std::string::npos);
  CHECK(w.write("MANIFEST.sha256", "x").error().code == "TAPEOUT-SHUTTLE-300");
}

TEST_CASE("the .zip is byte-identical across runs and extracts to the folder", "[cap:tapeout-shuttle-packages][req:Package layout templates]") {
  const std::vector<shuttle::ZipEntry> entries{{"src/project.v", "module x;\nendmodule\n"},
                                               {"MANIFEST.sha256", "# m\n"},
                                               {"gds/tt_um_x.gds", std::string(5000, 'g')},
                                               {"empty.txt", ""}};
  auto first = shuttle::build_zip(entries);
  std::vector<shuttle::ZipEntry> reversed(entries.rbegin(), entries.rend());
  auto second = shuttle::build_zip(reversed);
  REQUIRE(first.ok());
  REQUIRE(second.ok());
  CHECK(first.value() == second.value());
  const auto files = unzip(first.value());
  REQUIRE(files.size() == entries.size());
  for (const auto& e : entries) {
    CHECK(files.at(e.path) == e.bytes);
  }
  // Fixed fields: version made by 3.0 Unix, DOS date 1980-01-01, mode 0644.
  const std::string& z = first.value();
  const std::size_t central = z.find("PK\x01\x02");
  REQUIRE(central != std::string::npos);
  CHECK(static_cast<unsigned char>(z[central + 4]) == 30);
  CHECK(static_cast<unsigned char>(z[central + 5]) == 3);
  CHECK(static_cast<unsigned char>(z[central + 14]) == 0x21);
  CHECK(static_cast<unsigned char>(z[central + 40]) == 0xA4);
  CHECK(static_cast<unsigned char>(z[central + 41]) == 0x81);
  const Scratch s;
  write_file(s / "pkg/a.txt", "alpha");
  write_file(s / "pkg/b/c.txt", "gamma");
  REQUIRE(shuttle::write_zip(s / "pkg", std::vector<std::string>{"b/c.txt", "a.txt"}, s / "out.zip").ok());
  CHECK(unzip(read_file(s / "out.zip")) == std::map<std::string, std::string>{{"a.txt", "alpha"}, {"b/c.txt", "gamma"}});
  CHECK_FALSE(fs::exists(s / "out.zip.hefesto-tmp"));
}

TEST_CASE("the .zip limits stop the archive before it is written", "[cap:tapeout-shuttle-packages][req:Package input limits]") {
  for (const bool compat : {true, false}) {
    INFO("magic-compat " << compat);  // limits apply in both modes
    shuttle::ZipLimits limits;
    limits.max_entries = 2;
    const std::vector<shuttle::ZipEntry> three{{"a", "1"}, {"b", "2"}, {"c", "3"}};
    auto entries = shuttle::build_zip(three, limits);
    REQUIRE_FALSE(entries.ok());
    CHECK(entries.error().code == "TAPEOUT-SHUTTLE-307");
    CHECK(shuttle::ZipLimits{}.max_entries == 65535);
    CHECK(shuttle::ZipLimits{}.max_bytes == 0xFFFFFFFFULL);
    shuttle::ZipLimits small;
    small.max_bytes = 200;
    auto size = shuttle::build_zip(std::vector<shuttle::ZipEntry>{{"a", std::string(1000, 'x')}}, small);
    REQUIRE_FALSE(size.ok());
    CHECK(size.error().code == "TAPEOUT-SHUTTLE-308");
    const Scratch s;
    write_file(s / "pkg/a", "1");
    write_file(s / "pkg/b", "2");
    write_file(s / "pkg/c", "3");
    CHECK(shuttle::write_zip(s / "pkg", std::vector<std::string>{"a", "b", "c"}, s / "x.zip", limits).error().code ==
          "TAPEOUT-SHUTTLE-307");
    CHECK_FALSE(fs::exists(s / "x.zip"));
    CHECK_FALSE(fs::exists(s / "x.zip.hefesto-tmp"));
  }
}

TEST_CASE("a .zip with one path twice is refused, whatever the entry order", "[cap:tapeout-shuttle-packages][req:Package input limits]") {
  const std::vector<shuttle::ZipEntry> forward{{"a", "1"}, {"b", "2"}, {"a", "3"}};
  const std::vector<shuttle::ZipEntry> backward(forward.rbegin(), forward.rend());
  for (const auto* entries : {&forward, &backward}) {
    auto zip = shuttle::build_zip(*entries);
    REQUIRE_FALSE(zip.ok());
    CHECK(zip.error().code == "TAPEOUT-SHUTTLE-309");
  }
}
