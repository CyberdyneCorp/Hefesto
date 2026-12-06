// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Hand-built ELF and Mach-O library headers for the dependency-reader
// tests (m13-plugins task 6.4): just enough structure for the readers
// (program headers, a dynamic section and its string table; Mach-O load
// commands), no code. Owner: LOADER.

#pragma once

#include <cstddef>
#include <cstdint>
#include <span>
#include <string>
#include <utility>
#include <vector>

namespace hefesto::plugin::test {

class Bytes {
 public:
  void put(std::uint64_t value, unsigned width, bool big_endian = false) {
    for (unsigned i = 0; i < width; ++i) {
      const unsigned shift = 8U * (big_endian ? width - 1 - i : i);
      data_.push_back(static_cast<char>((value >> shift) & 0xFFU));
    }
  }
  void put_at(std::size_t at, std::uint64_t value, unsigned width, bool big_endian = false) {
    for (unsigned i = 0; i < width; ++i) {
      const unsigned shift = 8U * (big_endian ? width - 1 - i : i);
      data_[at + i] = static_cast<char>((value >> shift) & 0xFFU);
    }
  }
  void text(const std::string& s) { data_ += s; }
  void pad_to(std::size_t size) { data_.resize(size, '\0'); }
  [[nodiscard]] std::size_t size() const { return data_.size(); }
  [[nodiscard]] std::string& str() { return data_; }

 private:
  std::string data_;
};

/// A 64-bit little-endian ELF shared object with DT_NEEDED, DT_RPATH and
/// DT_RUNPATH entries; virtual addresses equal file offsets (one PT_LOAD).
struct ElfSpec {
  std::vector<std::string> needed = {};
  std::vector<std::string> rpath = {};    // one DT_RPATH per entry
  std::vector<std::string> runpath = {};  // one DT_RUNPATH per entry
  std::size_t strtab_offset = 0;     // 0: right after the dynamic section
  unsigned char elf_class = 2;       // 2: 64-bit
};

inline std::string build_elf(const ElfSpec& spec) {
  std::string strtab(1, '\0');
  auto add_string = [&strtab](const std::string& s) {
    const std::size_t off = strtab.size();
    strtab += s;
    strtab.push_back('\0');
    return off;
  };
  std::vector<std::pair<std::int64_t, std::uint64_t>> dyn;
  for (const auto& s : spec.needed) {
    dyn.emplace_back(1, add_string(s));
  }
  for (const auto& s : spec.rpath) {
    dyn.emplace_back(15, add_string(s));
  }
  for (const auto& s : spec.runpath) {
    dyn.emplace_back(29, add_string(s));
  }
  constexpr std::size_t kEhdr = 64;
  constexpr std::size_t kPhdr = 56;
  const std::size_t dyn_off = kEhdr + 2 * kPhdr;
  const std::size_t dyn_size = (dyn.size() + 3) * 16;  // + STRTAB, STRSZ, NULL
  const std::size_t str_off = spec.strtab_offset != 0 ? spec.strtab_offset : dyn_off + dyn_size;
  dyn.emplace_back(5, str_off);
  dyn.emplace_back(10, strtab.size());
  dyn.emplace_back(0, 0);
  const std::size_t total = str_off + strtab.size();

  Bytes b;
  b.text("\x7f" "ELF");
  b.put(spec.elf_class, 1);
  b.put(1, 1);  // little-endian
  b.put(1, 1);  // version
  b.pad_to(16);
  b.put(3, 2);     // ET_DYN
  b.put(62, 2);    // EM_X86_64
  b.put(1, 4);     // version
  b.put(0, 8);     // entry
  b.put(kEhdr, 8);  // e_phoff
  b.put(0, 8);     // e_shoff
  b.put(0, 4);     // flags
  b.put(kEhdr, 2);
  b.put(kPhdr, 2);
  b.put(2, 2);  // e_phnum
  b.put(64, 2);
  b.put(0, 2);
  b.put(0, 2);
  auto phdr = [&b](std::uint32_t type, std::uint64_t off, std::uint64_t size) {
    b.put(type, 4);
    b.put(6, 4);  // flags
    b.put(off, 8);
    b.put(off, 8);  // vaddr
    b.put(off, 8);  // paddr
    b.put(size, 8);
    b.put(size, 8);
    b.put(8, 8);
  };
  phdr(1, 0, total);
  phdr(2, dyn_off, dyn_size);
  for (const auto& [tag, value] : dyn) {
    b.put(static_cast<std::uint64_t>(tag), 8);
    b.put(value, 8);
  }
  b.pad_to(str_off);
  b.text(strtab);
  return std::move(b.str());
}

/// A thin 64-bit arm64 Mach-O dylib with dylib and rpath load commands.
struct MachOCommand {
  std::uint32_t cmd = 0xC;  // LC_LOAD_DYLIB
  std::string text;
};

inline constexpr std::uint32_t kLcLoadDylib = 0xC;
inline constexpr std::uint32_t kLcLoadWeakDylib = 0x80000018;
inline constexpr std::uint32_t kLcRpath = 0x8000001C;
inline constexpr std::uint32_t kLcIdDylib = 0xD;

inline std::string build_macho(const std::vector<MachOCommand>& commands) {
  Bytes cmds;
  for (const auto& c : commands) {
    const std::size_t head = c.cmd == kLcRpath ? 12 : 24;
    std::size_t size = head + c.text.size() + 1;
    size = (size + 7) / 8 * 8;
    const std::size_t start = cmds.size();
    cmds.put(c.cmd, 4);
    cmds.put(size, 4);
    cmds.put(head, 4);
    if (head == 24) {
      cmds.put(2, 4);
      cmds.put(0x10000, 4);
      cmds.put(0x10000, 4);
    }
    cmds.text(c.text);
    cmds.pad_to(start + size);
  }
  Bytes b;
  b.put(0xFEEDFACF, 4);
  b.put(0x0100000C, 4);  // CPU_TYPE_ARM64
  b.put(0, 4);
  b.put(6, 4);  // MH_DYLIB
  b.put(commands.size(), 4);
  b.put(cmds.size(), 4);
  b.put(0, 4);
  b.put(0, 4);
  b.text(cmds.str());
  return std::move(b.str());
}

/// A universal file holding one slice of `cputype` at offset 64.
inline std::string build_fat(const std::string& slice, std::uint32_t cputype = 0x0100000C) {
  Bytes b;
  b.put(0xCAFEBABE, 4, true);
  b.put(1, 4, true);
  b.put(cputype, 4, true);
  b.put(0, 4, true);
  b.put(64, 4, true);
  b.put(slice.size(), 4, true);
  b.put(14, 4, true);
  b.pad_to(64);
  b.text(slice);
  return std::move(b.str());
}

inline std::span<const std::byte> as_bytes(const std::string& s) {
  return std::as_bytes(std::span{s.data(), s.size()});
}

}  // namespace hefesto::plugin::test
