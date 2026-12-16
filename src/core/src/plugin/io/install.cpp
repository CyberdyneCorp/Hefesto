// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// plugin/io: the host functions this module implements, installed into each
// plugin's table by abi::install_all_host_functions
// (hefesto/plugin/abi/host_installers.hpp): register_importer,
// register_exporter and the stream functions (design D11; Q-PLUGIN-14,
// -15, -16). Owner: IO.

#include <array>
#include <string>
#include <utility>
#include <vector>

#include "hefesto/plugin/abi/codes.hpp"
#include "hefesto/plugin/abi/host_installers.hpp"
#include "hefesto/plugin/abi/strings.hpp"
#include "hefesto/plugin/abi/struct_reader.hpp"
#include "hefesto/plugin/bridge/invoke.hpp"
#include "hefesto/plugin/bridge/registration.hpp"
#include "hefesto/plugin/bridge/services.hpp"
#include "hefesto/plugin/io/codes.hpp"
#include "hefesto/plugin/io/format_registry.hpp"
#include "hefesto/plugin/io/handles.hpp"
#include "hefesto/plugin/io/install.hpp"

namespace hefesto::plugin::io {

namespace abi_codes = hefesto::plugin::codes;

namespace {

hefesto::diag::Outcome<std::string> text_of(hf_str s, std::string_view what) {
  auto checked = abi::check_str(s, kMaxDescriptorStringBytes, what);
  if (!checked.ok()) {
    return checked.error();
  }
  return std::string{checked.value()};
}

hefesto::diag::Outcome<std::vector<std::string>> extensions_of(const hf_format_desc& desc) {
  if (desc.extension_count > kMaxExtensionsPerFormat) {
    return hefesto::diag::make(codes::kBadFormat, "a format declares more than 32 extensions");  // Q-PLUGIN-36
  }
  if (desc.extension_count > 0 && desc.extensions == nullptr) {
    return hefesto::diag::make(abi_codes::kRegMalformed, "format extensions: null pointer with a non-zero count");
  }
  std::vector<std::string> out;
  for (std::uint32_t k = 0; k < desc.extension_count; ++k) {
    auto ext = text_of(desc.extensions[k], "format extension");
    if (!ext.ok()) {
      return ext.error();
    }
    out.push_back(std::move(ext).value());
  }
  return out;
}

std::vector<hefesto::diag::Diagnostic> records_of(std::vector<plugin::diag::PluginDiagnostic> records) {
  std::vector<hefesto::diag::Diagnostic> out;
  out.reserve(records.size());
  for (auto& r : records) {
    out.push_back(plugin::diag::with_origin(std::move(r)));
  }
  return out;
}

template <typename Call>
bridge::PluginReply call_plugin(abi::PluginSlot& slot, fault::CallbackKind kind, Call&& call) {
  bridge::PluginReply reply;
  if (!abi::may_call_host(slot.state)) {
    reply.status = HF_E_STATE;
    return reply;
  }
  slot.emitter.begin_callback();
  reply.status = bridge::invoke(slot, kind, std::forward<Call>(call));
  reply.diagnostics = records_of(slot.emitter.end_callback());
  reply.ok = reply.status == HF_OK;
  return reply;
}

ImportFn native_import(abi::PluginSlot& slot, hf_import_fn run, void* user) {
  return [&slot, run, user](HostIStream& input, hefesto::cmd::CommandContext&) {
    hf_istream_s handle{&input};
    return call_plugin(slot, fault::CallbackKind::importer, [&] { return run(slot.ctx(), user, &handle); });
  };
}

ExportFn native_export(abi::PluginSlot& slot, hf_export_fn run, void* user) {
  return [&slot, run, user](const snapshot::Snapshot& snap, std::uint32_t cell, HostOStream& output) {
    hf_snapshot_s snapshot{snap};  // borrowed for the callback, not released by the plugin
    hf_ostream_s handle{&output};
    return call_plugin(slot, fault::CallbackKind::exporter,
                       [&] { return run(slot.ctx(), user, &snapshot, cell_handle(cell), &handle); });
  };
}

struct Registration {
  abi::PluginSlot* slot = nullptr;
  bridge::Services* services = nullptr;
};

hf_status begin(hf_ctx ctx, abi::ExtensionKind kind, std::string_view function, Registration& out) {
  abi::PluginSlot& slot = *abi::slot_of(ctx);
  bridge::Services* services = bridge::services_of(slot);
  if (services == nullptr || services->formats == nullptr) {
    return HF_E_STATE;
  }
  const auto cap =
      static_cast<std::uint32_t>(kind == abi::ExtensionKind::importer ? kMaxImportersPerPlugin : kMaxExportersPerPlugin);
  if (const hf_status status = bridge::begin_registration(slot, kind, cap, function); status != HF_OK) {
    return status;
  }
  out = Registration{&slot, services};
  return HF_OK;
}

hf_status finish(abi::PluginSlot& slot, abi::ExtensionKind kind, hefesto::diag::Status added) {
  if (!added.ok()) {
    return bridge::refuse(slot, added.error());
  }
  ++slot.registrations[kind];
  return HF_OK;
}

template <typename Desc>
hf_status register_format(hf_ctx ctx, const Desc* raw, abi::ExtensionKind kind, std::string_view function) {
  Registration registration;
  if (const hf_status status = begin(ctx, kind, function, registration); status != HF_OK) {
    return status;
  }
  abi::PluginSlot& slot = *registration.slot;
  const auto desc = abi::read_struct<Desc>(raw);
  if (!desc || desc->run == nullptr) {
    return bridge::refuse(slot, hefesto::diag::make(abi_codes::kRegMalformed,
                                                    std::string{function} + ": malformed descriptor or null run"));
  }
  auto info = read_format_desc(desc->format, slot.prefix);
  if (!info.ok()) {
    return bridge::refuse(slot, info.error());
  }
  FormatRegistry& formats = *registration.services->formats;
  if constexpr (std::is_same_v<Desc, hf_importer_desc>) {
    return finish(slot, kind, formats.add_importer(slot.prefix, std::move(info).value(),
                                                   native_import(slot, desc->run, desc->user)));
  } else {
    return finish(slot, kind, formats.add_exporter(slot.prefix, std::move(info).value(),
                                                   native_export(slot, desc->run, desc->user),
                                                   slot.command_thread_only));
  }
}

hf_status register_importer_impl(hf_ctx ctx, const hf_importer_desc* desc) {
  return register_format(ctx, desc, abi::ExtensionKind::importer, "register_importer");
}

hf_status register_exporter_impl(hf_ctx ctx, const hf_exporter_desc* desc) {
  return register_format(ctx, desc, abi::ExtensionKind::exporter, "register_exporter");
}

// --- streams (command-thread; an exporter's worker is the command thread's
// delegate while the export waits for it, Q-PLUGIN-51) ----------------------

bool on_command_thread(hf_ctx ctx) {
  const bridge::Services* services = bridge::services_of(*abi::slot_of(ctx));
  return services != nullptr && services->session != nullptr && services->session->acts_for_command_thread();
}

hf_status istream_read_impl(hf_ctx ctx, hf_istream stream, void* buffer, std::uint64_t capacity, std::uint64_t* got) {
  if (!on_command_thread(ctx)) {
    return HF_E_WRONG_THREAD;
  }
  if (stream == nullptr || stream->stream == nullptr || got == nullptr || (capacity > 0 && buffer == nullptr)) {
    return HF_E_INVALID_ARG;
  }
  const std::size_t bytes = capacity;  // LP64: no cast (GCC -Wuseless-cast)
  const auto n = stream->stream->read(std::span{static_cast<std::byte*>(buffer), bytes});
  if (!n.ok()) {
    abi::slot_of(ctx)->emitter.emit_host(n.error());
    return HF_E_IO;
  }
  *got = n.value();
  return HF_OK;
}

hf_status istream_seek_impl(hf_ctx ctx, hf_istream stream, std::uint64_t offset) {
  if (!on_command_thread(ctx)) {
    return HF_E_WRONG_THREAD;
  }
  if (stream == nullptr || stream->stream == nullptr) {
    return HF_E_INVALID_ARG;
  }
  return stream->stream->seek(offset) ? HF_OK : HF_E_INVALID_ARG;
}

hf_status istream_size_impl(hf_ctx ctx, hf_istream stream, std::uint64_t* size) {
  if (!on_command_thread(ctx)) {
    return HF_E_WRONG_THREAD;
  }
  if (stream == nullptr || stream->stream == nullptr || size == nullptr) {
    return HF_E_INVALID_ARG;
  }
  *size = stream->stream->size();
  return HF_OK;
}

hf_status ostream_write_impl(hf_ctx ctx, hf_ostream stream, const void* data, std::uint64_t len) {
  if (!on_command_thread(ctx)) {
    return HF_E_WRONG_THREAD;
  }
  if (stream == nullptr || stream->stream == nullptr || (len > 0 && data == nullptr)) {
    return HF_E_INVALID_ARG;
  }
  const std::size_t bytes = len;  // LP64: no cast (GCC -Wuseless-cast)
  const auto written = stream->stream->write(std::span{static_cast<const std::byte*>(data), bytes});
  if (!written.ok()) {
    return written.error().code == codes::kOutputTooLarge ? HF_E_LIMIT : HF_E_IO;
  }
  return HF_OK;
}

}  // namespace

hefesto::diag::Outcome<FormatInfo> read_format_desc(const hf_format_desc& raw, std::string_view prefix) {
  const auto desc = abi::read_struct<hf_format_desc>(&raw);
  if (!desc) {
    return hefesto::diag::make(abi_codes::kRegMalformed, "format descriptor: struct_size below 4 bytes");
  }
  constexpr std::array<DataKind, 3> kKinds = {DataKind::layout, DataKind::schematic, DataKind::netlist};
  if (desc->data_kind < 0 || desc->data_kind > HF_DATA_NETLIST) {
    return hefesto::diag::make(abi_codes::kRegMalformed, "format data kind " + std::to_string(desc->data_kind) +
                                                             " is not one of HF_DATA_*");
  }
  auto id = text_of(desc->id, "format id");
  if (!id.ok()) {
    return id.error();
  }
  auto name = text_of(desc->display_name, "format display name");
  if (!name.ok()) {
    return name.error();
  }
  auto extensions = extensions_of(*desc);
  if (!extensions.ok()) {
    return extensions.error();
  }
  FormatInfo info{std::move(id).value(), std::move(name).value(), std::move(extensions).value(),
                  kKinds.at(static_cast<std::size_t>(desc->data_kind))};
  if (auto valid = FormatRegistry::validate(prefix, info); !valid.ok()) {
    return valid.error();
  }
  return info;
}

void install_host_functions(abi::HostFunctionTable& table) {
  table.set<HF_FN_REGISTER_IMPORTER>(&register_importer_impl);
  table.set<HF_FN_REGISTER_EXPORTER>(&register_exporter_impl);
  table.set<HF_FN_ISTREAM_READ>(&istream_read_impl);
  table.set<HF_FN_ISTREAM_SEEK>(&istream_seek_impl);
  table.set<HF_FN_ISTREAM_SIZE>(&istream_size_impl);
  table.set<HF_FN_OSTREAM_WRITE>(&ostream_write_impl);
}

}  // namespace hefesto::plugin::io
