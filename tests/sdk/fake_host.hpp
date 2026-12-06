// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// An in-process stand-in for the host side of hefesto/plugin.h, for the SDK tests (tests/sdk) and the
// fuzz_plugin_rect_csv target: it fills an hf_host_api with functions that record what a plugin does
// (diagnostics, registrations, command lines) and serve byte streams from memory. It is not the host: no
// schema validation, permission or thread check happens here (those are the core's, tests/unit/plugin);
// the SDK tests only need to see what crosses the boundary. Owner: SDK (m13-plugins design D3).

#ifndef HEFESTO_TESTS_SDK_FAKE_HOST_HPP
#define HEFESTO_TESTS_SDK_FAKE_HOST_HPP

#include <hefesto/plugin.h>

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <memory>
#include <utility>
#include <functional>
#include <string>
#include <string_view>
#include <vector>

namespace hefesto::sdk_test {

struct RecordedDiagnostic {
  std::int32_t severity = 0;
  std::string code;
  std::string text;
};

struct RecordedCommand {
  std::string name;
  std::uint32_t flags = 0;
  std::vector<hf_arg_desc> args;      // names/help point into arg_text
  std::vector<std::string> arg_names;
  std::vector<std::int32_t> arg_types;
  std::vector<std::uint32_t> arg_required;
  hf_command_fn handler = nullptr;
  void* user = nullptr;
};

struct RecordedFormat {
  std::string id;
  std::string display_name;
  std::vector<std::string> extensions;
  std::int32_t data_kind = 0;
  hf_import_fn import_fn = nullptr;
  hf_export_fn export_fn = nullptr;
  void* user = nullptr;
};

// One fake host per test. The hf_ctx handed to the plugin is this object.
class FakeHost {
 public:
  FakeHost() {
    api_.struct_size = sizeof(hf_host_api);
    api_.version_major = HF_API_VERSION_MAJOR;
    api_.version_minor = HF_API_VERSION_MINOR;
    api_.supported_major_count = 1;
    api_.supported_majors[0] = HF_API_VERSION_MAJOR;
    api_.build_id = HF_API_BUILD_ID;
    api_.release = &release;
    api_.emit_diagnostic = &emit_diagnostic;
    api_.has_fn = &has_fn;
    api_.host_version = &host_version;
    api_.register_command = &register_command;
    api_.register_importer = &register_importer;
    api_.register_exporter = &register_exporter;
    api_.run_command = &run_command;
    api_.snapshot_tech = &snapshot_tech;
    api_.snapshot_paint_begin = &snapshot_paint_begin;
    api_.paint_iter_next = &paint_iter_next;
    api_.istream_read = &istream_read;
    api_.istream_seek = &istream_seek;
    api_.istream_size = &istream_size;
    api_.ostream_write = &ostream_write;
  }
  FakeHost(const FakeHost&) = delete;
  FakeHost& operator=(const FakeHost&) = delete;

  [[nodiscard]] const hf_host_api* api() const noexcept { return &api_; }
  [[nodiscard]] hf_ctx ctx() noexcept { return reinterpret_cast<hf_ctx>(this); }  // NOLINT

  // Loads a plugin from its entry function and runs init (registrations open only during init).
  hf_status load(hf_plugin_entry_fn entry) {
    std::memset(&plugin_, 0, sizeof plugin_);
    const hf_status s = entry(&api_, &plugin_);
    if (s != HF_OK) return s;
    in_init_ = true;
    const hf_status init = plugin_.init(ctx(), plugin_.user);
    in_init_ = false;
    return init;
  }
  [[nodiscard]] const hf_plugin_api& plugin() const noexcept { return plugin_; }

  // Runs a registered command with the given values (schema order, defaults applied by the caller); the
  // result is copied to `text` (Tcl-ish: int, double with %.17g, string) and released through the plugin.
  hf_status call(std::string_view name, const std::vector<hf_value>& args, std::string* text = nullptr) {
    const RecordedCommand* command = find(name);
    if (command == nullptr) return HF_E_NOT_FOUND;
    hf_command_call c{};
    c.struct_size = sizeof c;
    c.arg_count = static_cast<std::uint32_t>(args.size());
    c.args = args.empty() ? nullptr : args.data();
    c.name = hf_str{command->name.data(), command->name.size()};
    hf_value result{};
    result.struct_size = sizeof result;
    ++calls_;
    const hf_status s = command->handler(ctx(), command->user, &c, &result);
    last_result_kind_ = result.kind;
    if (text != nullptr) *text = format(result);
    if (result.owner_token != nullptr) plugin_.release(plugin_.user, result.owner_token);
    return s;
  }

  // Runs the registered importer of `format_id` over `bytes`.
  hf_status import(std::string_view format_id, std::string_view bytes) {
    const RecordedFormat* f = find_format(format_id, true);
    if (f == nullptr) return HF_E_NOT_FOUND;
    input_.assign(bytes.begin(), bytes.end());
    position_ = 0;
    return f->import_fn(ctx(), f->user, reinterpret_cast<hf_istream>(&input_));  // NOLINT
  }
  // Runs the registered exporter of `format_id` with null snapshot handles; the output goes to output().
  hf_status export_to(std::string_view format_id) {
    const RecordedFormat* f = find_format(format_id, false);
    if (f == nullptr) return HF_E_NOT_FOUND;
    output_.clear();
    return f->export_fn(ctx(), f->user, nullptr, nullptr, reinterpret_cast<hf_ostream>(&output_));  // NOLINT
  }

  // What the plugin did.
  std::vector<RecordedDiagnostic> diagnostics;
  std::vector<std::string> lines;  // run_command lines in order
  std::vector<RecordedCommand> commands;
  std::vector<RecordedFormat> formats;
  std::vector<hf_status> registration_statuses;
  std::function<hf_status(std::string_view)> on_run;  // optional: the status run_command returns
  std::uint64_t output_cap = UINT64_MAX;
  // The paint the exporter sees: layer names in technology order, each with its tiles.
  std::vector<std::pair<std::string, std::vector<hf_rect>>> paint_layers;               // ostream_write fails with HF_E_LIMIT past it
  std::int32_t last_result_kind_ = HF_VALUE_NONE;
  std::uint64_t calls_ = 0;

  [[nodiscard]] const std::string& output() const noexcept { return output_; }
  [[nodiscard]] const RecordedCommand* find(std::string_view name) const {
    for (const RecordedCommand& c : commands) {
      if (c.name == name) return &c;
    }
    return nullptr;
  }

 private:
  static FakeHost* self(hf_ctx ctx) noexcept { return reinterpret_cast<FakeHost*>(ctx); }  // NOLINT
  static std::string copy(hf_str s) { return s.data == nullptr ? std::string{} : std::string(s.data, s.len); }

  static std::string format(const hf_value& v) {
    switch (v.kind) {
      case HF_VALUE_INT:
      case HF_VALUE_BOOL:
        return std::to_string(v.i);
      case HF_VALUE_DOUBLE: {
        char buffer[64];
        std::snprintf(buffer, sizeof buffer, "%.17g", v.d);  // NOLINT
        return buffer;
      }
      case HF_VALUE_STRING:
        return copy(v.s);
      case HF_VALUE_LIST:
        return format_list(v);
      default:
        return {};
    }
  }
  static std::string format_list(const hf_value& v) {
    std::string out;
    for (std::uint64_t i = 0; i < v.count; ++i) out += (i == 0 ? "" : " ") + format(v.items[i]);
    return out;
  }

  const RecordedFormat* find_format(std::string_view id, bool importer) const {
    for (const RecordedFormat& f : formats) {
      if (f.id == id && (importer ? f.import_fn != nullptr : f.export_fn != nullptr)) return &f;
    }
    return nullptr;
  }

  static hf_status release(hf_ctx ctx, void* handle) {
    FakeHost* host = self(ctx);
    host->iters_.erase(std::remove_if(host->iters_.begin(), host->iters_.end(),
                                      [&](const std::unique_ptr<Iter>& it) { return it.get() == handle; }),
                       host->iters_.end());
    return HF_OK;
  }
  // snapshot_tech as the core answers it: LIST [ LIST [ STRING name, STRING plane ] ... ] in technology order.
  static hf_status snapshot_tech(hf_ctx ctx, hf_snapshot, hf_value* out, hf_buffer* owner) {
    FakeHost* host = self(ctx);
    static const std::string plane = "plane";
    host->tech_fields_.assign(host->paint_layers.size() * 2, hf_value{});
    host->tech_layers_.assign(host->paint_layers.size(), hf_value{});
    for (std::size_t i = 0; i < host->paint_layers.size(); ++i) {
      hf_value* fields = &host->tech_fields_[2 * i];
      fields[0] = string_field(host->paint_layers[i].first);
      fields[1] = string_field(plane);
      hf_value& layer = host->tech_layers_[i];
      layer.struct_size = sizeof(hf_value);
      layer.kind = HF_VALUE_LIST;
      layer.items = fields;
      layer.count = 2;
    }
    *out = hf_value{};
    out->struct_size = sizeof(hf_value);
    out->kind = HF_VALUE_LIST;
    out->items = host->tech_layers_.data();
    out->count = host->tech_layers_.size();
    *owner = nullptr;
    return HF_OK;
  }
  static hf_value string_field(const std::string& text) {
    hf_value v{};
    v.struct_size = sizeof v;
    v.kind = HF_VALUE_STRING;
    v.s = hf_str{text.data(), text.size()};
    return v;
  }
  static hf_status snapshot_paint_begin(hf_ctx ctx, hf_snapshot, hf_cell, hf_str layer, const hf_rect*,
                                        hf_paint_iter* out) {
    FakeHost* host = self(ctx);
    for (std::size_t i = 0; i < host->paint_layers.size(); ++i) {
      if (host->paint_layers[i].first == copy(layer)) {
        host->iters_.push_back(std::make_unique<Iter>(Iter{i, 0}));
        *out = reinterpret_cast<hf_paint_iter>(host->iters_.back().get());  // NOLINT
        return HF_OK;
      }
    }
    return HF_E_NOT_FOUND;
  }
  static hf_status paint_iter_next(hf_ctx ctx, hf_paint_iter iter, hf_rect* buffer, std::uint32_t capacity,
                                   std::uint32_t* count) {
    FakeHost* host = self(ctx);
    auto* it = reinterpret_cast<Iter*>(iter);  // NOLINT
    const std::vector<hf_rect>& tiles = host->paint_layers[it->layer].second;
    std::uint32_t n = 0;
    for (; n < capacity && it->next < tiles.size(); ++n) buffer[n] = tiles[it->next++];
    *count = n;
    return HF_OK;
  }
  static hf_status emit_diagnostic(hf_ctx ctx, const hf_diagnostic* d) {
    self(ctx)->diagnostics.push_back({d->severity, copy(d->code), copy(d->text)});
    return HF_OK;
  }
  static hf_status has_fn(hf_ctx, std::uint32_t index, bool* out) {
    *out = index < HF_FN_COUNT_1_0;
    return HF_OK;
  }
  static hf_status host_version(hf_ctx, std::uint32_t* major, std::uint32_t* minor, hf_str* product) {
    *major = HF_API_VERSION_MAJOR;
    *minor = HF_API_VERSION_MINOR;
    *product = hf_str{"fake", 4};
    return HF_OK;
  }
  static hf_status register_command(hf_ctx ctx, const hf_command_desc* d) {
    FakeHost* host = self(ctx);
    const hf_status s = host->in_init_ ? HF_OK : HF_E_STATE;
    host->registration_statuses.push_back(s);
    if (s != HF_OK) return s;
    RecordedCommand c;
    c.name = copy(d->name);
    c.flags = d->flags;
    c.handler = d->handler;
    c.user = d->user;
    for (std::uint32_t i = 0; i < d->arg_count; ++i) {
      c.arg_names.push_back(copy(d->args[i].name));
      c.arg_types.push_back(d->args[i].type);
      c.arg_required.push_back(d->args[i].required);
    }
    host->commands.push_back(std::move(c));
    return HF_OK;
  }
  static RecordedFormat record_format(const hf_format_desc& f) {
    RecordedFormat out;
    out.id = copy(f.id);
    out.display_name = copy(f.display_name);
    out.data_kind = f.data_kind;
    for (std::uint32_t i = 0; i < f.extension_count; ++i) out.extensions.push_back(copy(f.extensions[i]));
    return out;
  }
  static hf_status register_importer(hf_ctx ctx, const hf_importer_desc* d) {
    if (!self(ctx)->in_init_) return HF_E_STATE;
    RecordedFormat f = record_format(d->format);
    f.import_fn = d->run;
    f.user = d->user;
    self(ctx)->formats.push_back(std::move(f));
    return HF_OK;
  }
  static hf_status register_exporter(hf_ctx ctx, const hf_exporter_desc* d) {
    if (!self(ctx)->in_init_) return HF_E_STATE;
    RecordedFormat f = record_format(d->format);
    f.export_fn = d->run;
    f.user = d->user;
    self(ctx)->formats.push_back(std::move(f));
    return HF_OK;
  }
  static hf_status run_command(hf_ctx ctx, hf_str line, hf_str* result, hf_buffer* owner) {
    FakeHost* host = self(ctx);
    host->lines.push_back(copy(line));
    if (result != nullptr) *result = hf_str{nullptr, 0};
    if (owner != nullptr) *owner = nullptr;
    return host->on_run ? host->on_run(host->lines.back()) : HF_OK;
  }
  static hf_status istream_read(hf_ctx ctx, hf_istream, void* buffer, std::uint64_t capacity, std::uint64_t* got) {
    FakeHost* host = self(ctx);
    const std::uint64_t left = host->input_.size() - host->position_;
    const std::uint64_t n = std::min(left, capacity);
    if (n > 0) std::memcpy(buffer, host->input_.data() + host->position_, n);
    host->position_ += n;
    *got = n;
    return HF_OK;
  }
  static hf_status istream_seek(hf_ctx ctx, hf_istream, std::uint64_t offset) {
    FakeHost* host = self(ctx);
    if (offset > host->input_.size()) return HF_E_INVALID_ARG;
    host->position_ = offset;
    return HF_OK;
  }
  static hf_status istream_size(hf_ctx ctx, hf_istream, std::uint64_t* size) {
    *size = self(ctx)->input_.size();
    return HF_OK;
  }
  static hf_status ostream_write(hf_ctx ctx, hf_ostream, const void* data, std::uint64_t len) {
    FakeHost* host = self(ctx);
    if (host->output_.size() + len > host->output_cap) return HF_E_LIMIT;
    host->output_.append(static_cast<const char*>(data), len);
    return HF_OK;
  }

  struct Iter {
    std::size_t layer = 0;
    std::size_t next = 0;
  };
  std::vector<std::unique_ptr<Iter>> iters_;
  std::vector<hf_value> tech_fields_;
  std::vector<hf_value> tech_layers_;
  hf_host_api api_{};
  hf_plugin_api plugin_{};
  bool in_init_ = false;
  std::string input_;
  std::uint64_t position_ = 0;
  std::string output_;
};

// Values for FakeHost::call.
inline hf_value int_value(std::int64_t i) {
  hf_value v{};
  v.struct_size = sizeof v;
  v.kind = HF_VALUE_INT;
  v.i = i;
  return v;
}
inline hf_value double_value(double d) {
  hf_value v{};
  v.struct_size = sizeof v;
  v.kind = HF_VALUE_DOUBLE;
  v.d = d;
  return v;
}
inline hf_rect rect(std::int64_t x0, std::int64_t y0, std::int64_t x1, std::int64_t y1) {
  hf_rect r{};
  r.struct_size = sizeof r;
  r.x0 = x0;
  r.y0 = y0;
  r.x1 = x1;
  r.y1 = y1;
  return r;
}
inline hf_value string_value(std::string_view s) {
  hf_value v{};
  v.struct_size = sizeof v;
  v.kind = HF_VALUE_STRING;
  v.s = hf_str{s.data(), s.size()};
  return v;
}

}  // namespace hefesto::sdk_test

#endif  // HEFESTO_TESTS_SDK_FAKE_HOST_HPP
