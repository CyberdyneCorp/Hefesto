// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// rect-csv-io: the importer and exporter sample (capability plugin-sdk, Requirement "Sample plugins"; capability
// plugin-api, Requirements "Importers and exporters", "Import and export commands"; m13-plugins task 10.3).
//
//   import -format example.rect-csv rects.csv            paints each row into the edit cell (one undo group)
//   export -format example.rect-csv -cell top rects.csv  writes the cell's own paint, layer by layer
//
// The importer creates paint only through run_command (`box <x1>i <y1>i <x2>i <y2>i` then `paint <layer>`),
// never through a pointer into the database; the host gives it a byte stream, never a path. The format and
// its bounds are in rect_csv.hpp.

#include <hefesto/plugin.hpp>

#include "rect_csv.hpp"

#include <array>
#include <cstddef>
#include <string>
#include <vector>

namespace {

constexpr std::size_t kChunk = 64 * 1024;
constexpr std::size_t kBatch = 256;

hf::Diagnostic diagnostic(std::string_view code, std::string text) {
  return hf::Diagnostic{hf::Severity::error, std::string(code), std::move(text)};
}

// The layer-type names of a snapshot's technology value, in technology order. The value is a LIST whose
// first item is the LIST of layers; a layer is its name (STRING) or a LIST that starts with its name.
std::vector<std::string> layer_names(const hf_value& tech) {
  std::vector<std::string> names;
  if (tech.kind != HF_VALUE_LIST || tech.count == 0) return names;
  const hf_value& layers = tech.items[0].kind == HF_VALUE_LIST ? tech.items[0] : tech;
  for (std::uint64_t i = 0; i < layers.count; ++i) {
    const hf_value& layer = layers.items[i];
    const hf_value* name = layer.kind == HF_VALUE_LIST && layer.count > 0 ? &layer.items[0] : &layer;
    if (name->kind == HF_VALUE_STRING) names.emplace_back(hf::view(name->s));
  }
  return names;
}

class RectCsv final : public hf::Plugin {
 public:
  RectCsv() : hf::Plugin("example") {}

  hf::Result<void> init(hf::Host& host) override {
    const hf::Format format{"example.rect-csv", "Rectangle CSV", {"csv"}, HF_DATA_LAYOUT};
    hf::Result<void> r = add_importer(host, format, &RectCsv::import);
    if (!r.ok()) return r;
    return add_exporter(host, format, &RectCsv::export_cell);
  }

 private:
  static hf::Result<void> import(hf::Host& host, hf::IStream& in) {
    hf::Status failed = hf::Status::ok;
    rectcsv::Reader reader([&](const rectcsv::Row& row) {
      for (const std::string& line : {rectcsv::box_command(row), rectcsv::paint_command(row)}) {
        hf::Result<std::string> r = host.run(line);
        if (!r.ok()) {
          failed = r.status();
          return false;
        }
      }
      return true;
    });
    std::array<std::byte, kChunk> buffer{};
    while (reader.ok()) {
      hf::Result<std::span<std::byte>> got = in.read(buffer);
      if (!got.ok()) return hf::Result<void>::error(got.status(), std::string(rectcsv::kStreamError), "read failed");
      if (got.value().empty()) break;
      reader.feed(std::string_view(reinterpret_cast<const char*>(got.value().data()), got.value().size()));
    }
    reader.finish();
    if (failed != hf::Status::ok) return failed;  // the host's diagnostic says why the command failed
    if (!reader.ok()) {
      const rectcsv::Error& e = reader.error();
      return hf::Result<void>(hf::Status::invalid_arg, {diagnostic(e.code, e.text)});
    }
    return {};
  }

  static hf::Result<void> export_cell(hf::Host& /*host*/, const hf::Snapshot& snapshot, hf_cell cell, hf::OStream& out) {
    std::vector<std::string> layers;
    hf::Result<void> tech = snapshot.tech([&](const hf_value& value) { layers = layer_names(value); });
    if (!tech.ok()) return tech;
    hf::Result<void> w = out.write(std::string(rectcsv::kHeader) + "\n");
    std::uint64_t rows = 0;
    for (const std::string& layer : layers) {
      if (!w.ok()) return w;
      w = export_layer(snapshot, cell, layer, out, rows);
    }
    return w;
  }

  static hf::Result<void> export_layer(const hf::Snapshot& snapshot, hf_cell cell, const std::string& layer,
                                       hf::OStream& out, std::uint64_t& rows) {
    hf::Result<hf::PaintIter> iter = snapshot.paint(cell, layer);
    if (!iter.ok()) return iter.status();
    std::array<hf_rect, kBatch> buffer{};
    auto batches = iter.value().batches(buffer);
    for (std::span<hf_rect> batch : batches) {
      rows += batch.size();
      if (rows > rectcsv::kMaxRows) {
        return hf::Result<void>(hf::Status::limit, {diagnostic(rectcsv::kTooManyRows, "more than 1000000 rectangles")});
      }
      std::string text;
      for (const hf_rect& r : batch) text += rectcsv::format_row(layer, r.x0, r.y0, r.x1, r.y1);
      hf::Result<void> w = out.write(text);
      if (!w.ok()) return w;
    }
    return batches.status();
  }
};

}  // namespace

HF_PLUGIN(RectCsv)
