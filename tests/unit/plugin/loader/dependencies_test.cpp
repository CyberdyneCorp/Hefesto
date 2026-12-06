// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// ELF and Mach-O dependency readers and the Q-PLUGIN-10 rule (m13-plugins
// task 6.4): one hand-built header per accepted and refused form,
// "Dependency outside the plugin" (the core half; the planted-library half
// is PLUGIN-SEC-06 in the CLI loader test), and the reader caps at and one
// past each cap in both magic-compat modes. Owner: LOADER.

#include <catch2/catch_test_macros.hpp>

#include <string>
#include <vector>

#include "hefesto/platform/file_system.hpp"
#include "hefesto/plugin/loader/codes.hpp"
#include "hefesto/plugin/loader/dependencies.hpp"
#include "hefesto/plugin/loader/native_loader.hpp"
#include "loader/binary_builders.hpp"

using namespace hefesto;
using namespace hefesto::plugin;
using namespace hefesto::plugin::loader;
using namespace hefesto::plugin::test;

namespace {

constexpr const char* kTags =
    "[cap:plugin-security-and-platforms][req:Native library dependency resolution]";
constexpr const char* kLimitTags =
    "[cap:plugin-security-and-platforms][req:Native library dependency resolution][limit]";

std::vector<std::string> names(std::size_t n, const std::string& stem) {
  std::vector<std::string> out;
  for (std::size_t i = 0; i < n; ++i) {
    out.push_back(stem + std::to_string(i));
  }
  return out;
}

}  // namespace

TEST_CASE("ELF: DT_NEEDED, DT_RPATH and DT_RUNPATH are read in order", kTags) {
  const std::string elf = build_elf({{"libgeom.so", "libc.so.6"}, {"/opt/a:/opt/b"}, {"$ORIGIN"}});
  const auto deps = dependencies(as_bytes(elf));
  REQUIRE(deps.ok());
  CHECK(deps.value().format == BinaryFormat::elf);
  CHECK(deps.value().needed == std::vector<std::string>{"libgeom.so", "libc.so.6"});
  CHECK(deps.value().run_paths == std::vector<std::string>{"/opt/a", "/opt/b", "$ORIGIN"});
}

TEST_CASE("ELF: a library without dependencies has an empty list", kTags) {
  const auto deps = dependencies(as_bytes(build_elf({})));
  REQUIRE(deps.ok());
  CHECK(deps.value().needed.empty());
}

TEST_CASE("Mach-O: dylib commands in every form and LC_RPATH are read; LC_ID_DYLIB is not a dependency", kTags) {
  const std::string macho = build_macho({{kLcIdDylib, "@rpath/libplug.dylib"},
                                         {kLcLoadDylib, "/usr/lib/libSystem.B.dylib"},
                                         {kLcLoadWeakDylib, "@rpath/libgeom.dylib"},
                                         {kLcRpath, "@loader_path"}});
  const auto deps = dependencies(as_bytes(macho));
  REQUIRE(deps.ok());
  CHECK(deps.value().format == BinaryFormat::macho);
  CHECK(deps.value().needed == std::vector<std::string>{"/usr/lib/libSystem.B.dylib", "@rpath/libgeom.dylib"});
  CHECK(deps.value().run_paths == std::vector<std::string>{"@loader_path"});
}

TEST_CASE("Mach-O: the arm64 slice of a universal file is read", kTags) {
  const std::string fat = build_fat(build_macho({{kLcLoadDylib, "/usr/lib/libc++.1.dylib"}}));
  const auto deps = dependencies(as_bytes(fat));
  REQUIRE(deps.ok());
  CHECK(deps.value().needed == std::vector<std::string>{"/usr/lib/libc++.1.dylib"});
  const auto x86 = dependencies(as_bytes(build_fat(build_macho({}), 0x01000007)));
  REQUIRE_FALSE(x86.ok());
  CHECK(x86.error().code == codes::kLoadMalformed);
}

TEST_CASE("malformed and unsupported files are refused with PLUGIN-LOAD-101", kTags) {
  const std::string elf = build_elf({{"libgeom.so"}});
  for (const std::string& bad :
       {std::string{}, std::string{"\x7f" "EL"}, std::string{"#!/bin/sh\n"}, elf.substr(0, 100), elf.substr(0, elf.size() - 4),
        build_elf({{"libgeom.so"}, {}, {}, 0, 1})}) {
    INFO(bad.size());
    const auto deps = dependencies(as_bytes(bad));
    REQUIRE_FALSE(deps.ok());
    CHECK(deps.error().code == codes::kLoadMalformed);
  }
  std::string macho = build_macho({{kLcLoadDylib, "/usr/lib/libSystem.B.dylib"}});
  macho[32 + 4] = 7;  // cmdsize not a multiple of 8
  const auto deps = dependencies(as_bytes(macho));
  REQUIRE_FALSE(deps.ok());
  CHECK(deps.error().code == codes::kLoadMalformed);
}

TEST_CASE("reader cap: 256 dependencies, at and one past, in both modes", kLimitTags) {
  for (const bool magic_compat : {true, false}) {
    INFO("magic-compat " << magic_compat);  // the readers have no compat setting
    CHECK(dependencies(as_bytes(build_elf({names(256, "libd.so.")}))).ok());
    const auto elf = dependencies(as_bytes(build_elf({names(257, "libd.so.")})));
    REQUIRE_FALSE(elf.ok());
    CHECK(elf.error().code == codes::kLoadReaderCap);
    std::vector<MachOCommand> cmds;
    for (const auto& n : names(256, "/usr/lib/libd")) {
      cmds.push_back({kLcLoadDylib, n});
    }
    CHECK(dependencies(as_bytes(build_macho(cmds))).ok());
    cmds.push_back({kLcLoadDylib, "/usr/lib/one-more"});
    const auto macho = dependencies(as_bytes(build_macho(cmds)));
    REQUIRE_FALSE(macho.ok());
    CHECK(macho.error().code == codes::kLoadReaderCap);
  }
}

TEST_CASE("reader cap: 64 run paths, at and one past, in both modes", kLimitTags) {
  for (const bool magic_compat : {true, false}) {
    INFO("magic-compat " << magic_compat);
    std::string joined = "$ORIGIN";
    for (int i = 1; i < 64; ++i) {
      joined += ":$ORIGIN";
    }
    CHECK(dependencies(as_bytes(build_elf({{}, {}, {joined}}))).ok());
    const auto elf = dependencies(as_bytes(build_elf({{}, {}, {joined + ":$ORIGIN"}})));
    REQUIRE_FALSE(elf.ok());
    CHECK(elf.error().code == codes::kLoadReaderCap);
    std::vector<MachOCommand> cmds(64, MachOCommand{kLcRpath, "@loader_path"});
    CHECK(dependencies(as_bytes(build_macho(cmds))).ok());
    cmds.push_back({kLcRpath, "@loader_path"});
    const auto macho = dependencies(as_bytes(build_macho(cmds)));
    REQUIRE_FALSE(macho.ok());
    CHECK(macho.error().code == codes::kLoadReaderCap);
  }
}

TEST_CASE("reader cap: 64 MiB of header data, at and one past, in both modes", kLimitTags) {
  constexpr std::size_t kCap = std::size_t{64} << 20;
  const std::size_t strtab_size = std::string{"\0libgeom.so\0", 12}.size();
  for (const bool magic_compat : {true, false}) {
    INFO("magic-compat " << magic_compat);
    const std::string at = build_elf({{"libgeom.so"}, {}, {}, kCap - strtab_size});
    REQUIRE(at.size() == kCap);
    CHECK(dependencies(as_bytes(at)).ok());
    const std::string past = build_elf({{"libgeom.so"}, {}, {}, kCap - strtab_size + 1});
    REQUIRE(past.size() == kCap + 1);
    const auto deps = dependencies(as_bytes(past));
    REQUIRE_FALSE(deps.ok());
    CHECK(deps.error().code == codes::kLoadReaderCap);
  }
}

// ---- the Q-PLUGIN-10 rule over a plugin folder ------------------------------

namespace {

const platform::Path kLinuxBin = "/plugins/org.example.viafix/1.2.0/bin/linux-x86_64";
const platform::Path kMacBin = "/plugins/org.example.viafix/1.2.0/bin/macos-arm64";

void put(platform::MemoryFileSystem& fs, const platform::Path& p, const std::string& data) {
  REQUIRE(fs.write_atomic(p, data).ok());
}

void check_refused(const hefesto::diag::Outcome<std::vector<platform::Path>>& plan, const std::string& dependency) {
  REQUIRE_FALSE(plan.ok());
  CHECK(plan.error().code == codes::kLoadDependencyRefused);
  CHECK(plan.error().text.find("`" + dependency + "`") != std::string::npos);
}

}  // namespace

TEST_CASE("ELF: plugin-local dependencies are mapped first, depth-first, by absolute path", kTags) {
  platform::MemoryFileSystem fs;
  put(fs, kLinuxBin / "libviafix.so", build_elf({{"libgeom.so", "libstdc++.so.6", "libc.so.6"}, {}, {"$ORIGIN"}}));
  put(fs, kLinuxBin / "libgeom.so", build_elf({{"libgeomcore.so", "libm.so.6"}}));
  put(fs, kLinuxBin / "libgeomcore.so", build_elf({{"libgcc_s.so.1"}}));
  const auto plan = plan_native_load(fs, kLinuxBin / "libviafix.so", "linux-x86_64");
  REQUIRE(plan.ok());
  CHECK(plan.value() == std::vector<platform::Path>{kLinuxBin / "libgeomcore.so", kLinuxBin / "libgeom.so",
                                                   kLinuxBin / "libviafix.so"});
}

TEST_CASE("Dependency outside the plugin", kTags) {
  // DT_NEEDED libgeom.so with no libgeom.so in bin/linux-x86_64/: refused
  // whatever LD_LIBRARY_PATH holds (the core never consults it).
  platform::MemoryFileSystem fs;
  put(fs, kLinuxBin / "libviafix.so", build_elf({{"libgeom.so", "libc.so.6"}}));
  put(fs, "/planted/libgeom.so", build_elf({}));
  check_refused(plan_native_load(fs, kLinuxBin / "libviafix.so", "linux-x86_64"), "libgeom.so");
}

TEST_CASE("ELF: refused forms name the dependency or run path", kTags) {
  platform::MemoryFileSystem fs;
  put(fs, kLinuxBin / "a.so", build_elf({{"/opt/lib/libz.so"}}));
  check_refused(plan_native_load(fs, kLinuxBin / "a.so", "linux-x86_64"), "/opt/lib/libz.so");
  put(fs, kLinuxBin / "b.so", build_elf({{"libc.so.6"}, {}, {"/opt/lib"}}));
  check_refused(plan_native_load(fs, kLinuxBin / "b.so", "linux-x86_64"), "/opt/lib");
  put(fs, kLinuxBin / "c.so", build_elf({{"libc.so.6"}, {"$ORIGIN/../lib"}}));
  check_refused(plan_native_load(fs, kLinuxBin / "c.so", "linux-x86_64"), "$ORIGIN/../lib");
  put(fs, kLinuxBin / "d.so", build_elf({{"libcurl.so.4"}}));
  check_refused(plan_native_load(fs, kLinuxBin / "d.so", "linux-x86_64"), "libcurl.so.4");
}

TEST_CASE("ELF: accepted run paths are $ORIGIN only", kTags) {
  platform::MemoryFileSystem fs;
  put(fs, kLinuxBin / "a.so", build_elf({{"libc.so.6"}, {"$ORIGIN"}, {"${ORIGIN}"}}));
  CHECK(plan_native_load(fs, kLinuxBin / "a.so", "linux-x86_64").ok());
}

TEST_CASE("Mach-O: @rpath and @loader_path locals and /usr/lib, /System/Library are accepted", kTags) {
  platform::MemoryFileSystem fs;
  put(fs, kMacBin / "libviafix.dylib",
      build_macho({{kLcLoadDylib, "@rpath/libgeom.dylib"},
                   {kLcLoadDylib, "/usr/lib/libSystem.B.dylib"},
                   {kLcLoadDylib, "/System/Library/Frameworks/CoreFoundation.framework/Versions/A/CoreFoundation"},
                   {kLcRpath, "@loader_path"}}));
  put(fs, kMacBin / "libgeom.dylib", build_macho({{kLcLoadDylib, "@loader_path/libgeomcore.dylib"}}));
  put(fs, kMacBin / "libgeomcore.dylib", build_macho({{kLcLoadDylib, "/usr/lib/libc++.1.dylib"}}));
  const auto plan = plan_native_load(fs, kMacBin / "libviafix.dylib", "macos-arm64");
  REQUIRE(plan.ok());
  CHECK(plan.value() == std::vector<platform::Path>{kMacBin / "libgeomcore.dylib", kMacBin / "libgeom.dylib",
                                                   kMacBin / "libviafix.dylib"});
}

TEST_CASE("Mach-O: refused forms name the dependency or run path", kTags) {
  platform::MemoryFileSystem fs;
  put(fs, kMacBin / "a.dylib", build_macho({{kLcLoadDylib, "@executable_path/../Frameworks/x.dylib"}}));
  check_refused(plan_native_load(fs, kMacBin / "a.dylib", "macos-arm64"), "@executable_path/../Frameworks/x.dylib");
  put(fs, kMacBin / "b.dylib", build_macho({{kLcLoadDylib, "/opt/homebrew/lib/libz.dylib"}}));
  check_refused(plan_native_load(fs, kMacBin / "b.dylib", "macos-arm64"), "/opt/homebrew/lib/libz.dylib");
  put(fs, kMacBin / "c.dylib", build_macho({{kLcRpath, "@executable_path/../lib"}}));
  check_refused(plan_native_load(fs, kMacBin / "c.dylib", "macos-arm64"), "@executable_path/../lib");
  put(fs, kMacBin / "d.dylib", build_macho({{kLcLoadDylib, "@rpath/libmissing.dylib"}}));
  check_refused(plan_native_load(fs, kMacBin / "d.dylib", "macos-arm64"), "@rpath/libmissing.dylib");
  put(fs, kMacBin / "e.dylib", build_macho({{kLcLoadDylib, "/usr/lib/../../opt/x.dylib"}}));
  check_refused(plan_native_load(fs, kMacBin / "e.dylib", "macos-arm64"), "/usr/lib/../../opt/x.dylib");
}

TEST_CASE("a dependency cycle between plugin-local libraries maps each library once", kTags) {
  platform::MemoryFileSystem fs;
  put(fs, kLinuxBin / "libp.so", build_elf({{"liba.so"}}));
  put(fs, kLinuxBin / "liba.so", build_elf({{"libb.so"}}));
  put(fs, kLinuxBin / "libb.so", build_elf({{"liba.so"}}));
  const auto plan = plan_native_load(fs, kLinuxBin / "libp.so", "linux-x86_64");
  REQUIRE(plan.ok());
  CHECK(plan.value() == std::vector<platform::Path>{kLinuxBin / "libb.so", kLinuxBin / "liba.so", kLinuxBin / "libp.so"});
}
