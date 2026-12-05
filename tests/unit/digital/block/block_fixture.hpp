// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Shared fixtures of the block tests: a small technology named sky130A (LEF
// layers metal1/metal2, GDS 68/20 and 69/20, labels on 68/5, 10 nm internal
// units, a 10 nm manufacturing grid), a command session with its styles
// installed and a scratch project, and the hand-made run folders of
// tests/unit/digital/data (make_fixtures.py).
//
// Owner: BLOCK, IMPORT (core workstream).

#pragma once

#include <filesystem>
#include <memory>
#include <string>
#include <string_view>

#include "digital_fixture.hpp"
#include "hefesto/diag/sink.hpp"
#include "hefesto/digital/block/import/import.hpp"
#include "hefesto/digital/block/store/store.hpp"
#include "hefesto/mask/input/style.hpp"
#include "hefesto/mask/style/style.hpp"
#include "hefesto/tech/loader.hpp"

namespace hefesto::digital::test {

inline constexpr std::string_view kBlockTech = R"(tech
  format 35
  sky130A
end
version
  version 1.0.471
end
planes
  active,a
  metal1,m1
  metal2,m2
end
types
  active polysilicon,poly
  metal1 metal1,m1
  metal2 metal2,m2
end
contact
end
styles
  styletype mos
  metal1 20
  metal2 21
end
compose
end
connect
  m1 m1
  m2 m2
end
cifoutput
style gds
  scalefactor 10 nanometers
  gridlimit 5
  layer M1 m1
  calma 68 20
  layer M2 m2
  calma 69 20
end
cifinput
style gds
  scalefactor 10 nanometers
  layer m1 M1
  labels M1
  calma M1 68 20
  layer m1 M1PIN
  labels M1PIN port
  calma M1PIN 68 16
  calma M1PIN 68 5
  layer m2 M2
  calma M2 69 20
end
drc
end
extract
end
)";

inline std::shared_ptr<const tech::Technology> block_technology(std::string_view text = kBlockTech) {
  platform::MemoryFileSystem fs;
  diag::CollectingSink sink;
  auto loaded = tech::load_technology_text(text, "/t/sky130A.tech", fs, tech::LoadOptions{}, sink);
  if (!loaded.ok()) {
    for (const auto& d : sink.take()) {
      UNSCOPED_INFO(d.code << ": " << d.text);
    }
  }
  REQUIRE(loaded.ok());
  return loaded.value();
}

/// Copies the folder tree `from` into `to`.
inline void copy_tree(const std::filesystem::path& from, const std::filesystem::path& to) {
  std::filesystem::create_directories(to);
  std::filesystem::copy(from, to, std::filesystem::copy_options::recursive);
}

/// A session over the block technology with a scratch project folder.
struct BlockSession {
  Scratch scratch;
  Session session;
  std::filesystem::path project;

  explicit BlockSession(bool magic_compat = true, std::string_view tech = kBlockTech) : session(magic_compat) {
    editor::EditorState& e = session.editor;
    e.technology = block_technology(tech);
    diag::CollectingSink quiet;
    const compat::CompatSettings compat = session.project.compat;
    e.mask.output_styles = mask::read_output_styles(*e.technology, quiet, compat);
    e.mask.input_styles = mask::read_input_styles(*e.technology, compat, quiet);
    project = scratch.dir / "project";
    std::filesystem::create_directories(project);
    (void)open_project_blocks(e, project);
  }

  editor::EditorState& editor() { return session.editor; }
  BlockStore& store() { return block_store(session.editor); }

  /// The hand-made folder `name` of tests/unit/digital/data, copied into the scratch folder.
  std::filesystem::path fixture(std::string_view name) {
    const std::filesystem::path to = scratch.dir / "sources" / std::string{name};
    if (!std::filesystem::exists(to)) {
      copy_tree(data(name), to);
    }
    return to;
  }

  ProjectView view() { return project_view(session.editor, store().files()); }

  /// Plans and commits the import of a run's final/ folder.
  diag::Status import_final(std::string_view fixture_name, std::string name = {}) {
    ImportSource source;
    source.kind = ImportKind::run_final;
    source.path = fixture(fixture_name);
    source.name = std::move(name);
    auto plan = plan_import(source, view(), store().limits());
    if (!plan) {
      return plan.error();
    }
    return commit_import(session.editor, plan.value());
  }
};

}  // namespace hefesto::digital::test
