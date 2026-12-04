// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Read-only block cells, GDS output (digital-flow-block-import "Read-only
// block cells"; tasks.md 4.6; golden DF-IMP-10): a full-representation
// block cell carries GDS_FILE and GDS_START/GDS_END, so `gds write` of a
// layout using it copies the block's original structure bytes. The block
// cell is built directly, as the full representation leaves it, and
// written with the gds/write unit-test fixture.
// Owner: PLACE.

#include <catch2/catch_test_macros.hpp>

#include <string>
#include <vector>

#include "../../gds/write/write_fixture.hpp"
#include "hefesto/digital/block/properties.hpp"

namespace digital = hefesto::digital;

namespace {

using gds_write_test::Fixture;
namespace gds = hefesto::gds;
namespace db = hefesto::db;

/// A block GDS: structure `spm` holding two boundaries and a text label,
/// with the offsets the full representation records.
struct BlockGds {
  std::string bytes;
  std::uint64_t start = 0;  // after STRNAME (GDS_START)
  std::uint64_t end = 0;    // after ENDSTR (GDS_END)
};

BlockGds spm_gds() {
  gds::MemorySink sink;
  gds::RecordWriter w{sink};
  const auto i2 = [&](gds::RecordType t, const std::vector<std::int16_t>& v) { REQUIRE(w.write_int2(t, v).ok()); };
  const auto empty = [&](gds::RecordType t) { REQUIRE(w.write_empty(t).ok()); };
  const auto position = [&] {
    REQUIRE(w.flush().ok());
    return sink.position();
  };
  i2(gds::RecordType::header, {600});
  i2(gds::RecordType::bgnlib, std::vector<std::int16_t>(12, 1));
  REQUIRE(w.write_string(gds::RecordType::libname, "spm").ok());
  const std::array<double, 2> units{0.001, 1e-9};
  REQUIRE(w.write_real8(gds::RecordType::units, units).ok());
  i2(gds::RecordType::bgnstr, {124, 1, 2, 3, 4, 5, 124, 1, 2, 3, 4, 5});
  REQUIRE(w.write_string(gds::RecordType::strname, "spm").ok());
  BlockGds out;
  out.start = position();
  for (const std::int16_t layer : {std::int16_t{68}, std::int16_t{69}}) {
    empty(gds::RecordType::boundary);
    i2(gds::RecordType::layer, {layer});
    i2(gds::RecordType::datatype, {20});
    const std::array<std::int32_t, 10> xy{0, 0, 500, 0, 500, 300, 0, 300, 0, 0};
    REQUIRE(w.write_int4(gds::RecordType::xy, xy).ok());
    empty(gds::RecordType::endel);
  }
  empty(gds::RecordType::text);
  i2(gds::RecordType::layer, {68});
  i2(gds::RecordType::texttype, {5});
  const std::array<std::int32_t, 2> at{10, 10};
  REQUIRE(w.write_int4(gds::RecordType::xy, at).ok());
  REQUIRE(w.write_string(gds::RecordType::string, "VPWR").ok());
  empty(gds::RecordType::endel);
  empty(gds::RecordType::endstr);
  out.end = position();
  empty(gds::RecordType::endlib);
  REQUIRE(w.flush().ok());
  for (const std::byte b : sink.bytes()) {
    out.bytes.push_back(static_cast<char>(b));
  }
  return out;
}

}  // namespace

TEST_CASE("GDS output of a full-representation block copies the source structure bytes",
          "[cap:digital-flow-block-import][req:Read-only block cells][golden:DF-IMP-10]") {
  for (const bool compat : {true, false}) {
    INFO("magic-compat " << compat);
    Fixture f(compat);
    const BlockGds source = spm_gds();
    REQUIRE(f.fs.write_atomic("/spm_block.gds", source.bytes).ok());
    db::CellDef& top = f.cell("top");
    db::CellDef& spm = f.cell("spm");
    f.paint(spm, f.m1, db::Rect{0, 0, 4, 4});  // the representation's geometry is not what is written
    spm.properties().put(std::string{digital::kGdsFileProperty}, std::string{"/spm_block.gds"});
    spm.properties().put(std::string{digital::kGdsStartProperty}, std::to_string(source.start));
    spm.properties().put("GDS_END", std::to_string(source.end));
    spm.properties().put(std::string{digital::kBlockProperty}, std::string{"spm"});
    spm.flags().vendor_gds = true;
    spm.flags().no_edit = true;
    f.place(top, spm, db::translation(100, 0), {}, std::string{"u_spm"});
    const std::string out = f.write(top);
    REQUIRE(f.last.ok());
    const std::string body = source.bytes.substr(source.start, source.end - source.start);
    const std::size_t at = out.find(body);
    REQUIRE(at != std::string::npos);
    const auto names = gds_write_test::structure_names(gds_write_test::decode(out));
    CHECK(names == std::vector<std::string>{"spm", "top"});
  }
}
