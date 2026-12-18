// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The `hefesto::plugin` Tcl namespace of a script plugin's interpreter
// (capability plugin-api, Requirement "Script plugins"; m13-plugins design
// D19; Q-PLUGIN-57, -58; the editor stubs are src/sdk/tcl/hefesto-plugin.tcl).
//
// Every command calls this plugin's host table (abi::PluginSlot::host_api),
// the table native plugins get, so the state, thread and permission checks
// (PLUGIN-SEC-001), the argument and result rules and the logging are the
// same; a host status other than HF_OK is a Tcl error carrying the record
// the host emitted. The registrations are a Tcl prelude (kPrelude) that
// turns the script form into flat words for the natives `_register_command`
// and `_register_format`, which build the C descriptors.
//
// post_command is wired to the host table (Q-PLUGIN-52). The panel and
// overlay commands, register_check and register_pdk_item have no Tcl form
// yet and answer CORE-NOTIMPL-014 (plugin::not_implemented).
//
// Owner: SCRIPT (m13-plugins design D3).

#include <algorithm>
#include <array>
#include <charconv>
#include <cstdint>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>
#include <vector>

#include "hefesto/plugin/abi/codes.hpp"
#include "hefesto/plugin/bridge/registration.hpp"
#include "hefesto/plugin/bridge/values.hpp"
#include "hefesto/plugin/not_implemented.hpp"
#include "hefesto/plugin/script/codes.hpp"
#include "hefesto/plugin/script/paint_cap.hpp"
#include "plugin/script/script_internal.hpp"

namespace hefesto::plugin::script {

PaintDrained drain_paint(const PaintNext& next, std::size_t cap, const std::function<void(const hf_rect&)>& take) {
  std::vector<hf_rect> batch(kPaintBatch, hf_rect{sizeof(hf_rect), 0, 0, 0, 0, 0});
  std::size_t taken = 0;
  for (;;) {
    std::uint32_t count = 0;
    const hf_status status = next(batch, count);
    if (status != HF_OK) {
      return {PaintEnd::failed, status};
    }
    if (count == 0) {
      return {};
    }
    count = std::min(count, kPaintBatch);
    if (taken + count > cap) {
      return {PaintEnd::too_many, HF_OK};
    }
    for (std::uint32_t i = 0; i < count; ++i) {
      take(batch[i]);
    }
    taken += count;
  }
}

namespace {

namespace hdiag = hefesto::diag;
using hefesto::cmd::CommandResult;
using hefesto::cmd::Invocation;
using hefesto::cmd::Value;
using Impl = ScriptPlugin::Impl;

/// Caps of the Tcl forms (Q-PLUGIN-58): bytes per istream_read; the
/// rectangles per snapshot_paint are in paint_cap.hpp.
constexpr std::uint64_t kMaxReadBytes = std::uint64_t{16} << 20U;

// The script form of the registrations (Q-PLUGIN-57). A command's body is a
// procedure of one word, the argument values in schema order, which the
// prefix spreads into variables named after the arguments on the body's
// first line (so Tcl's -errorline is the body's own line). The procedure
// is defined only for names the host may accept, and removed again when
// the host refuses the registration.
constexpr std::string_view kPrelude = R"tcl(
namespace eval ::hefesto::plugin {
    namespace eval _cmd {}
    namespace eval _imp {}
    namespace eval _exp {}
    variable _shutdown {}
    variable _argv {}

    proc _options {allowed words} {
        if {[llength $words] % 2} {
            return -code error "option [lindex $words end] has no value"
        }
        set result {}
        foreach {key value} $words {
            if {$key ni $allowed} {
                return -code error "unknown option \"$key\": must be [join $allowed {, }]"
            }
            dict set result $key $value
        }
        return $result
    }

    proc _option {options key default} {
        if {[dict exists $options $key]} {
            return [dict get $options $key]
        }
        return $default
    }

    proc _valid_name {name} {
        return [regexp {^[a-z][a-z0-9_]{0,47}$} $name]
    }

    proc _arg_words {item} {
        set rest [lassign $item name type]
        set required 0
        set hasdefault 0
        set default {}
        set help {}
        set values {}
        while {[llength $rest]} {
            set rest [lassign $rest word]
            switch -exact -- $word {
                required {set required 1}
                optional {set required 0}
                -default {set rest [lassign $rest default]; set hasdefault 1}
                -help {set rest [lassign $rest help]}
                -values {set rest [lassign $rest values]}
                default {return -code error "argument \"$name\": unknown word \"$word\""}
            }
        }
        return [list $name $type $required $hasdefault $default $help [llength $values] {*}$values]
    }

    proc register_command {name spec body args} {
        set options [_options {-help -mutates} $args]
        set help [_option $options -help {}]
        set mutates [string is true -strict [_option $options -mutates 0]]
        set flat {}
        set names {}
        set valid [_valid_name $name]
        foreach item $spec {
            set words [_arg_words $item]
            lappend names [lindex $words 0]
            set valid [expr {$valid && [_valid_name [lindex $words 0]]}]
            lappend flat {*}$words
        }
        set proc ::hefesto::plugin::_cmd::$name
        if {$valid} {
            proc $proc {__hefesto_argv} "lassign \$__hefesto_argv $names;$body"
        }
        if {[catch {_register_command $name $help $mutates [llength $spec] {*}$flat} message]} {
            if {$valid} {rename $proc {}}
            return -code error $message
        }
        return
    }

    proc _register_io {direction params id extensions body options} {
        set options [_options {-name -kind} $options]
        set display [_option $options -name $id]
        set kind [_option $options -kind layout]
        set valid [regexp {^[a-z][a-z0-9_]{0,47}\.[a-z][a-z0-9_-]{0,47}$} $id]
        set proc ::hefesto::plugin::_[string range $direction 0 2]::$id
        if {$valid} {
            proc $proc $params $body
        }
        if {[catch {_register_format $direction $id $display $kind [llength $extensions] {*}$extensions} message]} {
            if {$valid} {rename $proc {}}
            return -code error $message
        }
        return
    }

    proc register_importer {id extensions body args} {
        _register_io importer {in} $id $extensions $body $args
    }

    proc register_exporter {id extensions body args} {
        _register_io exporter {snapshot cell out} $id $extensions $body $args
    }

    proc on_shutdown {body} {
        variable _shutdown $body
        return
    }

    proc _run_shutdown {} {
        variable _shutdown
        if {$_shutdown ne {}} {
            uplevel #0 $_shutdown
        }
        return
    }
}
)tcl";

// ---- helpers ----------------------------------------------------------------

hf_str str(std::string_view text) noexcept {
  return hf_str{text.data(), text.size()};
}

CommandResult wrong_words(std::string_view usage) {
  return bad_call("wrong # args: should be \"hefesto::plugin::" + std::string{usage} + "\"");
}

std::optional<std::int64_t> integer(std::string_view word) {
  std::int64_t value = 0;
  const auto [end, error] = std::from_chars(word.data(), word.data() + word.size(), value);
  if (word.empty() || error != std::errc{} || end != word.data() + word.size()) {
    return std::nullopt;
  }
  return value;
}

/// Calls a host function with the last record cleared first.
template <class Call>
hf_status host_call(Impl& impl, Call&& call) {
  impl.last_host.reset();
  return std::forward<Call>(call)(impl.slot->host_api, impl.slot->ctx());
}

/// The snapshot behind `word`, or the failure naming it.
std::optional<hf_snapshot> snapshot_of(const Impl& impl, std::string_view word) {
  const auto* entry = impl.handles.find(word, HandleKind::snapshot);
  if (entry == nullptr) {
    return std::nullopt;
  }
  return static_cast<hf_snapshot>(entry->pointer);
}

hf_cell cell_of(std::int64_t value) noexcept {
  return reinterpret_cast<hf_cell>(static_cast<std::uintptr_t>(value));  // NOLINT: the LIST layouts' integer form
}

CommandResult unknown_handle(std::string_view word, std::string_view kind) {
  return bad_call("unknown " + std::string{kind} + " handle \"" + std::string{word.substr(0, 64)} + "\"");
}

// ---- registrations ------------------------------------------------------------

constexpr std::array<std::string_view, 8> kArgTypes = {"int", "double", "string", "bool",
                                                       "coord", "layer", "cell", "enum"};

std::optional<std::int32_t> arg_type(std::string_view name) {
  const auto found = std::find(kArgTypes.begin(), kArgTypes.end(), name);
  if (found == kArgTypes.end()) {
    return std::nullopt;
  }
  return static_cast<std::int32_t>(HF_ARG_INT + (found - kArgTypes.begin()));
}

/// The C descriptor of `_register_command` words, with the storage its
/// pointers refer to.
struct CommandWords {
  std::vector<std::vector<hf_str>> enums;
  std::vector<hf_arg_desc> args;
  hf_command_desc desc{};
};

// One argument from `words` at `at` (name type required hasdefault default
// help nvalues values...); the next position, or nullopt when malformed.
std::optional<std::size_t> read_arg(const std::vector<std::string>& words, std::size_t at, CommandWords& out,
                                    std::string& why) {
  constexpr std::size_t kFixed = 7;
  if (at + kFixed > words.size()) {
    why = "an argument description is cut short";
    return std::nullopt;
  }
  const auto type = arg_type(words[at + 1]);
  const auto count = integer(words[at + 6]);
  if (!type) {
    why = "argument \"" + words[at].substr(0, 64) + "\": type \"" + words[at + 1].substr(0, 64) +
          "\" is not int, double, string, bool, coord, layer, cell or enum";
    return std::nullopt;
  }
  if (!count || *count < 0 || static_cast<std::uint64_t>(*count) > words.size() - at - kFixed) {
    why = "argument \"" + words[at].substr(0, 64) + "\": the enum value count does not match its values";
    return std::nullopt;
  }
  hf_arg_desc arg{};
  arg.struct_size = sizeof(hf_arg_desc);
  arg.type = *type;
  arg.name = str(words[at]);
  arg.required = words[at + 2] == "1" ? 1U : 0U;
  arg.help = str(words[at + 5]);
  arg.default_value = bridge::make_value(words[at + 3] == "1" ? HF_VALUE_STRING : HF_VALUE_NONE);
  arg.default_value.s = str(words[at + 4]);
  auto& values = out.enums.emplace_back();
  for (std::int64_t i = 0; i < *count; ++i) {
    values.push_back(str(words[at + kFixed + static_cast<std::size_t>(i)]));
  }
  arg.enum_count = static_cast<std::uint32_t>(values.size());
  out.args.push_back(arg);
  return at + kFixed + static_cast<std::size_t>(*count);
}

}  // namespace

CommandResult bad_call(std::string text) {
  return CommandResult::failure(hdiag::make(codes::kBadCall, std::move(text)));
}

std::string_view status_name(hf_status status) noexcept {
  static constexpr std::array<std::string_view, 13> kNames = {
      "HF_OK",           "HF_E_INVALID_ARG", "HF_E_INTERNAL",  "HF_E_STATE",     "HF_E_UNDECLARED",
      "HF_E_PERMISSION", "HF_E_WRONG_THREAD", "HF_E_RECURSION", "HF_E_LIMIT",     "HF_E_NOT_FOUND",
      "HF_E_CANCELLED",  "HF_E_UNSUPPORTED", "HF_E_IO"};
  const auto index = static_cast<std::size_t>(-static_cast<std::int64_t>(status));
  return status <= 0 && index < kNames.size() ? kNames.at(index) : std::string_view{"HF_E_INTERNAL"};
}

CommandResult Impl::host_failure(std::string_view function, hf_status status) const {
  std::string text = "hefesto::plugin::" + std::string{function} + ": " + std::string{status_name(status)};
  hdiag::Diagnostic failure = last_host ? *last_host : hdiag::make(codes::kBadCall, text);
  if (last_host) {
    failure.text = text + ": " + last_host->code + " " + last_host->text;
  }
  return CommandResult::failure(std::move(failure));
}

namespace {

// A refused registration drops the binding it created (a re-bound one stays).
CommandResult finish_registration(Impl& impl, const std::string& key, bool existed, std::string_view function,
                                  hf_status status) {
  if (status == HF_OK) {
    return CommandResult::success();
  }
  if (!existed) {
    impl.bindings.erase(key);
  }
  return impl.host_failure(function, status);
}

}  // namespace

CommandResult Impl::register_command(const Invocation& invocation) {
  const auto& w = invocation.args;
  const auto count = w.size() >= 4 ? integer(w[3]) : std::nullopt;
  if (!count || *count < 0) {
    return bad_call("_register_command: malformed registration words");
  }
  CommandWords words;
  std::size_t at = 4;
  std::string why;
  for (std::int64_t i = 0; i < *count; ++i) {
    const auto next = read_arg(w, at, words, why);
    if (!next) {
      last_host.reset();
      const hf_status status = bridge::refuse(
          *slot, hdiag::make(plugin::codes::kRegMalformed, "register_command " + w[0].substr(0, 64) + ": " + why));
      return host_failure("register_command", status);
    }
    at = *next;
  }
  for (std::size_t i = 0; i < words.args.size(); ++i) {
    words.args[i].enum_values = words.enums[i].empty() ? nullptr : words.enums[i].data();
  }
  const std::string proc = "::hefesto::plugin::_cmd::" + w[0];
  const std::string key = "command:" + w[0];
  if (rebinding && bindings.contains(key)) {
    bind(BindingKind::command, w[0], proc);
    return CommandResult::success();
  }
  const bool existed = bindings.contains(key);
  Binding& binding = bind(BindingKind::command, w[0], proc);
  hf_command_desc& desc = words.desc;
  desc.struct_size = sizeof(hf_command_desc);
  desc.flags = w[2] == "1" ? HF_COMMAND_MUTATES : 0U;
  desc.name = str(w[0]);
  desc.help = str(w[1]);
  desc.args = words.args.empty() ? nullptr : words.args.data();
  desc.arg_count = static_cast<std::uint32_t>(words.args.size());
  desc.handler = &command_handler;
  desc.user = &binding;
  const hf_status status = host_call(*this, [&](const hf_host_api& api, hf_ctx ctx) {
    return api.register_command(ctx, &desc);
  });
  return finish_registration(*this, key, existed, "register_command", status);
}

CommandResult Impl::register_format(const Invocation& invocation) {
  const auto& w = invocation.args;
  const auto count = w.size() >= 5 ? integer(w[4]) : std::nullopt;
  if (!count || *count < 0 || static_cast<std::uint64_t>(*count) != w.size() - 5 ||
      (w[0] != "importer" && w[0] != "exporter")) {
    return bad_call("_register_format: malformed registration words");
  }
  static constexpr std::array<std::string_view, 3> kKinds = {"layout", "schematic", "netlist"};
  const auto kind = std::find(kKinds.begin(), kKinds.end(), w[3]);
  if (kind == kKinds.end()) {
    return bad_call("register_" + w[0] + " " + w[1].substr(0, 64) + ": -kind must be layout, schematic or netlist");
  }
  const bool importer = w[0] == "importer";
  std::vector<hf_str> extensions;
  for (std::size_t i = 5; i < w.size(); ++i) {
    extensions.push_back(str(w[i]));
  }
  const BindingKind binding_kind = importer ? BindingKind::importer : BindingKind::exporter;
  const std::string proc = std::string{importer ? "::hefesto::plugin::_imp::" : "::hefesto::plugin::_exp::"} + w[1];
  const std::string key = w[0] + ":" + w[1];
  if (rebinding && bindings.contains(key)) {
    bind(binding_kind, w[1], proc);
    return CommandResult::success();
  }
  const bool existed = bindings.contains(key);
  Binding& binding = bind(binding_kind, w[1], proc);
  hf_format_desc format{};
  format.struct_size = sizeof(hf_format_desc);
  format.data_kind = static_cast<std::int32_t>(kind - kKinds.begin());
  format.id = str(w[1]);
  format.display_name = str(w[2]);
  format.extensions = extensions.empty() ? nullptr : extensions.data();
  format.extension_count = static_cast<std::uint32_t>(extensions.size());
  hf_status status = HF_OK;
  if (importer) {
    const hf_importer_desc desc{sizeof(hf_importer_desc), 0, format, &import_handler, &binding};
    status = host_call(*this, [&](const hf_host_api& api, hf_ctx ctx) { return api.register_importer(ctx, &desc); });
  } else {
    const hf_exporter_desc desc{sizeof(hf_exporter_desc), 0, format, &export_handler, &binding};
    status = host_call(*this, [&](const hf_host_api& api, hf_ctx ctx) { return api.register_exporter(ctx, &desc); });
  }
  return finish_registration(*this, key, existed, "register_" + w[0], status);
}

namespace {

// ---- commands and diagnostics -------------------------------------------------

CommandResult run_command(Impl& impl, const Invocation& invocation) {
  if (invocation.args.size() != 1) {
    return wrong_words("run_command line");
  }
  hf_str text{};
  hf_buffer owner = nullptr;
  const std::string& line = invocation.args.front();
  hf_status status = HF_OK;
  {
    // The commands run on the host's behalf are not the plugin's
    // allocations (another interpreter may evaluate them).
    const AccountScope host_side{nullptr};
    status = host_call(impl, [&](const hf_host_api& api, hf_ctx ctx) {
      return api.run_command(ctx, str(line), &text, &owner);
    });
  }
  std::string result = text.data == nullptr ? std::string{} : std::string{text.data, text.len};
  if (owner != nullptr) {
    (void)impl.slot->host_api.release(impl.slot->ctx(), owner);
  }
  if (status != HF_OK) {
    return impl.host_failure("run_command", status);
  }
  return CommandResult::success(Value{std::move(result)});
}

// post_command line: queued for the command thread, run between two
// commands as its own undo step (THREAD, Q-PLUGIN-52).
CommandResult post_command(Impl& impl, const Invocation& invocation) {
  if (invocation.args.size() != 1) {
    return wrong_words("post_command line");
  }
  const std::string& line = invocation.args.front();
  const hf_status status =
      host_call(impl, [&](const hf_host_api& api, hf_ctx ctx) { return api.post_command(ctx, str(line)); });
  return status == HF_OK ? CommandResult::success() : impl.host_failure("post_command", status);
}

std::optional<std::int32_t> severity_of(std::string_view word) {
  if (word == "info") {
    return HF_SEVERITY_INFO;
  }
  if (word == "warning") {
    return HF_SEVERITY_WARNING;
  }
  if (word == "error") {
    return HF_SEVERITY_ERROR;
  }
  return std::nullopt;
}

// emit_diagnostic severity code text ?-cell name -x n -y n?
CommandResult emit_diagnostic(Impl& impl, const Invocation& invocation) {
  const auto& w = invocation.args;
  if (w.size() < 3 || (w.size() - 3) % 2 != 0) {
    return wrong_words("emit_diagnostic severity code text ?-cell name -x x -y y?");
  }
  const auto severity = severity_of(w[0]);
  if (!severity) {
    return bad_call("emit_diagnostic: severity \"" + w[0].substr(0, 64) + "\" is not info, warning or error");
  }
  hf_diagnostic d{};
  d.struct_size = sizeof(hf_diagnostic);
  d.severity = *severity;
  d.code = str(w[1]);
  d.text = str(w[2]);
  for (std::size_t i = 3; i < w.size(); i += 2) {
    const auto number = integer(w[i + 1]);
    if (w[i] == "-cell") {
      d.cell = str(w[i + 1]);
      d.has_location = 1;
    } else if ((w[i] == "-x" || w[i] == "-y") && number) {
      (w[i] == "-x" ? d.x : d.y) = *number;
    } else {
      return bad_call("emit_diagnostic: bad option \"" + w[i].substr(0, 64) + "\" or value");
    }
  }
  const hf_status status = host_call(impl, [&](const hf_host_api& api, hf_ctx ctx) {
    return api.emit_diagnostic(ctx, &d);
  });
  return status == HF_OK ? CommandResult::success() : impl.host_failure("emit_diagnostic", status);
}

// ---- snapshots ------------------------------------------------------------------

CommandResult snapshot_open(Impl& impl, const Invocation& invocation) {
  if (!invocation.args.empty()) {
    return wrong_words("snapshot_open");
  }
  hf_snapshot snapshot = nullptr;
  const hf_status status = host_call(impl, [&](const hf_host_api& api, hf_ctx ctx) {
    return api.snapshot_open(ctx, &snapshot);
  });
  if (status != HF_OK) {
    return impl.host_failure("snapshot_open", status);
  }
  return CommandResult::success(Value{impl.handles.add(HandleKind::snapshot, snapshot, true)});
}

/// A LIST query: the host's value converted, its buffer released.
template <class Query>
CommandResult list_query(Impl& impl, std::string_view function, Query&& query) {
  hf_value out = bridge::make_value(HF_VALUE_NONE);
  hf_buffer owner = nullptr;
  const hf_status status = host_call(impl, [&](const hf_host_api& api, hf_ctx ctx) {
    return std::forward<Query>(query)(api, ctx, &out, &owner);
  });
  if (status != HF_OK) {
    return impl.host_failure(function, status);
  }
  auto value = bridge::from_plugin_value(&out, function);
  (void)impl.slot->host_api.release(impl.slot->ctx(), owner);
  if (!value.ok()) {
    return CommandResult::failure(value.error());
  }
  return CommandResult::success(std::move(value).value());
}

using CellQuery = hf_status (*hf_host_api::*)(hf_ctx, hf_snapshot, hf_cell, hf_value*, hf_buffer*);

// snapshot_<name> snapshot cell
CommandResult cell_query(Impl& impl, const Invocation& invocation, std::string_view function, CellQuery member) {
  const auto& w = invocation.args;
  if (w.size() != 2) {
    return wrong_words(std::string{function} + " snapshot cell");
  }
  const auto snapshot = snapshot_of(impl, w[0]);
  const auto cell = integer(w[1]);
  if (!snapshot) {
    return unknown_handle(w[0], "snapshot");
  }
  if (!cell) {
    return bad_call(std::string{function} + ": cell \"" + w[1].substr(0, 64) + "\" is not a cell handle");
  }
  return list_query(impl, function, [&](const hf_host_api& api, hf_ctx ctx, hf_value* out, hf_buffer* owner) {
    return (api.*member)(ctx, *snapshot, cell_of(*cell), out, owner);
  });
}

CommandResult snapshot_tech(Impl& impl, const Invocation& invocation, bool selection) {
  const std::string_view function = selection ? "snapshot_selection" : "snapshot_tech";
  if (invocation.args.size() != 1) {
    return wrong_words(std::string{function} + " snapshot");
  }
  const auto snapshot = snapshot_of(impl, invocation.args[0]);
  if (!snapshot) {
    return unknown_handle(invocation.args[0], "snapshot");
  }
  return list_query(impl, function, [&](const hf_host_api& api, hf_ctx ctx, hf_value* out, hf_buffer* owner) {
    return selection ? api.snapshot_selection(ctx, *snapshot, out, owner) : api.snapshot_tech(ctx, *snapshot, out, owner);
  });
}

CommandResult snapshot_cell_find(Impl& impl, const Invocation& invocation) {
  const auto& w = invocation.args;
  if (w.size() != 2) {
    return wrong_words("snapshot_cell_find snapshot name");
  }
  const auto snapshot = snapshot_of(impl, w[0]);
  if (!snapshot) {
    return unknown_handle(w[0], "snapshot");
  }
  hf_cell cell = nullptr;
  const hf_status status = host_call(impl, [&](const hf_host_api& api, hf_ctx ctx) {
    return api.snapshot_cell_find(ctx, *snapshot, str(w[1]), &cell);
  });
  if (status != HF_OK) {
    return impl.host_failure("snapshot_cell_find", status);
  }
  return CommandResult::success(Value{static_cast<std::int64_t>(reinterpret_cast<std::uintptr_t>(cell))});  // NOLINT
}

std::optional<hf_rect> clip_of(std::string_view word) {
  hf_rect clip{sizeof(hf_rect), 0, 0, 0, 0, 0};
  std::array<std::int64_t*, 4> fields{&clip.x0, &clip.y0, &clip.x1, &clip.y1};
  std::size_t n = 0;
  std::size_t at = 0;
  while (at < word.size()) {
    const std::size_t start = word.find_first_not_of(' ', at);
    if (start == std::string_view::npos) {
      break;
    }
    const std::size_t stop = std::min(word.find(' ', start), word.size());
    const auto value = integer(word.substr(start, stop - start));
    if (!value || n == fields.size()) {
      return std::nullopt;
    }
    *fields.at(n++) = *value;
    at = stop;
  }
  return n == fields.size() ? std::optional<hf_rect>{clip} : std::nullopt;
}

// Every rectangle of the iterator, or the failure.
CommandResult drain(Impl& impl, hf_paint_iter iter) {
  Value::List rects;
  const std::size_t cap = paint_rect_cap(impl.limits.memory_bytes);
  const PaintDrained drained = drain_paint(
      [&impl, iter](std::span<hf_rect> batch, std::uint32_t& count) {
        return host_call(impl, [&](const hf_host_api& api, hf_ctx ctx) {
          return api.paint_iter_next(ctx, iter, batch.data(), static_cast<std::uint32_t>(batch.size()), &count);
        });
      },
      cap,
      [&rects](const hf_rect& r) {
        rects.push_back(Value{Value::List{Value{r.x0}, Value{r.y0}, Value{r.x1}, Value{r.y1}}});
      });
  if (drained.end == PaintEnd::failed) {
    return impl.host_failure("snapshot_paint", drained.status);
  }
  if (drained.end == PaintEnd::too_many) {
    return bad_call(cap == kMaxPaintRects
                        ? std::string{"snapshot_paint: more than 1000000 rectangles; pass a clip rectangle"}
                        : "snapshot_paint: more than " + std::to_string(cap) + " rectangles, what the plugin's " +
                              std::to_string(impl.limits.memory_bytes >> 20U) +
                              " MiB memory limit holds; pass a clip rectangle");
  }
  return CommandResult::success(Value{std::move(rects)});
}

// snapshot_paint snapshot cell layer ?{x0 y0 x1 y1}?
CommandResult snapshot_paint(Impl& impl, const Invocation& invocation) {
  const auto& w = invocation.args;
  if (w.size() != 3 && w.size() != 4) {
    return wrong_words("snapshot_paint snapshot cell layer ?{x0 y0 x1 y1}?");
  }
  const auto snapshot = snapshot_of(impl, w[0]);
  const auto cell = integer(w[1]);
  const auto clip = w.size() == 4 ? clip_of(w[3]) : std::nullopt;
  if (!snapshot) {
    return unknown_handle(w[0], "snapshot");
  }
  if (!cell || (w.size() == 4 && !clip)) {
    return bad_call("snapshot_paint: the cell must be a cell handle and the clip four integers");
  }
  hf_paint_iter iter = nullptr;
  const hf_status status = host_call(impl, [&](const hf_host_api& api, hf_ctx ctx) {
    return api.snapshot_paint_begin(ctx, *snapshot, cell_of(*cell), str(w[2]), clip ? &*clip : nullptr, &iter);
  });
  if (status != HF_OK) {
    return impl.host_failure("snapshot_paint", status);
  }
  CommandResult result = drain(impl, iter);
  (void)impl.slot->host_api.release(impl.slot->ctx(), iter);
  return result;
}

// ---- streams ----------------------------------------------------------------

hf_istream istream_of(const Impl& impl, std::string_view word) {
  const auto* entry = impl.handles.find(word, HandleKind::istream);
  return entry == nullptr ? nullptr : static_cast<hf_istream>(entry->pointer);
}

// istream_read in ?count?: up to `count` bytes (65536 by default, at most 16 MiB).
CommandResult istream_read(Impl& impl, const Invocation& invocation) {
  const auto& w = invocation.args;
  if (w.empty() || w.size() > 2) {
    return wrong_words("istream_read in ?count?");
  }
  hf_istream in = istream_of(impl, w[0]);
  if (in == nullptr) {
    return unknown_handle(w[0], "istream");
  }
  const auto count = w.size() == 2 ? integer(w[1]) : std::optional<std::int64_t>{65536};
  if (!count || *count < 0 || static_cast<std::uint64_t>(*count) > kMaxReadBytes) {
    return bad_call("istream_read: the count must be 0-16777216 bytes");
  }
  std::string bytes(static_cast<std::size_t>(*count), '\0');
  std::uint64_t got = 0;
  const hf_status status = host_call(impl, [&](const hf_host_api& api, hf_ctx ctx) {
    return api.istream_read(ctx, in, bytes.data(), bytes.size(), &got);
  });
  if (status != HF_OK) {
    return impl.host_failure("istream_read", status);
  }
  const std::size_t kept = got < bytes.size() ? got : bytes.size();  // LP64: std::size_t is 64 bits
  bytes.resize(kept);
  return CommandResult::success(Value{std::move(bytes)});
}

CommandResult istream_seek(Impl& impl, const Invocation& invocation) {
  const auto& w = invocation.args;
  if (w.size() != 2) {
    return wrong_words("istream_seek in offset");
  }
  hf_istream in = istream_of(impl, w[0]);
  const auto offset = integer(w[1]);
  if (in == nullptr) {
    return unknown_handle(w[0], "istream");
  }
  if (!offset || *offset < 0) {
    return bad_call("istream_seek: the offset must be a byte count of 0 or more");
  }
  const hf_status status = host_call(impl, [&](const hf_host_api& api, hf_ctx ctx) {
    return api.istream_seek(ctx, in, static_cast<std::uint64_t>(*offset));
  });
  return status == HF_OK ? CommandResult::success() : impl.host_failure("istream_seek", status);
}

CommandResult istream_size(Impl& impl, const Invocation& invocation) {
  if (invocation.args.size() != 1) {
    return wrong_words("istream_size in");
  }
  hf_istream in = istream_of(impl, invocation.args[0]);
  if (in == nullptr) {
    return unknown_handle(invocation.args[0], "istream");
  }
  std::uint64_t size = 0;
  const hf_status status = host_call(impl, [&](const hf_host_api& api, hf_ctx ctx) {
    return api.istream_size(ctx, in, &size);
  });
  return status == HF_OK ? CommandResult::success(Value{static_cast<std::int64_t>(size)})
                         : impl.host_failure("istream_size", status);
}

CommandResult ostream_write(Impl& impl, const Invocation& invocation) {
  const auto& w = invocation.args;
  if (w.size() != 2) {
    return wrong_words("ostream_write out data");
  }
  const auto* entry = impl.handles.find(w[0], HandleKind::ostream);
  if (entry == nullptr) {
    return unknown_handle(w[0], "ostream");
  }
  auto* out = static_cast<hf_ostream>(entry->pointer);
  const hf_status status = host_call(impl, [&](const hf_host_api& api, hf_ctx ctx) {
    return api.ostream_write(ctx, out, w[1].data(), w[1].size());
  });
  return status == HF_OK ? CommandResult::success() : impl.host_failure("ostream_write", status);
}

// ---- the rest -----------------------------------------------------------------

CommandResult release(Impl& impl, const Invocation& invocation) {
  if (invocation.args.size() != 1) {
    return wrong_words("release handle");
  }
  const auto* entry = impl.handles.find(invocation.args[0], HandleKind::snapshot);
  if (entry == nullptr || !entry->owned) {
    return unknown_handle(invocation.args[0], "releasable");
  }
  void* pointer = impl.handles.take(invocation.args[0])->pointer;
  const hf_status status = host_call(impl, [&](const hf_host_api& api, hf_ctx ctx) {
    return api.release(ctx, pointer);
  });
  return status == HF_OK ? CommandResult::success() : impl.host_failure("release", status);
}

CommandResult host_version(Impl& impl, const Invocation& invocation) {
  if (!invocation.args.empty()) {
    return wrong_words("host_version");
  }
  std::uint32_t major = 0;
  std::uint32_t minor = 0;
  hf_str product{};
  const hf_status status = host_call(impl, [&](const hf_host_api& api, hf_ctx ctx) {
    return api.host_version(ctx, &major, &minor, &product);
  });
  if (status != HF_OK) {
    return impl.host_failure("host_version", status);
  }
  const std::string text = product.data == nullptr ? std::string{} : std::string{product.data, product.len};
  return CommandResult::success(Value{Value::List{Value{std::int64_t{major}}, Value{std::int64_t{minor}}, Value{text}}});
}

CommandResult has_fn(Impl& impl, const Invocation& invocation) {
  if (invocation.args.size() != 1) {
    return wrong_words("has_fn index");
  }
  const auto index = integer(invocation.args[0]);
  if (!index || *index < 0 || *index > UINT32_MAX) {
    return bad_call("has_fn: \"" + invocation.args[0].substr(0, 64) + "\" is not an HF_FN_* index");
  }
  bool present = false;
  const hf_status status = host_call(impl, [&](const hf_host_api& api, hf_ctx ctx) {
    return api.has_fn(ctx, static_cast<std::uint32_t>(*index), &present);
  });
  return status == HF_OK ? CommandResult::success(Value{std::int64_t{present ? 1 : 0}})
                         : impl.host_failure("has_fn", status);
}

// The commands whose Tcl form comes in a later round (CORE-NOTIMPL-014).
constexpr std::array<std::string_view, 7> kNotImplemented = {"register_check",    "register_panel", "register_overlay",
                                                             "register_pdk_item", "panel_set",      "overlay_publish",
                                                             "overlay_clear"};

using Native = CommandResult (*)(Impl&, const Invocation&);

struct NativeRow {
  std::string_view name;
  Native call;
};

const std::array<NativeRow, 19>& natives() {
  static const std::array<NativeRow, 19> rows = {{
      {"run_command", &run_command},
      {"post_command", &post_command},
      {"emit_diagnostic", &emit_diagnostic},
      {"snapshot_open", &snapshot_open},
      {"snapshot_tech", [](Impl& i, const Invocation& v) { return snapshot_tech(i, v, false); }},
      {"snapshot_selection", [](Impl& i, const Invocation& v) { return snapshot_tech(i, v, true); }},
      {"snapshot_cell_find", &snapshot_cell_find},
      {"snapshot_cell_info",
       [](Impl& i, const Invocation& v) { return cell_query(i, v, "snapshot_cell_info", &hf_host_api::snapshot_cell_info); }},
      {"snapshot_children",
       [](Impl& i, const Invocation& v) { return cell_query(i, v, "snapshot_children", &hf_host_api::snapshot_children); }},
      {"snapshot_labels",
       [](Impl& i, const Invocation& v) { return cell_query(i, v, "snapshot_labels", &hf_host_api::snapshot_labels); }},
      {"snapshot_properties",
       [](Impl& i, const Invocation& v) {
         return cell_query(i, v, "snapshot_properties", &hf_host_api::snapshot_properties);
       }},
      {"snapshot_paint", &snapshot_paint},
      {"istream_read", &istream_read},
      {"istream_seek", &istream_seek},
      {"istream_size", &istream_size},
      {"ostream_write", &ostream_write},
      {"release", &release},
      {"host_version", &host_version},
      {"has_fn", &has_fn},
  }};
  return rows;
}

}  // namespace

void install_tcl_api(Impl& impl, hefesto::script::Interpreter& interp) {
  Impl* self = &impl;
  for (const NativeRow& row : natives()) {
    const Native call = row.call;
    interp.define_command("::hefesto::plugin::" + std::string{row.name},
                          [self, call](const Invocation& invocation) { return call(*self, invocation); });
  }
  interp.define_command("::hefesto::plugin::_register_command",
                        [self](const Invocation& invocation) { return self->register_command(invocation); });
  interp.define_command("::hefesto::plugin::_register_format",
                        [self](const Invocation& invocation) { return self->register_format(invocation); });
  for (const std::string_view name : kNotImplemented) {
    interp.define_command("::hefesto::plugin::" + std::string{name}, [name](const Invocation&) {
      return CommandResult::failure(plugin::not_implemented("hefesto::plugin::" + std::string{name}));
    });
  }
  const hefesto::cmd::CommandResult prelude = interp.evaluate(kPrelude, hefesto::cmd::Origin::internal);
  if (!prelude.ok()) {
    throw std::runtime_error("the hefesto::plugin prelude failed: " +
                             (prelude.diagnostics.empty() ? std::string{} : prelude.diagnostics.front().text));
  }
}

}  // namespace hefesto::plugin::script
