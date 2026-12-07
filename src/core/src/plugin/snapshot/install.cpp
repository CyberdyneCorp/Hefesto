// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// plugin/snapshot: the host functions this module implements, installed
// into each plugin's table by abi::install_all_host_functions
// (hefesto/plugin/abi/host_installers.hpp): the snapshot queries and the
// batched paint query (design D16; Q-PLUGIN-28). snapshot_open is
// command-thread (it reads the editor); the queries are any-thread: they
// read only the snapshot's immutable copy. LIST layouts:
//   snapshot_tech        [[name plane type contact] ...]
//   snapshot_cell_info   [name x0 y0 x1 y1 is_edit_cell]
//   snapshot_children    [[id cell a b c d e f xlo xhi ylo yhi xsep ysep] ...]
//   snapshot_labels      [[text layer x0 y0 x1 y1 is_port port_index] ...]
//   snapshot_properties  [[key value] ...] (by key)
//   snapshot_selection   [selection_cell {x0 y0 x1 y1}|{} box_cell edit_cell]
// where `cell` is the hf_cell handle as an integer (0: none).
// Owner: IO.

#include <algorithm>
#include <cstring>
#include <limits>
#include <memory>
#include <string>
#include <utility>

#include "hefesto/editor/editor_state.hpp"
#include "hefesto/plugin/abi/host_installers.hpp"
#include "hefesto/plugin/abi/strings.hpp"
#include "hefesto/plugin/abi/struct_reader.hpp"
#include "hefesto/plugin/bridge/services.hpp"
#include "hefesto/plugin/bridge/values.hpp"
#include "hefesto/plugin/io/handles.hpp"
#include "hefesto/plugin/snapshot/codes.hpp"
#include "hefesto/tech/technology.hpp"

namespace hefesto::plugin::snapshot {

namespace {

using hefesto::cmd::Value;

Value integer(std::int64_t v) {
  return Value{v};
}

template <typename T>
T* adopt(abi::PluginSlot& slot, std::unique_ptr<T> object) {
  T* raw = object.release();
  slot.allocations.adopt(raw, [raw] { delete raw; });  // NOLINT(cppcoreguidelines-owning-memory)
  return raw;
}

hf_status hand_out(hf_ctx ctx, const Value& value, hf_value* out, hf_buffer* owner) {
  if (out == nullptr || owner == nullptr) {
    return HF_E_INVALID_ARG;
  }
  auto* tree = adopt(*abi::slot_of(ctx), std::make_unique<bridge::ValueTree>(value));
  *out = tree->root();
  *owner = reinterpret_cast<hf_buffer>(tree);  // NOLINT(cppcoreguidelines-pro-type-reinterpret-cast)
  return HF_OK;
}

hf_status not_found(hf_ctx ctx, std::string_view code, std::string text) {
  abi::slot_of(ctx)->emitter.emit_host(hefesto::diag::make(code, std::move(text)));
  return HF_E_NOT_FOUND;
}

// The snapshot cell behind `cell`, or null.
const Cell* cell_of(hf_snapshot snapshot, hf_cell cell) {
  const auto index = io::cell_index(cell);
  if (snapshot == nullptr || !index) {
    return nullptr;
  }
  return snapshot->snapshot.cell(*index);
}

Value rect_values(const db::Rect& r) {
  return Value{Value::List{integer(r.x0), integer(r.y0), integer(r.x1), integer(r.y1)}};
}

hf_status open_impl(hf_ctx ctx, hf_snapshot* out) {
  const bridge::Services* services = bridge::services_of(*abi::slot_of(ctx));
  editor::EditorState* editor =
      services != nullptr && services->session != nullptr ? services->session->editor() : nullptr;
  if (out == nullptr) {
    return HF_E_INVALID_ARG;
  }
  if (editor == nullptr) {
    return HF_E_STATE;
  }
  // command-thread: the edit cell and the database lock belong to the
  // dispatcher, which holds the lock exclusively for a whole command; a
  // worker would race on edit_cell or wait for the command that joins it.
  if (!services->session->on_command_thread()) {
    return HF_E_WRONG_THREAD;
  }
  auto handle = std::make_unique<hf_snapshot_s>();
  handle->snapshot = take(*editor, editor->edit_cell);
  *out = adopt(*abi::slot_of(ctx), std::move(handle));
  return HF_OK;
}

hf_status tech_impl(hf_ctx ctx, hf_snapshot snapshot, hf_value* out, hf_buffer* owner) {
  if (snapshot == nullptr) {
    return HF_E_INVALID_ARG;
  }
  Value::List layers;
  for (const Layer& layer : snapshot->snapshot.data().layers) {
    layers.emplace_back(Value::List{Value{layer.name}, Value{layer.plane}, integer(layer.type),
                                    integer(layer.contact ? 1 : 0)});
  }
  return hand_out(ctx, Value{std::move(layers)}, out, owner);
}

hf_status cell_find_impl(hf_ctx ctx, hf_snapshot snapshot, hf_str name, hf_cell* out) {
  const auto text = abi::check_str(name, abi::kMaxDescriptorString, "cell name");
  if (snapshot == nullptr || out == nullptr || !text.ok()) {
    return HF_E_INVALID_ARG;
  }
  const auto index = snapshot->snapshot.find_cell(text.value());
  if (!index) {
    return not_found(ctx, codes::kUnknownCell, "snapshot: no cell \"" + std::string{text.value()} + "\"");
  }
  *out = io::cell_handle(*index);
  return HF_OK;
}

hf_status cell_info_impl(hf_ctx ctx, hf_snapshot snapshot, hf_cell cell, hf_value* out, hf_buffer* owner) {
  const Cell* c = cell_of(snapshot, cell);
  if (c == nullptr) {
    return HF_E_INVALID_ARG;
  }
  const bool edit = c->name == snapshot->snapshot.data().edit_cell;
  Value::List info{Value{c->name}};
  for (const db::Coord v : {c->bbox.x0, c->bbox.y0, c->bbox.x1, c->bbox.y1}) {
    info.push_back(integer(v));
  }
  info.push_back(integer(edit ? 1 : 0));
  return hand_out(ctx, Value{std::move(info)}, out, owner);
}

hf_status children_impl(hf_ctx ctx, hf_snapshot snapshot, hf_cell cell, hf_value* out, hf_buffer* owner) {
  const Cell* c = cell_of(snapshot, cell);
  if (c == nullptr) {
    return HF_E_INVALID_ARG;
  }
  Value::List children;
  for (const Child& child : c->children) {
    const db::Transform& t = child.transform;
    const db::ArrayInfo& a = child.array;
    const auto handle = static_cast<std::int64_t>(child.cell) + 1;
    children.emplace_back(Value::List{Value{child.id}, integer(handle), integer(t.a), integer(t.b), integer(t.c),
                                      integer(t.d), integer(t.e), integer(t.f), integer(a.xlo), integer(a.xhi),
                                      integer(a.ylo), integer(a.yhi), integer(a.xsep), integer(a.ysep)});
  }
  return hand_out(ctx, Value{std::move(children)}, out, owner);
}

std::string layer_name(const Snapshot& snap, tech::TileType type) {
  for (const Layer& layer : snap.data().layers) {
    if (layer.type == type) {
      return layer.name;
    }
  }
  return "space";
}

hf_status labels_impl(hf_ctx ctx, hf_snapshot snapshot, hf_cell cell, hf_value* out, hf_buffer* owner) {
  const Cell* c = cell_of(snapshot, cell);
  if (c == nullptr) {
    return HF_E_INVALID_ARG;
  }
  Value::List labels;
  for (const db::Label& l : c->labels) {
    labels.emplace_back(Value::List{Value{l.text}, Value{layer_name(snapshot->snapshot, l.type)}, integer(l.rect.x0),
                                    integer(l.rect.y0), integer(l.rect.x1), integer(l.rect.y1),
                                    integer(l.is_port() ? 1 : 0), integer(l.port_index)});
  }
  return hand_out(ctx, Value{std::move(labels)}, out, owner);
}

hf_status properties_impl(hf_ctx ctx, hf_snapshot snapshot, hf_cell cell, hf_value* out, hf_buffer* owner) {
  const Cell* c = cell_of(snapshot, cell);
  if (c == nullptr) {
    return HF_E_INVALID_ARG;
  }
  std::vector<std::pair<std::string, std::string>> pairs;
  c->properties.for_each([&](std::string_view key, const db::PropertyValue& value) {
    pairs.emplace_back(std::string{key}, db::property_text(value));
  });
  std::sort(pairs.begin(), pairs.end());
  Value::List properties;
  for (auto& [key, value] : pairs) {
    properties.emplace_back(Value::List{Value{std::move(key)}, Value{std::move(value)}});
  }
  return hand_out(ctx, Value{std::move(properties)}, out, owner);
}

hf_status selection_impl(hf_ctx ctx, hf_snapshot snapshot, hf_value* out, hf_buffer* owner) {
  if (snapshot == nullptr) {
    return HF_E_INVALID_ARG;
  }
  const Data& data = snapshot->snapshot.data();
  const std::int64_t selection = data.selection ? static_cast<std::int64_t>(*data.selection) + 1 : 0;
  Value box = data.box ? rect_values(*data.box) : Value{Value::List{}};
  return hand_out(ctx, Value{Value::List{integer(selection), std::move(box), Value{data.box_cell}, Value{data.edit_cell}}},
                  out, owner);
}

db::Coord clamp(std::int64_t v) {
  return static_cast<db::Coord>(std::clamp<std::int64_t>(v, -db::kInfinity, db::kInfinity));
}

hf_status paint_begin_impl(hf_ctx ctx, hf_snapshot snapshot, hf_cell cell, hf_str layer, const hf_rect* clip,
                           hf_paint_iter* out) {
  const auto name = abi::check_str(layer, abi::kMaxDescriptorString, "layer name");
  const auto index = io::cell_index(cell);
  if (out == nullptr || !name.ok() || cell_of(snapshot, cell) == nullptr) {
    return HF_E_INVALID_ARG;
  }
  const Layer* found = snapshot->snapshot.find_layer(name.value());
  if (found == nullptr) {
    return not_found(ctx, codes::kUnknownLayer, "snapshot: no layer \"" + std::string{name.value()} + "\"");
  }
  std::optional<db::Rect> area;
  if (clip != nullptr) {
    const auto r = abi::read_struct<hf_rect>(clip);
    if (!r) {
      return HF_E_INVALID_ARG;
    }
    area = db::Rect{clamp(r->x0), clamp(r->y0), clamp(r->x1), clamp(r->y1)};
  }
  auto iter = begin(snapshot->snapshot, *index, found->type, area);
  if (!iter) {
    return HF_E_INVALID_ARG;
  }
  *out = adopt(*abi::slot_of(ctx), std::make_unique<hf_paint_iter_s>(hf_paint_iter_s{std::move(*iter)}));
  return HF_OK;
}

hf_status paint_iter_next_impl(hf_ctx /*ctx*/, hf_paint_iter iter, hf_rect* buffer, std::uint32_t capacity,
                               std::uint32_t* count) {
  if (iter == nullptr || count == nullptr || (capacity > 0 && buffer == nullptr)) {
    return HF_E_INVALID_ARG;
  }
  if (capacity == 0) {
    *count = 0;
    return HF_OK;
  }
  const std::uint32_t stride = abi::peek_struct_size(buffer);
  if (stride < sizeof(hf_rect)) {
    return HF_E_INVALID_ARG;  // every 1.0 field must fit in an element
  }
  auto* bytes = reinterpret_cast<unsigned char*>(buffer);  // NOLINT(cppcoreguidelines-pro-type-reinterpret-cast)
  *count = iter->iter.next(capacity, [bytes, stride](std::uint32_t i, const db::Rect& r) {
    const hf_rect out{stride, 0, r.x0, r.y0, r.x1, r.y1};
    std::memcpy(bytes + static_cast<std::size_t>(i) * stride, &out, sizeof out);
  });
  return HF_OK;
}

}  // namespace

void install_host_functions(abi::HostFunctionTable& table) {
  table.set<HF_FN_SNAPSHOT_OPEN>(&open_impl);
  table.set<HF_FN_SNAPSHOT_TECH>(&tech_impl);
  table.set<HF_FN_SNAPSHOT_CELL_FIND>(&cell_find_impl);
  table.set<HF_FN_SNAPSHOT_CELL_INFO>(&cell_info_impl);
  table.set<HF_FN_SNAPSHOT_CHILDREN>(&children_impl);
  table.set<HF_FN_SNAPSHOT_PAINT_BEGIN>(&paint_begin_impl);
  table.set<HF_FN_PAINT_ITER_NEXT>(&paint_iter_next_impl);
  table.set<HF_FN_SNAPSHOT_LABELS>(&labels_impl);
  table.set<HF_FN_SNAPSHOT_PROPERTIES>(&properties_impl);
  table.set<HF_FN_SNAPSHOT_SELECTION>(&selection_impl);
}

}  // namespace hefesto::plugin::snapshot
