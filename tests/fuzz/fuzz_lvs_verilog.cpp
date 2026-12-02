// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// libFuzzer target for the LVS structural Verilog reader, with the `.sim`
// and legacy `.ext` readers on the same bytes (capability
// lvs-netlist-input; openspec/changes/m9-lvs-simulation design D20, tasks.md
// 6.3; hefesto-testing-strategy "Parser fuzzing"). The first byte picks the
// options (netgen-compat, automatic black boxes, a SPICE read before, the
// default limits); the rest is the netlist, read once in memory and once as
// a file that includes itself, so macro recursion, include cycles, generate
// loops and every Verilog limit are exercised. The bus-width and
// elaborated-bit limits are lowered unless the mode asks for the defaults,
// so a short input cannot allocate gigabytes within the limits. Seeds are
// Hefesto-authored (corpus/fuzz_lvs_verilog/).
//
// Owner: LVSREAD.

#include <cstddef>
#include <cstdint>
#include <string>

#include "fuzz_common.hpp"
#include "hefesto/diag/sink.hpp"
#include "hefesto/lvs/read/reader.hpp"
#include "hefesto/platform/file_system.hpp"

namespace {

namespace lvs = hefesto::lvs;

lvs::ReadOptions options_for(std::uint8_t mode, hefesto::diag::DiagnosticSink& sink,
                             hefesto::platform::FileSystem& files) {
  lvs::ReadOptions options;
  options.sink = &sink;
  options.files = &files;
  options.netgen_compat = (mode & 1U) != 0;
  options.auto_blackbox = (mode & 2U) != 0;
  options.ignore = {{"fill", lvs::IgnoredClass::Kind::class_}, {"short", lvs::IgnoredClass::Kind::shorted}};
  if ((mode & 8U) == 0) {
    options.limits.bus_width = 4096;
    options.limits.elaborated_bits = 65536;
    options.limits.generate_iterations = 4096;
    options.limits.generate_tokens = 65536;
    options.limits.devices = 4096;
    options.limits.include_depth = 8;
    options.limits.logical_line = 1U << 16U;
  } else {
    // The default limits, except the elaborated bits and the generate-loop
    // iterations per read: a crafted generate loop that stops only at the
    // default 16777216 bits needs more than libFuzzer's 10 s per input under
    // ASan (CI run 46805523564; 69 s in a Debug build), and with 1048576
    // bits the same seed still took 9.8 s in a Debug build (CI run
    // 46815599428 timed out). The read stays bounded; the time budget is
    // the harness's, so this mode fuzzes the reader with 1048576 bits and
    // 16384 iterations (65536 still took 4.7 s in a Debug build).
    options.limits.elaborated_bits = std::uint64_t{1} << 20U;
    options.limits.generate_iterations = std::uint64_t{1} << 14U;
  }
  return options;
}

}  // namespace

extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t* data, std::size_t size) {
  const auto [mode, text] = hefesto::fuzz::split_mode(hefesto::fuzz::as_text(data, size));
  hefesto::diag::NullSink sink;
  hefesto::platform::MemoryFileSystem files;
  const std::string body{text};
  (void)files.write_atomic("/w/in.v", body);
  (void)files.write_atomic("/w/self.v", "`include \"in.v\"\n" + body);
  (void)files.write_atomic("/w/leaf.ext", body);
  const auto options = options_for(mode, sink, files);

  lvs::NetlistDb memory;
  if ((mode & 4U) != 0) {
    (void)lvs::read_netlist(memory, lvs::Source{"/w/cells.spice", ".subckt leaf a b\n.ends\n"}, lvs::Format::spice,
                            options);
  }
  (void)lvs::read_netlist(memory, lvs::Source{"/w/mem.v", body}, lvs::Format::verilog, options);

  lvs::NetlistDb file;
  (void)lvs::read_netlist(file, lvs::Source{"/w/self.v", std::nullopt}, lvs::Format::verilog, options);

  lvs::NetlistDb other;
  (void)lvs::read_netlist(other, lvs::Source{"/w/in.sim", body}, lvs::Format::sim, options);
  (void)lvs::read_netlist(other, lvs::Source{"/w/top.ext", "use leaf l0 1 0 0 0 1 0\n" + body}, lvs::Format::ext,
                          options);
  return 0;
}
