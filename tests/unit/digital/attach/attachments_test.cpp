// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Attached views (digital-flow-block-import "Attached views"; tasks.md 4.8;
// golden DF-IMP-11): the inspector's attachment list (view, corner, size,
// hash, reveal path), the SHA-256 check at project open run off the UI
// thread, and the DIGITAL-BLOCK-009 warning naming a modified file while
// the block still loads. Blocks are stored in a scratch folder with
// manifests filled directly.
// Owner: PLACE.

#include <catch2/catch_test_macros.hpp>

#include <future>
#include <string>

#include "hefesto/digital/block/attach/attach.hpp"
#include "hefesto/digital/codes.hpp"
#include "hefesto/pdk/sha256.hpp"
#include "place/place_fixture.hpp"

namespace digital = hefesto::digital;
using digital::test::PlaceSession;
using digital::test::Scratch;

namespace {

std::string sha(std::string_view text) {
  hefesto::pdk::Sha256 h;
  h.update(text);
  return h.finish_hex();
}

digital::ViewFile stored(const Scratch& dir, const std::string& path, const std::string& text) {
  digital::test::write_file(dir.dir / path, text);
  return digital::ViewFile{path, sha(text), text.size()};
}

/// Block `name` in `dir` with a lef view, a lib view with two corners and a vh view.
void attachment_block(PlaceSession& s, const Scratch& dir, const std::string& name) {
  digital::BlockRecord record;
  record.name = name;
  record.dir = dir.dir;
  digital::Manifest m;
  m.name = name;
  digital::ViewEntry lef;
  lef.files = {stored(dir, "lef/" + name + ".lef", "MACRO x\nEND x\n")};
  digital::ViewEntry lib;
  lib.cornered = true;
  lib.corners["nom_tt_025C_1v80"] = {stored(dir, "lib/nom_tt_025C_1v80/" + name + ".lib", "library (tt) {}\n")};
  lib.corners["max_ss_100C_1v60"] = {stored(dir, "lib/max_ss_100C_1v60/" + name + ".lib", "library (ss) {}\n")};
  digital::ViewEntry vh;
  vh.files = {stored(dir, "vh/" + name + ".vh", "module x(); endmodule\n")};
  m.views = {{"lef", lef}, {"lib", lib}, {"vh", vh}};
  record.manifest = m;
  digital::block_store(s.editor).put(std::move(record));
}

}  // namespace

TEST_CASE("The inspector lists every attachment with its view, corner, size and hash",
          "[cap:digital-flow-block-import][req:Attached views]") {
  PlaceSession s;
  const Scratch dir;
  attachment_block(s, dir, "att_list");
  const auto list = digital::block_attachments(digital::block_store(s.editor), "att_list");
  REQUIRE(list.size() == 3);  // the lef view is a layout view, not an attachment
  CHECK(list[0].view == "lib");
  CHECK(list[0].corner == "max_ss_100C_1v60");
  CHECK(list[1].corner == "nom_tt_025C_1v80");
  CHECK(list[2].view == "vh");
  CHECK(list[2].corner.empty());
  CHECK(list[2].bytes == 22);
  CHECK(list[2].sha256 == sha("module x(); endmodule\n"));
  CHECK(list[2].reveal_path == dir.dir / "vh/att_list.vh");
  CHECK(digital::is_layout_view("gds"));
  CHECK_FALSE(digital::is_layout_view("klayout_gds"));
}

TEST_CASE("Modified attachment", "[cap:digital-flow-block-import][req:Attached views][golden:DF-IMP-11]") {
  PlaceSession s;
  const Scratch dir;
  attachment_block(s, dir, "att_mod");
  digital::BlockStore& store = digital::block_store(s.editor);
  CHECK(digital::verify_block_attachments(store, "att_mod").empty());
  digital::test::write_file(dir.dir / "lib/nom_tt_025C_1v80/att_mod.lib", "library (edited) {}\n");
  // Project open runs the check on a background task.
  auto pending = std::async(std::launch::async, [&store] { return digital::verify_block_attachments(store, "att_mod"); });
  const auto warnings = pending.get();
  REQUIRE(warnings.size() == 1);
  CHECK(warnings[0].code == digital::codes::kAttachmentHash);
  CHECK(warnings[0].severity == hefesto::diag::Severity::warning);
  CHECK(warnings[0].text.find("lib/nom_tt_025C_1v80/att_mod.lib") != std::string::npos);
  CHECK(warnings[0].text.find("no longer matches the manifest") != std::string::npos);
  // The block is still available (a warning, not an error).
  CHECK(store.find("att_mod")->manifest.has_value());
  bool listed = false;
  for (const auto& d : digital::verify_attachments(store)) {
    listed = listed || d.text.find("att_mod.lib") != std::string::npos;
  }
  CHECK(listed);
}

TEST_CASE("A missing or oversized attachment is reported, not read",
          "[cap:digital-flow-block-import][req:Attached views]") {
  PlaceSession s;
  const Scratch dir;
  attachment_block(s, dir, "att_big");
  digital::BlockStore& store = digital::block_store(s.editor);
  std::filesystem::remove(dir.dir / "vh/att_big.vh");
  const digital::Limits saved = store.limits();
  digital::Limits small = saved;
  small.view_file_bytes = 4;
  store.set_limits(small);
  const auto warnings = digital::verify_block_attachments(store, "att_big");
  store.set_limits(saved);
  REQUIRE(warnings.size() == 3);
  CHECK(warnings[0].text.find("larger than the view-file limit") != std::string::npos);
  CHECK(warnings[2].text.find("cannot be read") != std::string::npos);
}

// Round 3 (tasks.md 4.8): attachments are hashed in pieces, so a large view
// is verified with one piece in memory instead of the whole file.
TEST_CASE("An attachment larger than the hash piece is hashed in pieces",
          "[cap:digital-flow-block-import][req:Attached views]") {
  const Scratch dir;
  std::string text;
  for (std::size_t i = 0; text.size() < 3 * digital::kAttachmentHashChunk + 517; ++i) {
    text += "cell (c" + std::to_string(i) + ") { area : " + std::to_string(i % 97) + " ; }\n";
  }
  digital::test::write_file(dir.dir / "big.lib", text);
  hefesto::platform::LocalFileSystem local;
  const auto streamed = digital::attachment_sha256(local, dir.dir / "big.lib", text.size());
  REQUIRE(streamed.ok());
  CHECK(streamed.value() == sha(text));
  // In memory: the same digest from the whole file.
  hefesto::platform::MemoryFileSystem memory;
  REQUIRE(memory.write_atomic("/m/big.lib", text).ok());
  const auto whole = digital::attachment_sha256(memory, "/m/big.lib", text.size());
  REQUIRE(whole.ok());
  CHECK(whole.value() == streamed.value());
  // A file longer than the limit (grown after its size was checked) is not hashed.
  const auto capped = digital::attachment_sha256(local, dir.dir / "big.lib", text.size() - 1);
  REQUIRE_FALSE(capped.ok());
  CHECK(capped.error().text.find("longer than") != std::string::npos);
  CHECK_FALSE(digital::attachment_sha256(local, dir.dir / "missing.lib", 10).ok());
}

TEST_CASE("Modified attachment larger than the hash piece",
          "[cap:digital-flow-block-import][req:Attached views]") {
  PlaceSession s;
  const Scratch dir;
  std::string text(2 * digital::kAttachmentHashChunk + 3, 'x');
  digital::BlockRecord record;
  record.name = "att_large";
  record.dir = dir.dir;
  digital::Manifest m;
  m.name = "att_large";
  digital::ViewEntry spef;
  spef.files = {stored(dir, "spef/att_large.spef", text)};
  m.views = {{"spef", spef}};
  record.manifest = m;
  digital::block_store(s.editor).put(std::move(record));
  digital::BlockStore& store = digital::block_store(s.editor);
  CHECK(digital::verify_block_attachments(store, "att_large").empty());
  text.back() = 'y';  // the last piece differs
  digital::test::write_file(dir.dir / "spef/att_large.spef", text);
  const auto warnings = digital::verify_block_attachments(store, "att_large");
  REQUIRE(warnings.size() == 1);
  CHECK(warnings[0].text.find("no longer matches the manifest") != std::string::npos);
}
