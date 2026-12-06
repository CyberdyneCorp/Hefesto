// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// ELF and Mach-O dependency readers (plugin/loader/dependencies.hpp).
// The record switches of the two readers are allowed cognitive complexity
// 25 (m13-plugins tasks.md); everything else stays within 15.
// Owner: LOADER (m13-plugins design D3).

#include "hefesto/plugin/loader/dependencies.hpp"

#include <algorithm>
#include <optional>
#include <string_view>
#include <utility>

#include "hefesto/plugin/loader/codes.hpp"

namespace hefesto::plugin::loader {

namespace {

// ---- bounded byte access ---------------------------------------------------

/// Reads integers and strings at file offsets. The first failure sticks:
/// later reads return 0 and the caller checks failed() at its checkpoints.
class ByteView {
 public:
  ByteView(std::span<const std::byte> bytes, std::size_t cap) : bytes_(bytes), cap_(cap) {}

  [[nodiscard]] bool failed() const noexcept { return error_.has_value(); }
  [[nodiscard]] hefesto::diag::Diagnostic take_error() { return std::move(*error_); }

  bool fail(std::string_view code, std::string text) {
    if (!error_) {
      error_ = hefesto::diag::make(code, std::move(text));
    }
    return false;
  }

  /// True when [offset, offset + n) lies in the readable window.
  bool span_ok(std::uint64_t offset, std::uint64_t n) {
    const std::uint64_t window = std::min<std::uint64_t>(bytes_.size(), cap_);
    if (offset <= window && n <= window - offset) {
      return true;
    }
    if (bytes_.size() > cap_) {
      return fail(codes::kLoadReaderCap, "library header data lies past the first " + std::to_string(cap_ >> 20) +
                                             " MiB the dependency reader reads");
    }
    return fail(codes::kLoadMalformed, "library is truncated or malformed: data at offset " + std::to_string(offset) +
                                           " lies outside the file");
  }

  std::uint64_t uint(std::uint64_t offset, unsigned width, bool big_endian = false) {
    if (failed() || !span_ok(offset, width)) {
      return 0;
    }
    std::uint64_t value = 0;
    for (unsigned i = 0; i < width; ++i) {
      const unsigned shift = 8U * (big_endian ? width - 1 - i : i);
      value |= std::uint64_t{std::to_integer<unsigned char>(bytes_[offset + i])} << shift;
    }
    return value;
  }
  std::uint32_t u32(std::uint64_t offset, bool big_endian = false) {
    return static_cast<std::uint32_t>(uint(offset, 4, big_endian));
  }
  std::uint64_t u64(std::uint64_t offset, bool big_endian = false) { return uint(offset, 8, big_endian); }
  std::uint16_t u16(std::uint64_t offset) { return static_cast<std::uint16_t>(uint(offset, 2)); }

  /// The NUL-terminated string at `offset`, which must end before `end`.
  std::string cstr(std::uint64_t offset, std::uint64_t end) {
    if (failed() || offset >= end || !span_ok(offset, end - offset)) {
      fail(codes::kLoadMalformed, "library string outside its table");
      return {};
    }
    std::string out;
    for (std::uint64_t i = offset; i < end; ++i) {
      const auto c = std::to_integer<char>(bytes_[i]);
      if (c == '\0') {
        return out;
      }
      out.push_back(c);
    }
    fail(codes::kLoadMalformed, "library string is not NUL-terminated inside its table");
    return {};
  }

 private:
  std::span<const std::byte> bytes_;
  std::size_t cap_;
  std::optional<hefesto::diag::Diagnostic> error_;
};

class Collector {
 public:
  Collector(ByteView& view, const DependencyLimits& limits, BinaryFormat format) : view_(view), limits_(limits) {
    list_.format = format;
  }

  bool add_needed(std::string name) {
    if (list_.needed.size() == limits_.max_dependencies) {
      return view_.fail(codes::kLoadReaderCap,
                        "library has more than " + std::to_string(limits_.max_dependencies) + " dependencies");
    }
    list_.needed.push_back(std::move(name));
    return true;
  }

  bool add_run_path(std::string path) {
    if (list_.run_paths.size() == limits_.max_run_paths) {
      return view_.fail(codes::kLoadReaderCap,
                        "library has more than " + std::to_string(limits_.max_run_paths) + " run paths");
    }
    list_.run_paths.push_back(std::move(path));
    return true;
  }

  // An ELF DT_RPATH / DT_RUNPATH value: entries separated by ':'.
  bool add_run_path_list(std::string_view text) {
    std::size_t start = 0;
    while (start <= text.size()) {
      const auto colon = text.find(':', start);
      const auto part = text.substr(start, colon == std::string_view::npos ? std::string_view::npos : colon - start);
      if (!add_run_path(std::string{part})) {
        return false;
      }
      if (colon == std::string_view::npos) {
        break;
      }
      start = colon + 1;
    }
    return true;
  }

  [[nodiscard]] DependencyList take() { return std::move(list_); }

 private:
  ByteView& view_;
  const DependencyLimits& limits_;
  DependencyList list_;
};

// ---- ELF (64-bit little-endian) ---------------------------------------------

constexpr std::uint32_t kPtLoad = 1;
constexpr std::uint32_t kPtDynamic = 2;
constexpr std::int64_t kDtNull = 0;
constexpr std::int64_t kDtNeeded = 1;
constexpr std::int64_t kDtStrtab = 5;
constexpr std::int64_t kDtStrsz = 10;
constexpr std::int64_t kDtRpath = 15;
constexpr std::int64_t kDtRunpath = 29;
constexpr std::uint64_t kElfDynSize = 16;
constexpr std::uint64_t kElfPhdrSize = 56;

struct Segment {
  std::uint64_t offset = 0;
  std::uint64_t vaddr = 0;
  std::uint64_t filesz = 0;
};

struct ElfDynamic {
  std::vector<std::uint64_t> needed;  // string-table offsets
  std::vector<std::uint64_t> rpaths;  // DT_RPATH first, then DT_RUNPATH
  std::vector<std::uint64_t> runpaths;
  std::uint64_t strtab_vaddr = 0;
  std::uint64_t strsz = 0;
  bool has_strtab = false;
};

class ElfReader {
 public:
  ElfReader(ByteView& view, const DependencyLimits& limits) : view_(view), limits_(limits) {}

  hefesto::diag::Outcome<DependencyList> run() {
    if (view_.uint(4, 1) != 2 || view_.uint(5, 1) != 1) {
      return malformed("only 64-bit little-endian ELF libraries are supported");
    }
    read_program_headers();
    if (view_.failed()) {
      return view_.take_error();
    }
    Collector out(view_, limits_, BinaryFormat::elf);
    if (dynamic_) {
      collect(out);
    }
    if (view_.failed()) {
      return view_.take_error();
    }
    return out.take();
  }

 private:
  hefesto::diag::Diagnostic malformed(std::string text) {
    view_.fail(codes::kLoadMalformed, std::move(text));
    return view_.take_error();
  }

  void read_program_headers() {
    const std::uint64_t phoff = view_.u64(0x20);
    const std::uint16_t phentsize = view_.u16(0x36);
    const std::uint16_t phnum = view_.u16(0x38);
    if (view_.failed()) {
      return;
    }
    if (phnum > 0 && phentsize < kElfPhdrSize) {
      view_.fail(codes::kLoadMalformed, "ELF program header entries are too small");
      return;
    }
    for (std::uint64_t i = 0; i < phnum && !view_.failed(); ++i) {
      read_program_header(phoff + i * phentsize);
    }
  }

  void read_program_header(std::uint64_t at) {
    const std::uint32_t type = view_.u32(at);
    const Segment seg{view_.u64(at + 0x08), view_.u64(at + 0x10), view_.u64(at + 0x20)};
    if (type == kPtLoad) {
      loads_.push_back(seg);
    } else if (type == kPtDynamic && !dynamic_) {
      dynamic_ = seg;
    }
  }

  // Maps a virtual address to a file offset through the PT_LOAD segments.
  std::optional<std::uint64_t> file_offset(std::uint64_t vaddr) const {
    for (const auto& seg : loads_) {
      if (vaddr >= seg.vaddr && vaddr - seg.vaddr < seg.filesz) {
        return seg.offset + (vaddr - seg.vaddr);
      }
    }
    return std::nullopt;
  }

  // The dynamic-section record switch (complexity budget 25).
  ElfDynamic read_dynamic() {
    ElfDynamic dyn;
    const std::uint64_t count = dynamic_->filesz / kElfDynSize;
    if (!view_.span_ok(dynamic_->offset, count * kElfDynSize)) {
      return dyn;
    }
    for (std::uint64_t i = 0; i < count; ++i) {
      const std::uint64_t at = dynamic_->offset + i * kElfDynSize;
      const auto tag = static_cast<std::int64_t>(view_.u64(at));
      const std::uint64_t value = view_.u64(at + 8);
      if (tag == kDtNull) {
        break;
      }
      switch (tag) {
        case kDtNeeded:
          if (dyn.needed.size() <= limits_.max_dependencies) {
            dyn.needed.push_back(value);  // one past the cap is enough for the collector to report it
          }
          break;
        case kDtRpath: dyn.rpaths.push_back(value); break;
        case kDtRunpath: dyn.runpaths.push_back(value); break;
        case kDtStrtab:
          dyn.strtab_vaddr = value;
          dyn.has_strtab = true;
          break;
        case kDtStrsz: dyn.strsz = value; break;
        default: break;
      }
    }
    return dyn;
  }

  void collect(Collector& out) {
    const ElfDynamic dyn = read_dynamic();
    if (view_.failed()) {
      return;
    }
    const bool any = !dyn.needed.empty() || !dyn.rpaths.empty() || !dyn.runpaths.empty();
    if (!any) {
      return;
    }
    const auto strtab = dyn.has_strtab ? file_offset(dyn.strtab_vaddr) : std::nullopt;
    if (!strtab || !view_.span_ok(*strtab, dyn.strsz)) {
      view_.fail(codes::kLoadMalformed, "ELF dynamic string table is missing or outside the file");
      return;
    }
    const std::uint64_t end = *strtab + dyn.strsz;
    for (const std::uint64_t off : dyn.needed) {
      if (off >= dyn.strsz || !out.add_needed(view_.cstr(*strtab + off, end)) || view_.failed()) {
        view_.fail(codes::kLoadMalformed, "ELF DT_NEEDED outside the string table");
        return;
      }
    }
    for (const auto* list : {&dyn.rpaths, &dyn.runpaths}) {
      for (const std::uint64_t off : *list) {
        if (off >= dyn.strsz || !out.add_run_path_list(view_.cstr(*strtab + off, end)) || view_.failed()) {
          view_.fail(codes::kLoadMalformed, "ELF run path outside the string table");
          return;
        }
      }
    }
  }

  ByteView& view_;
  const DependencyLimits& limits_;
  std::vector<Segment> loads_;
  std::optional<Segment> dynamic_;
};

// ---- Mach-O (64-bit, thin or the arm64 slice of a universal file) ----------

constexpr std::uint32_t kMhMagic64 = 0xFEEDFACFU;
constexpr std::uint32_t kFatMagic = 0xCAFEBABEU;
constexpr std::uint32_t kFatMagic64 = 0xCAFEBABFU;
constexpr std::uint32_t kCpuArm64 = 0x0100000CU;
constexpr std::uint32_t kLcReqDyld = 0x80000000U;
constexpr std::uint32_t kLcLoadDylib = 0xCU;
constexpr std::uint32_t kLcLoadWeakDylib = 0x18U | kLcReqDyld;
constexpr std::uint32_t kLcRpath = 0x1CU | kLcReqDyld;
constexpr std::uint32_t kLcReexportDylib = 0x1FU | kLcReqDyld;
constexpr std::uint32_t kLcLazyLoadDylib = 0x20U;
constexpr std::uint32_t kLcLoadUpwardDylib = 0x23U | kLcReqDyld;
constexpr std::uint64_t kMachHeader64Size = 32;
constexpr std::uint32_t kMaxFatArchs = 64;

class MachOReader {
 public:
  MachOReader(ByteView& view, const DependencyLimits& limits) : view_(view), limits_(limits) {}

  hefesto::diag::Outcome<DependencyList> run(std::uint32_t magic_be) {
    std::uint64_t base = 0;
    if (magic_be == kFatMagic || magic_be == kFatMagic64) {
      const auto slice = arm64_slice(magic_be == kFatMagic64);
      if (!slice) {
        return view_.failed() ? view_.take_error() : malformed("universal library has no arm64 slice");
      }
      base = *slice;
    }
    if (view_.u32(base) != kMhMagic64) {
      return view_.failed() ? view_.take_error() : malformed("only 64-bit Mach-O libraries are supported");
    }
    Collector out(view_, limits_, BinaryFormat::macho);
    read_commands(base, out);
    if (view_.failed()) {
      return view_.take_error();
    }
    return out.take();
  }

 private:
  hefesto::diag::Diagnostic malformed(std::string text) {
    view_.fail(codes::kLoadMalformed, std::move(text));
    return view_.take_error();
  }

  std::optional<std::uint64_t> arm64_slice(bool wide) {
    const std::uint32_t count = view_.u32(4, true);
    if (count > kMaxFatArchs) {
      view_.fail(codes::kLoadMalformed, "universal library lists too many architectures");
      return std::nullopt;
    }
    const std::uint64_t entry = wide ? 32 : 20;
    for (std::uint32_t i = 0; i < count && !view_.failed(); ++i) {
      const std::uint64_t at = 8 + i * entry;
      if (view_.u32(at, true) == kCpuArm64) {
        return wide ? view_.u64(at + 8, true) : view_.u32(at + 8, true);
      }
    }
    return std::nullopt;
  }

  // The load-command record switch (complexity budget 25).
  void read_commands(std::uint64_t base, Collector& out) {
    const std::uint32_t ncmds = view_.u32(base + 16);
    const std::uint32_t sizeofcmds = view_.u32(base + 20);
    const std::uint64_t first = base + kMachHeader64Size;
    if (view_.failed() || !view_.span_ok(first, sizeofcmds)) {
      return;
    }
    const std::uint64_t end = first + sizeofcmds;
    std::uint64_t at = first;
    for (std::uint32_t i = 0; i < ncmds && !view_.failed(); ++i) {
      const std::uint32_t cmd = view_.u32(at);
      const std::uint32_t size = view_.u32(at + 4);
      if (size < 8 || size % 8 != 0 || size > end - at) {
        view_.fail(codes::kLoadMalformed, "Mach-O load command " + std::to_string(i) + " has a bad size");
        return;
      }
      switch (cmd) {
        case kLcLoadDylib:
        case kLcLoadWeakDylib:
        case kLcReexportDylib:
        case kLcLazyLoadDylib:
        case kLcLoadUpwardDylib: out.add_needed(command_string(at, size)); break;
        case kLcRpath: out.add_run_path(command_string(at, size)); break;
        default: break;
      }
      at += size;
    }
  }

  // The lc_str at offset 8 of a dylib or rpath command.
  std::string command_string(std::uint64_t at, std::uint32_t size) {
    const std::uint32_t offset = view_.u32(at + 8);
    if (offset < 12 || offset >= size) {
      view_.fail(codes::kLoadMalformed, "Mach-O load command string outside its command");
      return {};
    }
    return view_.cstr(at + offset, at + size);
  }

  ByteView& view_;
  const DependencyLimits& limits_;
};

}  // namespace

hefesto::diag::Outcome<DependencyList> dependencies(std::span<const std::byte> bytes, const DependencyLimits& limits) {
  ByteView view(bytes, limits.max_header_bytes);
  const std::uint32_t magic_be = view.u32(0, true);
  if (view.failed()) {
    return hefesto::diag::make(codes::kLoadMalformed, "file is too short to be a library");
  }
  if (magic_be == 0x7F454C46U) {  // "\x7fELF"
    return ElfReader(view, limits).run();
  }
  if (magic_be == kFatMagic || magic_be == kFatMagic64 || view.u32(0) == kMhMagic64) {
    return MachOReader(view, limits).run(magic_be);
  }
  return hefesto::diag::make(codes::kLoadMalformed, "file is not an ELF or Mach-O library");
}

}  // namespace hefesto::plugin::loader
