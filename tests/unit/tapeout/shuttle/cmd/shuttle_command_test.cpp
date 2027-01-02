// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The `shuttle` command (openspec/changes/m13-tapeout-shuttle tasks.md 9.1,
// 9.2): one test per subcommand with its structured result, the argument
// errors, and run_cli_shuttle's exit statuses ("Headless export in CI").
// This capability has no magic-compat branch: results are the same in both
// modes.
//
// Owner: CMD.

#include <catch2/catch_test_macros.hpp>

#include <filesystem>
#include <fstream>
#include <memory>
#include <random>
#include <sstream>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>

#include "hefesto/cmd/all_commands.hpp"
#include "hefesto/cmd/dispatcher.hpp"
#include "hefesto/cmd/registry.hpp"
#include "hefesto/db/hierarchy.hpp"
#include "hefesto/db/paint.hpp"
#include "hefesto/diag/sink.hpp"
#include "hefesto/editor/editor_state.hpp"
#include "hefesto/mask/style/style.hpp"
#include "hefesto/platform/services.hpp"
#include "hefesto/settings/project_settings.hpp"
#include "hefesto/tapeout/shuttle/cmd/commands.hpp"
#include "hefesto/tapeout/shuttle/ports/scripted_ports.hpp"
#include "hefesto/tech/technology.hpp"
#include "hefesto/ui/line.hpp"

namespace cmd = hefesto::cmd;
namespace db = hefesto::db;
namespace shuttle = hefesto::tapeout::shuttle;
namespace fs = std::filesystem;

#define COMMAND_TAGS "[cap:tapeout-shuttle-packages][req:Shuttle export command]"

namespace {

struct Scratch {
  fs::path root;
  Scratch() {
    std::random_device rd;
    root = fs::temp_directory_path() / ("hefesto-shuttle-cmd-" + std::to_string(rd()) + std::to_string(rd()));
    fs::create_directories(root);
  }
  Scratch(const Scratch&) = delete;
  Scratch& operator=(const Scratch&) = delete;
  ~Scratch() {
    std::error_code ec;
    fs::remove_all(root, ec);
  }
};

void write_file(const fs::path& path, std::string_view text) {
  fs::create_directories(path.parent_path());
  std::ofstream(path, std::ios::binary) << text;
}

std::string read_file(const fs::path& path) {
  std::ifstream in(path, std::ios::binary);
  std::ostringstream out;
  out << in.rdbuf();
  return out.str();
}

std::string info_yaml(const std::string& top) {
  std::string text = "project:\n  title: \"Counter\"\n  author: \"Hefesto\"\n  discord: \"\"\n  description: \"d\"\n"
                     "  language: \"Verilog\"\n  clock_hz: 0\n  tiles: \"1x1\"\n  top_module: \"" + top +
                     "\"\n  source_files:\n    - \"project.v\"\npinout:\n";
  for (const char* group : {"ui", "uo", "uio"}) {
    for (int i = 0; i < 8; ++i) {
      text += "  " + std::string{group} + "[" + std::to_string(i) + "]: \"\"\n";
    }
  }
  return text + "yaml_version: 6\n";
}

/// A session whose layout holds a Tiny Tapeout top `tt_um_x` (one port per
/// template pin, each on its own metal island) with a GDS output style.
struct Session {
  // The local disk, as in the desktop and the CLI: the package is written
  // there, and the sign-off checklist reads it and writes its run folder
  // through the session's file system.
  hefesto::platform::PortableServices services{hefesto::platform::PortableOptions{{}, {}, false, true}};
  hefesto::settings::ProjectSettings project;
  cmd::ScriptSession script{project};
  cmd::CommandRegistry registry;
  hefesto::editor::EditorState editor;
  std::unique_ptr<cmd::Dispatcher> dispatcher;
  hefesto::compat::CompatSettings compat;

  explicit Session(bool magic_compat) {
    REQUIRE(cmd::register_all_commands(registry));
    dispatcher = std::make_unique<cmd::Dispatcher>(registry, services.view(), project, script);
    dispatcher->set_editor(&editor);
    project.compat.magic_compat = magic_compat;
    compat.magic_compat = magic_compat;
    hefesto::tech::TechnologyBuilder b;
    b.set_name("shuttlecmd");
    REQUIRE(b.add_plane("metal1").ok());
    const auto m1 = b.add_type("metal1", "m1").value();
    auto technology = b.finalize().value();
    editor.technology = technology;
    editor.drc.compat = &compat;
    hefesto::mask::OutputStyle style;
    style.name = "gdsii";
    style.scale.scale_factor = 1;
    style.scale.expander = 1;
    hefesto::mask::OutputLayer layer;
    layer.name = "M1";
    hefesto::mask::LayerOp op;
    op.kind = hefesto::mask::OpKind::op_or;
    op.types.set(m1);
    layer.ops.push_back(op);
    layer.gds = hefesto::mask::GdsLayer{68, 20};
    style.layers.push_back(layer);
    style.radius = style.compute_halo();
    auto shared = std::make_shared<const hefesto::mask::OutputStyle>(style);
    editor.mask.output_styles.styles = {shared};
    editor.mask.output_styles.base = {shared};
    editor.mask.output_styles.current = 0;
    auto made = editor.cells.create("tt_um_x", technology->plane_count());
    REQUIRE(made.ok());
    db::CellDef& top = *made.value();
    top.flags().available = true;
    std::uint32_t index = 0;
    const auto port = [&](const std::string& name, db::PortClass c) {
      const db::Coord x = static_cast<db::Coord>(index) * 40;
      REQUIRE(db::paint_type(top, *technology, db::Rect{x, 0, x + 10, 10}, m1).ok());
      db::Label l;
      l.text = name;
      l.type = m1;
      l.rect = db::Rect{x, 0, x + 10, 10};
      l.port_directions = db::kPortNorth;
      l.port_class = c;
      l.port_index = index++;
      top.labels().push_back(l);
    };
    for (const char* bus : {"ui_in", "uo_out", "uio_in", "uio_out", "uio_oe"}) {
      for (int bit = 0; bit < 8; ++bit) {
        port(std::string{bus} + "[" + std::to_string(bit) + "]",
             std::string_view{bus} == "ui_in" || std::string_view{bus} == "uio_in" ? db::PortClass::input
                                                                                   : db::PortClass::output);
      }
    }
    for (const char* name : {"ena", "clk", "rst_n"}) {
      port(name, db::PortClass::input);
    }
    port("VGND", db::PortClass::bidirectional);
    port("VDPWR", db::PortClass::bidirectional);
    db::recompute_bbox(top);
  }

  cmd::CommandResult run(std::string_view line) {
    cmd::CommandResult last = cmd::CommandResult::success();
    for (auto& r : hefesto::ui::run_command_line(*dispatcher, line, cmd::Origin::script)) {
      last = std::move(r);
    }
    return last;
  }
};

/// The value of `key` in a Tcl dict value (a flat key/value list).
std::string dict_get(const cmd::Value& dict, std::string_view key) {
  const auto* list = std::get_if<cmd::Value::List>(&dict.data());
  REQUIRE(list != nullptr);
  for (std::size_t i = 0; i + 1 < list->size(); i += 2) {
    if ((*list)[i].to_string() == key) {
      return (*list)[i + 1].to_string();
    }
  }
  FAIL("no key " << key);
  return {};
}

bool has_code(const cmd::CommandResult& r, std::string_view code) {
  for (const auto& d : r.diagnostics) {
    if (d.code == code) {
      return true;
    }
  }
  return false;
}

}  // namespace

TEST_CASE("the shuttle command is registered once", COMMAND_TAGS) {
  cmd::CommandRegistry registry;
  REQUIRE(shuttle::register_shuttle_command(registry));
  CHECK_FALSE(shuttle::register_shuttle_command(registry));  // duplicate
  CHECK(registry.find("shuttle") != nullptr);
  cmd::CommandRegistry all;
  REQUIRE(cmd::register_all_commands(all));
  CHECK(all.find("shuttle") != nullptr);
}

TEST_CASE("shuttle profiles lists every profile with its source and verification", COMMAND_TAGS) {
  const Scratch s;
  for (const bool compat : {true, false}) {
    INFO("magic-compat " << compat);
    Session session{compat};
    const auto r = session.run("shuttle profiles -project " + s.root.string());
    REQUIRE(r.ok());
    const auto* list = std::get_if<cmd::Value::List>(&r.value.data());
    REQUIRE(list != nullptr);
    REQUIRE(list->size() == 7);
    CHECK(dict_get(list->front(), "id") == "chipfoundry-caravel");
    CHECK(dict_get(list->front(), "aliases") == "caravel-user-project");
    CHECK(dict_get(list->front(), "source") == "built-in");
    CHECK(dict_get(list->front(), "verified") == "2026-12-02");
  }
}

TEST_CASE("shuttle export writes the package and returns its summary", COMMAND_TAGS) {
  for (const bool compat : {true, false}) {
    INFO("magic-compat " << compat);
    const Scratch s;
    write_file(s.root / "proj/info.yaml", info_yaml("tt_um_x"));
    write_file(s.root / "proj/docs/info.md", "# x\n");
    Session session{compat};
    const auto r = session.run("shuttle export tinytapeout-sky130A " + (s.root / "out").string() + " -project " +
                               (s.root / "proj").string() + " -zip " + (s.root / "out.zip").string());
    REQUIRE(r.ok());
    CHECK(dict_get(r.value, "profile") == "tinytapeout-sky130A");
    CHECK(dict_get(r.value, "version") == "1");
    CHECK(dict_get(r.value, "top") == "tt_um_x");
    CHECK(dict_get(r.value, "ready") == "0");
    CHECK(dict_get(r.value, "exit") == "1");
    CHECK(dict_get(r.value, "manifest").size() == 64);
    CHECK(dict_get(r.value, "files") == "docs/info.md gds/tt_um_x.gds info.yaml lef/tt_um_x.lef src/project.v");
    CHECK(fs::exists(s.root / "out/MANIFEST.sha256"));
    CHECK(fs::exists(s.root / "out.zip"));
    CHECK(has_code(r, "TAPEOUT-SHUTTLE-403"));  // the readiness summary
    // Round 3 (task 11.1, Q-TAPEOUT-331): the command runs the sign-off
    // checklist adapter, not the stub; its run folder is <project>/signoff,
    // outside the package.
    CHECK_FALSE(has_code(r, "TAPEOUT-SHUTTLE-003"));
    CHECK(fs::is_directory(s.root / "proj/signoff"));
    CHECK_FALSE(fs::exists(s.root / "out/signoff"));
  }
}

TEST_CASE("shuttle export with a scripted ready sign-off is ready", COMMAND_TAGS) {
  const Scratch s;
  write_file(s.root / "proj/info.yaml", info_yaml("tt_um_x"));
  write_file(s.root / "proj/docs/info.md", "# x\n");
  shuttle::SignoffSummary ready;
  ready.ready = true;
  for (const char* id : {"magic-drc", "klayout-feol", "klayout-beol", "klayout-offgrid",
                         "klayout-pin-label-overlapping-drawing", "klayout-zero-area", "klayout-checks", "pin-check",
                         "boundary-check", "power-pin-check", "layer-check", "cell-name-check", "urpm-nwell-check",
                         "analog-pin-check", "verilog-syntax-check"}) {
    ready.items.push_back(shuttle::SignoffItem{id, "", "", shuttle::CheckResult::pass, shuttle::CheckSeverity::error, false, {}});
  }
  shuttle::set_command_ports(shuttle::ShuttlePorts{std::make_shared<shuttle::ScriptedSignoffPort>(ready),
                                                   std::make_shared<shuttle::StubSealRingPort>(),
                                                   std::make_shared<shuttle::StubFillPort>()});
  Session session{true};
  const auto r = session.run("shuttle export tinytapeout-sky130A " + (s.root / "out").string() + " -project " +
                             (s.root / "proj").string());
  shuttle::set_command_ports(std::nullopt);
  REQUIRE(r.ok());
  CHECK(dict_get(r.value, "blocking").empty());
  CHECK(dict_get(r.value, "ready") == "1");
  CHECK(dict_get(r.value, "exit") == "0");
}

TEST_CASE("shuttle validate and metadata work on the written package", COMMAND_TAGS) {
  const Scratch s;
  write_file(s.root / "proj/info.yaml", info_yaml("tt_um_x"));
  write_file(s.root / "proj/docs/info.md", "# x\n");
  Session session{false};
  const std::string out = (s.root / "out").string();
  REQUIRE(session.run("shuttle export tinytapeout-sky130A " + out + " -project " + (s.root / "proj").string()).ok());
  const auto v = session.run("shuttle validate tinytapeout-sky130A " + out);
  REQUIRE(v.ok());
  CHECK(dict_get(v.value, "clean") == "1");
  CHECK(dict_get(v.value, "top") == "tt_um_x");
  const auto get = session.run("shuttle metadata tinytapeout-sky130A " + out + " get project.title");
  REQUIRE(get.ok());
  CHECK(get.value.to_string() == "Counter");
  REQUIRE(session.run("shuttle metadata tinytapeout-sky130A " + out + " set project.title Inverter").ok());
  CHECK(read_file(s.root / "out/info.yaml").find("title: \"Inverter\"") != std::string::npos);
  // The edit invalidated the manifest, which is removed (Q-TAPEOUT-156).
  CHECK_FALSE(fs::exists(s.root / "out/MANIFEST.sha256"));
  const auto missing = session.run("shuttle metadata tinytapeout-sky130A " + out + " get project.nope");
  REQUIRE_FALSE(missing.ok());
  CHECK(missing.diagnostics.back().code == "TAPEOUT-SHUTTLE-402");
  const auto none = session.run("shuttle metadata waferspace-gf180mcu " + out + " get x");
  REQUIRE_FALSE(none.ok());
  CHECK(none.diagnostics.back().code == "TAPEOUT-SHUTTLE-402");
}

TEST_CASE("shuttle metadata set keeps booleans and integers plain", COMMAND_TAGS) {
  // Q-TAPEOUT-334 (regression): `set project.uses_vapwr true` wrote the
  // string "true", which PyYAML (and tt::validate) read as a string, so the
  // VAPWR rule never fired. A quoted value stays a string.
  for (const bool compat : {true, false}) {
    INFO("magic-compat " << compat);
    const Scratch s;
    write_file(s.root / "proj/info.yaml", info_yaml("tt_um_x"));
    Session session{compat};
    const std::string proj = (s.root / "proj").string();
    REQUIRE(session.run("shuttle metadata tinytapeout-sky130A " + proj + " set project.uses_vapwr true").ok());
    REQUIRE(session.run("shuttle metadata tinytapeout-sky130A " + proj + " set project.analog_pins 0").ok());
    REQUIRE(session.run("shuttle metadata tinytapeout-sky130A " + proj + " set project.title 42").ok());
    const std::string text = read_file(s.root / "proj/info.yaml");
    CHECK(text.find("uses_vapwr: true\n") != std::string::npos);
    CHECK(text.find("analog_pins: 0\n") != std::string::npos);
    CHECK(text.find("title: \"42\"") != std::string::npos);  // was quoted: stays a string
  }
}

TEST_CASE("shuttle metadata set keeps a field's type", COMMAND_TAGS) {
  // Regression (review of round 3): digits replacing a plain string, or
  // with leading zeros, were written as an integer: "007" became 7 and a
  // numeric title an int. The existing value's type is kept.
  for (const bool compat : {true, false}) {
    INFO("magic-compat " << compat);
    const Scratch s;
    std::string yaml = info_yaml("tt_um_x");
    yaml.insert(yaml.find("  title:"), "  family: counter\n  analog_pins: 0\n  uses_vapwr: false\n");
    write_file(s.root / "proj/info.yaml", yaml);
    Session session{compat};
    const std::string proj = (s.root / "proj").string();
    const std::string set = "shuttle metadata tinytapeout-sky130A " + proj + " set ";
    REQUIRE(session.run(set + "project.analog_pins 007").ok());  // a plain integer: no leading zeros
    REQUIRE(session.run(set + "project.family 42").ok());        // a plain string stays a string
    REQUIRE(session.run(set + "project.uses_vapwr 1").ok());     // a plain boolean takes no integer
    REQUIRE(session.run(set + "project.new_count 12").ok());     // a new key: an integer
    const std::string text = read_file(s.root / "proj/info.yaml");
    CHECK(text.find("analog_pins: \"007\"") != std::string::npos);
    CHECK(text.find("family: \"42\"") != std::string::npos);
    CHECK(text.find("uses_vapwr: \"1\"") != std::string::npos);
    CHECK(text.find("new_count: 12\n") != std::string::npos);
  }
}

TEST_CASE("shuttle argument errors", COMMAND_TAGS) {
  Session session{true};
  for (const std::string line :
       {"shuttle", "shuttle export", "shuttle export tinytapeout-sky130A", "shuttle export p f -bogus",
        "shuttle export p f -top", "shuttle validate p", "shuttle metadata p f get", "shuttle metadata p f put k v",
        "shuttle profiles extra"}) {
    INFO(line);
    const auto r = session.run(line);
    CHECK_FALSE(r.ok());
    REQUIRE_FALSE(r.diagnostics.empty());
    CHECK(r.diagnostics.back().code == "TAPEOUT-SHUTTLE-400");
  }
  const auto unknown = session.run("shuttle frobnicate");
  CHECK(unknown.diagnostics.back().code == "TAPEOUT-SHUTTLE-401");
  const Scratch s;
  const auto no_profile = session.run("shuttle export nope " + (s.root / "o").string());
  CHECK(no_profile.diagnostics.back().code == "TAPEOUT-SHUTTLE-113");
  CHECK_FALSE(fs::exists(s.root / "o"));
}

TEST_CASE("Headless export in CI", COMMAND_TAGS) {
  for (const bool compat : {true, false}) {
    INFO("magic-compat " << compat);
    const Scratch s;
    write_file(s.root / "proj/info.yaml", info_yaml("tt_um_x"));
    write_file(s.root / "proj/docs/info.md", "# x\n");
    Session session{compat};
    hefesto::diag::CollectingSink sink;
    shuttle::CliShuttleOptions options;
    options.profile = "tinytapeout-sky130A";
    options.folder = s.root / "out";
    options.project = s.root / "proj";
    CHECK(shuttle::run_cli_shuttle(options, session.editor, sink) == 1);  // written, not ready
    CHECK(fs::exists(s.root / "out/gds/tt_um_x.gds"));
    bool summary = false;
    for (const auto& d : sink.snapshot()) {
      summary = summary || d.text == "ready: no, the package is not ready";
    }
    CHECK(summary);
    // With the CLI's session the steps run through the session's ports, as
    // for the command; the package is the same.
    hefesto::diag::CollectingSink in_session;
    cmd::CommandContext ctx(session.services.view(), session.project, session.script, in_session, session.registry,
                            &session.editor);
    options.folder = s.root / "out-session";
    CHECK(shuttle::run_cli_shuttle(options, session.editor, in_session, {}, {}, &ctx) == 1);
    CHECK(read_file(s.root / "out-session/gds/tt_um_x.gds") == read_file(s.root / "out/gds/tt_um_x.gds"));
    CHECK(fs::is_directory(s.root / "proj/signoff"));
    options.folder = s.root / "out";
    // Nothing written: exit status 2.
    hefesto::diag::CollectingSink refused;
    options.top = "tt_um_absent";
    options.folder = s.root / "nothing";
    int loads = 0;
    CHECK(shuttle::run_cli_shuttle(options, session.editor, refused, [&loads](std::string_view) {
      ++loads;
      return false;
    }) == 2);
    CHECK(loads == 1);  // the loader was asked for the missing top
    CHECK_FALSE(fs::exists(s.root / "nothing"));
  }
}
