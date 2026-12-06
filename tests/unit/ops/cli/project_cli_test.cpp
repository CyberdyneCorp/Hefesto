// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// `hefesto-cli --new-project` and the `project` command in a script session
// (capability hefesto-onboarding-and-help; Q-TAPEOUT-147, -149;
// m13-operations tasks 10.3 and 10.4):
// - against a PDK root holding only the empty variant folder of the pinned
//   sky130A version (the manager lists it as installed): creation, "Same
//   result from the wizard and the CLI", "Folder not empty" in both
//   magic-compat modes, a missing PDK;
// - against the pinned data sets in .cache/pdks (skipped without them):
//   every round-1 template instantiates, loads in Hefesto with no DRC error
//   and four ports on the analog block, and its schematics netlist through
//   `schematic netlist` when the PDK's xschem set is present.
//
// Owner: PROJECT.

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "app.hpp"
#include "hefesto/ops/project/project.hpp"
#include "project/project_support.hpp"

namespace cli = hefesto::cli;
namespace fs = std::filesystem;
using hefesto::test::ops::children;
using hefesto::test::ops::read_file;
using hefesto::test::ops::TempDir;
using hefesto::test::ops::tree_files;
using hefesto::test::ops::write_file;

namespace {

constexpr const char* kNewTag = "[cap:hefesto-onboarding-and-help][req:New-project command and atomic creation]";
constexpr const char* kTemplatesTag = "[cap:hefesto-onboarding-and-help][req:Templates and example designs]";
constexpr std::string_view kPin = "5740c4a81c42f9fe4af5ef2ee258a99151053d28";

std::string slurp(std::FILE* f) {
  std::string text;
  std::rewind(f);
  char buffer[4096];
  std::size_t n = 0;
  while ((n = std::fread(buffer, 1, sizeof buffer, f)) > 0) {
    text.append(buffer, n);
  }
  return text;
}

struct Run {
  int status = 0;
  std::string text;  // stdout then stderr
};

Run run_cli(const std::vector<std::string>& words) {
  std::vector<std::string_view> args;
  args.push_back("--no-log");
  for (const auto& word : words) {
    args.push_back(word);
  }
  std::FILE* out = std::tmpfile();
  std::FILE* err = std::tmpfile();
  REQUIRE(out != nullptr);
  REQUIRE(err != nullptr);
  const int status = cli::run(args, out, err);
  Run r{status, slurp(out) + slurp(err)};
  std::fclose(out);
  std::fclose(err);
  return r;
}

/// A PDK root with the empty sky130A folder of the pinned version.
fs::path fake_root(const fs::path& base) {
  const fs::path root = base / "pdk";
  fs::create_directories(root / "ciel/sky130/versions" / std::string{kPin} / "sky130A");
  return root;
}

struct PinnedSet {
  const char* family;
  const char* variant;
  const char* pin;
};

constexpr PinnedSet kSets[] = {
    {"sky130", "sky130A", "5740c4a81c42f9fe4af5ef2ee258a99151053d28"},
    {"gf180mcu", "gf180mcuD", "5740c4a81c42f9fe4af5ef2ee258a99151053d28"},
    {"ihp-sg13", "ihp-sg13g2", "5e6d592e4002946a4616f798c357f0f3c06cf3b6"},
};

const fs::path kCache = fs::path{HEFESTO_SOURCE_DIR} / ".cache" / "pdks";

/// Restores an environment variable at scope exit.
class EnvGuard {
 public:
  EnvGuard(const char* name, const std::string& value) : name_(name) {
    if (const char* old = std::getenv(name)) {
      old_ = old;
    }
    ::setenv(name, value.c_str(), 1);
  }
  EnvGuard(const EnvGuard&) = delete;
  EnvGuard& operator=(const EnvGuard&) = delete;
  ~EnvGuard() {
    if (old_) {
      ::setenv(name_, old_->c_str(), 1);
    } else {
      ::unsetenv(name_);
    }
  }

 private:
  const char* name_;
  std::optional<std::string> old_;
};

void check_layout(const fs::path& work, const PinnedSet& set, const std::string& name, bool analog) {
  const fs::path tech = kCache / "ciel" / set.family / "versions" / set.pin / set.variant / "libs.tech/magic" /
                        (std::string{set.variant} + ".tech");
  std::string script = "tech load " + tech.string() + " -noprompt; load " + (work / name / name).string() +
                       "; select top cell; drc check; drc catchup; puts \"RESULT drc [drc list count total]\"; ";
  if (analog) {
    script += "puts \"RESULT ports [port last]\"; ";
  }
  script += "quit";
  const Run r = run_cli({"-c", script});
  INFO(r.text);
  REQUIRE(r.status == 0);
  CHECK(r.text.find("RESULT drc 0\n") != std::string::npos);
  if (analog) {
    CHECK(r.text.find("RESULT ports 4\n") != std::string::npos);
  }
}

void check_netlists(const fs::path& work, const PinnedSet& set) {
  const fs::path xschem = kCache / "xschem/ciel" / set.family / "versions" / set.pin / set.variant;
  if (!fs::is_directory(xschem / "libs.tech/xschem")) {
    WARN("the " << set.variant << " xschem set is not in .cache/pdks: netlists not checked");
    return;
  }
  fs::create_directories(work / "pdk");
  fs::copy(xschem, work / "pdk" / set.variant, fs::copy_options::recursive);
  const EnvGuard root{"PDK_ROOT", (work / "pdk").string()};
  const EnvGuard cad_root{"CAD_ROOT", HEFESTO_SOURCE_DIR};  // the system symbols in assets/schematic
  std::string script = std::string{"schematic pdk "} + set.variant + "; ";
  for (const char* sch : {"analog_block", "tb_analog_block"}) {
    script += "schematic open " + (work / "analog_block" / (std::string{sch} + ".sch")).string() +
              "; schematic netlist " + (work / (std::string{sch} + ".spice")).string() +
              " -force; schematic close -discard; ";
  }
  const Run r = run_cli({"-c", script + "quit"});
  INFO(r.text);
  REQUIRE(r.status == 0);
  const std::string top = read_file(work / "analog_block.spice");
  const std::string tb = read_file(work / "tb_analog_block.spice");
  CHECK(top.find("*.iopin OUT") != std::string::npos);
  CHECK(tb.find("x1 IN OUT VDD 0 analog_block") != std::string::npos);
  CHECK(tb.find(".subckt analog_block IN OUT VDD VSS") != std::string::npos);
  CHECK(tb.find("tran 0.1n 40n") != std::string::npos);
}

}  // namespace

TEST_CASE("hefesto-cli --new-project creates the project", kNewTag) {
  TempDir tmp;
  const fs::path root = fake_root(tmp.path());
  const fs::path folder = tmp.path() / "amp";
  const Run r = run_cli({"--pdk-root", root.string(), "--new-project", folder.string(), "--template", "analog-block",
                         "--pdk", "sky130A@" + std::string{kPin}});
  INFO(r.text);
  REQUIRE(r.status == 0);
  CHECK(r.text.find("OPS-PROJECT-009") != std::string::npos);
  CHECK(tree_files(folder) ==
        std::vector<std::string>{"README.md", "amp.mag", "amp.sch", "amp.sym", "hefesto.project", "tb_amp.sch"});
}

TEST_CASE("Same result from the wizard and the CLI", kNewTag) {
  // The wizard issues ops::project::command_line(request) (task 15.3); the
  // same request given to hefesto-cli --new-project writes the same bytes.
  TempDir tmp;
  const fs::path root = fake_root(tmp.path());
  fs::create_directories(tmp.path() / "cli");
  fs::create_directories(tmp.path() / "wizard");
  hefesto::ops::project::NewProjectRequest request;
  request.template_id = "analog-block";
  request.pdk = "sky130A";
  request.pdk_version = std::string{kPin};
  request.folder = tmp.path() / "wizard" / "amp";
  const std::string line = hefesto::ops::project::command_line(request);
  CHECK(line == "project new -template analog-block -pdk sky130A@" + std::string{kPin} + " " +
                    request.folder.generic_string());
  // Tcl reaches the command as magic::project (the ops commands are exact-name
  // procedures, cmd::kScriptClient); the dispatcher runs `line` unchanged.
  const Run wizard = run_cli({"--pdk-root", root.string(), "-c", "magic::" + line + "; quit"});
  INFO(wizard.text);
  REQUIRE(wizard.status == 0);
  const Run cli_run = run_cli({"--pdk-root", root.string(), "--new-project", (tmp.path() / "cli" / "amp").string(),
                               "--template", "analog-block", "--pdk", "sky130A@" + std::string{kPin}});
  INFO(cli_run.text);
  REQUIRE(cli_run.status == 0);
  const auto files = tree_files(tmp.path() / "cli" / "amp");
  REQUIRE(files == tree_files(tmp.path() / "wizard" / "amp"));
  for (const auto& name : files) {
    CAPTURE(name);
    CHECK(read_file(tmp.path() / "cli" / "amp" / name) == read_file(tmp.path() / "wizard" / "amp" / name));
  }
}

// Regression (review of PR #189, finding 6): the wizard issues `-agent
// <provider>` from its Settings step, which `project new` rejected as an
// unknown option. Native: the same in both magic-compat modes.
TEST_CASE("project new takes the wizard's -agent provider into the project settings", kNewTag) {
  TempDir tmp;
  const fs::path root = fake_root(tmp.path());
  for (const char* mode : {"on", "off"}) {
    CAPTURE(mode);
    hefesto::ops::project::NewProjectRequest request;
    request.template_id = "analog-block";
    request.pdk = "sky130A";
    request.agent_provider = "offline";
    request.folder = tmp.path() / (std::string{"amp_"} + mode);
    const std::string line = hefesto::ops::project::command_line(request);
    const Run r = run_cli({"--pdk-root", root.string(), "-c",
                           std::string{"setting set magic-compat "} + mode + "; magic::" + line + "; quit"});
    INFO(r.text);
    REQUIRE(r.status == 0);
    CHECK(r.text.find("unknown option") == std::string::npos);
    CHECK(read_file(request.folder / "hefesto.project").find("\"agent-provider\"") != std::string::npos);
  }
  const Run bad = run_cli({"--pdk-root", root.string(), "-c",
                           "magic::project new -template analog-block -pdk sky130A -agent {a b} " +
                               (tmp.path() / "bad").string() + "; quit"});
  CHECK(bad.text.find("OPS-PROJECT-") != std::string::npos);
  CHECK_FALSE(fs::exists(tmp.path() / "bad"));
}

TEST_CASE("Folder not empty, from the CLI and from a script in both modes", kNewTag) {
  TempDir tmp;
  const fs::path root = fake_root(tmp.path());
  write_file(tmp.path() / "busy" / "keep.txt", "mine");
  const Run flag = run_cli({"--pdk-root", root.string(), "--new-project", (tmp.path() / "busy").string(), "--template",
                            "analog-block", "--pdk", "sky130A"});
  CHECK(flag.status == 2);
  CHECK(flag.text.find("OPS-PROJECT-002") != std::string::npos);
  for (const char* mode : {"on", "off"}) {
    CAPTURE(mode);
    const Run script = run_cli({"--pdk-root", root.string(), "-c",
                                std::string{"setting set magic-compat "} + mode +
                                    "; magic::project new -template analog-block -pdk sky130A " +
                                    (tmp.path() / "busy").string() + "; quit"});
    CHECK(script.text.find("OPS-PROJECT-002") != std::string::npos);
  }
  CHECK(tree_files(tmp.path() / "busy") == std::vector<std::string>{"keep.txt"});
  CHECK(read_file(tmp.path() / "busy" / "keep.txt") == "mine");
  CHECK(children(tmp.path()) == std::vector<std::string>{"busy", "pdk"});
}

TEST_CASE("a PDK that is not installed names the install command", kNewTag) {
  TempDir tmp;
  const fs::path root = fake_root(tmp.path());
  const Run r = run_cli({"--pdk-root", root.string(), "--new-project", (tmp.path() / "amp").string(), "--template",
                         "analog-block", "--pdk", "gf180mcuD"});
  CHECK(r.status == 2);
  CHECK(r.text.find("OPS-PROJECT-005") != std::string::npos);
  CHECK(r.text.find("pdk install gf180mcuD latest") != std::string::npos);
  CHECK(children(tmp.path()) == std::vector<std::string>{"pdk"});
}

TEST_CASE("project templates lists the offered templates", "[cap:hefesto-onboarding-and-help][req:Template format and limits]") {
  const Run r = run_cli({"-c", "puts [magic::project templates ihp-sg13g2]; quit"});
  INFO(r.text);
  CHECK(r.status == 0);
  CHECK(r.text.find("ihp-sg13g2/analog-block ihp-sg13g2/empty-layout") != std::string::npos);
}

TEST_CASE("every round-1 template loads DRC-clean in Hefesto and netlists", kTemplatesTag) {
  for (const auto& set : kSets) {
    CAPTURE(set.variant);
    const fs::path variant_dir = kCache / "ciel" / set.family / "versions" / set.pin / set.variant;
    if (!fs::exists(variant_dir / "libs.tech/magic" / (std::string{set.variant} + ".tech"))) {
      WARN("SKIPPED: the " << set.variant << " PDK set is not in .cache/pdks");
      continue;
    }
    TempDir tmp;
    for (const char* kind : {"empty-layout", "analog-block"}) {
      std::string name = kind;
      std::replace(name.begin(), name.end(), '-', '_');
      const Run made = run_cli({"--pdk-root", kCache.string(), "--new-project", (tmp.path() / name).string(),
                                "--template", kind, "--pdk", std::string{set.variant} + "@" + set.pin});
      INFO(made.text);
      REQUIRE(made.status == 0);
      check_layout(tmp.path(), set, name, std::string_view{kind} == "analog-block");
    }
    check_netlists(tmp.path(), set);
  }
}
