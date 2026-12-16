// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// libFuzzer target for plugin descriptors crossing the C ABI (capability
// plugin-api, requirements "Stable C ABI", "Plugin input limits";
// Q-PLUGIN-16; m13-plugins design D14, task 8.5).
//
// The input describes, record after record, hf_command_desc,
// hf_importer_desc and hf_exporter_desc structs with arbitrary struct_size
// values, strings (any bytes, any length up to past the caps), argument and
// enum counts, defaults and format extensions. A fake in-process plugin
// passes them to the real host table's register_command,
// register_importer and register_exporter while its init runs. Arrays are
// laid out with the stride their first struct_size announces, so every
// read the host makes is inside the fake plugin's memory. Nothing may
// crash, leak or hang; every refusal is a status and a PLUGIN-* record.
//
// Owner: CMD (openspec/changes/m13-plugins design D3).

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <deque>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

#include "fuzz_common.hpp"
#include "hefesto/cmd/registry.hpp"
#include "hefesto/plugin/abi/host_installers.hpp"
#include "hefesto/plugin/bridge/services.hpp"
#include "hefesto/plugin/bridge/session.hpp"
#include "hefesto/plugin/io/format_registry.hpp"

namespace {

namespace abi = hefesto::plugin::abi;
namespace bridge = hefesto::plugin::bridge;

constexpr std::size_t kMaxRecords = 64;

class Bytes {
 public:
  explicit Bytes(std::string_view data) : data_(data) {}
  [[nodiscard]] bool empty() const { return pos_ >= data_.size(); }
  std::uint8_t byte() { return pos_ < data_.size() ? static_cast<std::uint8_t>(data_[pos_++]) : 0; }
  std::uint32_t u16() { return byte() | (std::uint32_t{byte()} << 8U); }
  std::int64_t i64() {
    std::uint64_t v = 0;
    for (int i = 0; i < 8; ++i) {
      v |= std::uint64_t{byte()} << (8U * static_cast<unsigned>(i));
    }
    return static_cast<std::int64_t>(v);
  }
  /// A short string of input bytes, or (length byte 255) one byte repeated
  /// to a length around the 4 KiB and 64 KiB caps.
  std::string text() {
    const std::uint8_t n = byte();
    if (n == 255) {
      constexpr std::size_t kLengths[] = {4095, 4096, 4097, 65535, 65536, 65537};
      return std::string(kLengths[byte() % std::size(kLengths)], static_cast<char>(byte()));
    }
    const std::size_t len = std::min<std::size_t>(n, data_.size() - std::min(pos_, data_.size()));
    std::string out{data_.substr(std::min(pos_, data_.size()), len)};
    pos_ += len;
    return out;
  }

 private:
  std::string_view data_;
  std::size_t pos_ = 0;
};

/// Memory the fake plugin owns for one input: strings, arrays.
struct Arena {
  std::deque<std::string> strings;
  std::deque<std::vector<unsigned char>> blocks;

  hf_str str(std::string text) {
    const std::string& s = strings.emplace_back(std::move(text));
    return hf_str{s.data(), s.size()};
  }
  /// `count` structs of type T laid out `stride` bytes apart (stride >= 4),
  /// each element's struct_size set to `stride`.
  template <typename T>
  T* array(const std::vector<T>& items, std::uint32_t stride) {
    std::vector<unsigned char>& block = blocks.emplace_back(items.size() * std::max<std::size_t>(stride, sizeof(T)) + 8);
    for (std::size_t i = 0; i < items.size(); ++i) {
      T item = items[i];
      item.struct_size = stride;
      std::memcpy(block.data() + i * stride, &item, std::min<std::size_t>(sizeof(T), stride));
    }
    return items.empty() ? nullptr : reinterpret_cast<T*>(block.data());  // NOLINT
  }
};

std::uint32_t struct_size(Bytes& in, std::size_t full) {
  const std::uint32_t pick = in.byte() % 4;
  if (pick == 0) {
    return static_cast<std::uint32_t>(full);
  }
  return std::max<std::uint32_t>(4, in.u16() % static_cast<std::uint32_t>(full + 64));
}

hf_status handler(hf_ctx, void*, const hf_command_call*, hf_value*) {
  return HF_OK;
}
hf_status importer(hf_ctx, void*, hf_istream) {
  return HF_OK;
}
hf_status exporter(hf_ctx, void*, hf_snapshot, hf_cell, hf_ostream) {
  return HF_OK;
}

hf_value default_value(Bytes& in, Arena& arena) {
  hf_value v{};
  v.struct_size = struct_size(in, sizeof(hf_value));
  v.kind = in.byte() % 7;
  v.i = in.i64();
  std::int64_t bits = in.i64();
  std::memcpy(&v.d, &bits, sizeof v.d);
  v.s = arena.str(in.text());
  return v;
}

hf_command_desc command(Bytes& in, Arena& arena) {
  hf_command_desc d{};
  d.struct_size = struct_size(in, sizeof(hf_command_desc));
  d.flags = in.byte();
  d.name = arena.str(in.text());
  d.help = arena.str(in.text());
  std::vector<hf_arg_desc> args(in.byte() % 40);
  for (hf_arg_desc& a : args) {
    a.type = in.byte() % 10;
    a.name = arena.str(in.text());
    a.help = arena.str(in.text());
    a.required = in.byte() & 1U;
    std::vector<hf_str> enums(in.byte() % 2 == 0 ? in.byte() % 4 : in.u16() % 300);
    for (hf_str& e : enums) {
      e = arena.str(in.text());
    }
    a.enum_count = static_cast<std::uint32_t>(enums.size());
    if (!enums.empty()) {
      auto& block = arena.blocks.emplace_back(enums.size() * sizeof(hf_str));
      std::memcpy(block.data(), enums.data(), block.size());
      a.enum_values = reinterpret_cast<const hf_str*>(block.data());  // NOLINT
    }
    a.default_value = default_value(in, arena);
  }
  d.args = arena.array(args, struct_size(in, sizeof(hf_arg_desc)));
  d.arg_count = static_cast<std::uint32_t>(args.size());
  d.handler = in.byte() % 16 == 0 ? nullptr : &handler;
  return d;
}

hf_format_desc format(Bytes& in, Arena& arena) {
  hf_format_desc f{};
  f.struct_size = struct_size(in, sizeof(hf_format_desc));
  f.data_kind = in.byte() % 5 - 1;
  f.id = arena.str(in.byte() % 2 == 0 ? "viafix." + in.text() : in.text());
  f.display_name = arena.str(in.text());
  std::vector<hf_str> extensions(in.byte() % 40);
  for (hf_str& e : extensions) {
    e = arena.str(in.text());
  }
  f.extension_count = static_cast<std::uint32_t>(extensions.size());
  if (!extensions.empty()) {
    auto& block = arena.blocks.emplace_back(extensions.size() * sizeof(hf_str));
    std::memcpy(block.data(), extensions.data(), block.size());
    f.extensions = reinterpret_cast<const hf_str*>(block.data());  // NOLINT
  }
  return f;
}

template <typename Desc, typename Run>
Desc io_desc(Bytes& in, Arena& arena, Run run) {
  Desc d{};
  d.struct_size = struct_size(in, sizeof(Desc));
  d.format = format(in, arena);
  d.run = in.byte() % 16 == 0 ? nullptr : run;
  return d;
}

void check(hf_status status) {
  if (status > HF_OK || status < HF_E_LAST) {
    std::abort();  // only documented statuses come back
  }
}

}  // namespace

extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t* data, std::size_t size) {
  Bytes in{hefesto::fuzz::as_text(data, size)};
  hefesto::cmd::CommandRegistry commands;
  hefesto::plugin::io::FormatRegistry formats;
  bridge::Session session;
  bridge::Services services;  // members set by name: Services grows with each round
  services.session = &session;
  services.commands = &commands;
  services.formats = &formats;
  abi::PluginSlot slot;
  slot.id = "org.example.viafix";
  slot.version = "1.0.0";
  slot.prefix = "viafix";
  slot.state = abi::SlotState::loaded;
  slot.emitter.bind(slot.id, slot.version, slot.prefix);
  for (const auto kind : {abi::ExtensionKind::command, abi::ExtensionKind::importer, abi::ExtensionKind::exporter}) {
    slot.declare(kind);
  }
  // A pointer: GCC's -Wdangling-reference flags the defaulted HostVersion
  // temporary, but the table lives in the slot.
  const hf_host_api* const host = &abi::make_host_table(slot);
  bridge::bind(slot, &services);
  slot.in_init = true;
  Arena arena;
  for (std::size_t n = 0; n < kMaxRecords && !in.empty(); ++n) {
    switch (in.byte() % 3) {
      case 0: {
        const hf_command_desc d = command(in, arena);
        check(host->register_command(slot.ctx(), &d));
        break;
      }
      case 1: {
        const auto d = io_desc<hf_importer_desc>(in, arena, &importer);
        check(host->register_importer(slot.ctx(), &d));
        break;
      }
      default: {
        const auto d = io_desc<hf_exporter_desc>(in, arena, &exporter);
        check(host->register_exporter(slot.ctx(), &d));
        break;
      }
    }
  }
  slot.in_init = false;
  bridge::bind(slot, nullptr);
  return 0;
}
