// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// PLUGIN-SDK-02 and task 4.1: hefesto/plugin.hpp compiles as C++20 with -Wall -Wextra -pedantic -Werror, with
// exceptions on and off and with -fno-rtti, and exercises every wrapper type so each template is instantiated.
// Built as a MODULE without visibility flags, it is also the library of the "no wrapper symbol exported" check.

#include <hefesto/plugin.hpp>

#include <array>
#include <string>

namespace {

class Probe final : public hf::Plugin {
 public:
  Probe() : hf::Plugin("probe") {}

  hf::Result<void> init(hf::Host& host) override {
    hf::Result<void> r = add(host, hf::CommandBuilder("all")
                                       .mutates()
                                       .arg_int("i", 1)
                                       .arg_double("d", 0.5)
                                       .arg_bool("b", false)
                                       .arg_string("s")
                                       .arg_enum("e", {"a", "b"}, "a")
                                       .handler(&Probe::all));
    if (!r.ok()) return r;
    const hf::Format format{"probe.fmt", "Probe", {"prb"}, HF_DATA_LAYOUT};
    r = add_importer(host, format, &Probe::import);
    if (!r.ok()) return r;
    return add_exporter(host, format, &Probe::export_cell);
  }

 private:
  static hf::Result<hf::Value> all(hf::Host& host, const hf::Call& call) {
    hf::Result<std::string> line = host.run("box 0i 0i 1i 1i");
    if (!line.ok()) return line.status();
    hf::Result<hf::Snapshot> snap = host.snapshot();
    if (!snap.ok()) return snap.status();
    return hf::Value(hf::Value::List{call.integer("i"), call.real("d"), call.boolean("b"), std::string(call.string("s"))});
  }
  static hf::Result<void> import(hf::Host& /*host*/, hf::IStream& in) {
    std::array<std::byte, 16> buffer{};
    hf::Result<std::uint64_t> size = in.size();
    if (!size.ok()) return size.status();
    hf::Result<std::span<std::byte>> got = in.read(buffer);
    return got.ok() ? in.seek(0) : hf::Result<void>(got.status());
  }
  static hf::Result<void> export_cell(hf::Host& /*host*/, const hf::Snapshot& snapshot, hf_cell cell, hf::OStream& out) {
    hf::Result<hf::PaintIter> iter = snapshot.paint(cell, "metal1");
    if (!iter.ok()) return iter.status();
    std::array<hf_rect, 8> buffer{};
    auto batches = iter.value().batches(buffer);
    for (std::span<hf_rect> batch : batches) {
      hf::Result<void> w = out.write(std::to_string(batch.size()));
      if (!w.ok()) return w;
    }
    return snapshot.tech([](const hf_value&) {});
  }
};

}  // namespace

HF_PLUGIN(Probe)
