// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// viafix: the test plugin of tests/golden/PLUGIN/CASES.md (org.example.viafix 1.2.0, prefix viafix; m13-plugins
// task 10.4). Built with hefesto/plugin.hpp. Its commands are small, deterministic probes of the bridge:
//
//   viafix::stitch -pitch <double=0.34> -layer <layer>        40 squares (mutating; PLUGIN-CMD-01, -ARG-01, -CLI-01)
//   viafix::stitchn -count <int> -layer <layer> -pitch <0.34> N squares (mutating; caps and benchmarks)
//   viafix::stitch_fail -after <int=3> -layer <layer>         paints `after` squares, then HF_E_INTERNAL with
//                                                             VIAFIX-STITCH-001 (PLUGIN-CMD-02)
//   viafix::mark -pitch <double=0.34>                         `property viafix:pitch <pitch>` (PLUGIN-DB-02)
//   viafix::double -value <double>                            returns the double (PLUGIN-ARG-03)
//   viafix::spawn -command <string>                           run_command from a thread it creates; returns
//                                                             the status as an int (PLUGIN-THRD-01)
//   viafix::calls                                             handler calls so far, this one excluded (PLUGIN-CMD-03)
//   viafix::diag -code <string> -severity <info|warning|error|bogus>  emits one diagnostic (PLUGIN-DIAG-01)
//   viafix::run -line <string>                                run_command(line); returns the status (PLUGIN-SEC-07)
//   viafix::recurse -depth <int>                              nests through run_command (PLUGIN-THR-03)
//
// Square i of a stitch is 4 x 4 internal units at x = i * step, y = 0, step = llround(pitch * 100) (on the min
// tech, 1 unit = 0.01 um, so -pitch is in um there); each is painted with `box <x1>i 0i <x2>i 4i` and
// `paint <layer>`. tools/golden/authoring/plugin_cases.py writes the same lines as the Magic reference.

#include <hefesto/plugin.hpp>

#include <charconv>
#include <cmath>
#include <string>
#include <thread>

namespace {

std::uint64_t g_calls = 0;  // handler calls, viafix::calls excluded

std::string shortest(double value) {
  char buffer[64];
  const auto r = std::to_chars(buffer, buffer + sizeof buffer, value);
  return std::string(buffer, r.ptr);
}

hf::Result<void> paint_squares(hf::Host& host, std::int64_t count, double pitch, std::string_view layer) {
  const std::int64_t step = std::llround(pitch * 100.0);
  for (std::int64_t i = 0; i < count; ++i) {
    const std::int64_t x = i * step;
    hf::Result<std::string> box = host.run("box " + std::to_string(x) + "i 0i " + std::to_string(x + 4) + "i 4i");
    if (!box.ok()) return box.status();
    hf::Result<std::string> paint = host.run("paint " + std::string(layer));
    if (!paint.ok()) return paint.status();
  }
  return {};
}

std::int32_t severity_of(std::string_view name) {
  if (name == "info") return HF_SEVERITY_INFO;
  if (name == "warning") return HF_SEVERITY_WARNING;
  if (name == "error") return HF_SEVERITY_ERROR;
  return 7;  // undocumented: the host records it as error
}

class Viafix final : public hf::Plugin {
 public:
  Viafix() : hf::Plugin("viafix") {}

  hf::Result<void> init(hf::Host& host) override {
    using B = hf::CommandBuilder;
    B commands[] = {
        B("stitch").mutates().arg_double("pitch", 0.34).arg_layer("layer").handler(&stitch),
        B("stitchn").mutates().arg_int("count").arg_layer("layer").arg_double("pitch", 0.34).handler(&stitchn),
        B("stitch_fail").mutates().arg_int("after", 3).arg_layer("layer").handler(&stitch_fail),
        B("mark").mutates().arg_double("pitch", 0.34).handler(&mark),
        B("double").arg_double("value").handler(&value),
        B("spawn").arg_string("command").handler(&spawn),
        B("calls").handler(&calls),
        B("diag").arg_string("code").arg_enum("severity", {"info", "warning", "error", "bogus"}, "warning").handler(&diag),
        B("run").mutates().arg_string("line").handler(&run),
        B("recurse").mutates().arg_int("depth").handler(&recurse),
    };
    for (B& b : commands) {
      hf::Result<void> r = add(host, std::move(b));
      if (!r.ok()) return r;
    }
    return {};
  }

 private:
  static hf::Result<hf::Value> stitch(hf::Host& host, const hf::Call& call) {
    ++g_calls;
    hf::Result<void> r = paint_squares(host, 40, call.real("pitch"), call.string("layer"));
    if (!r.ok()) return r.status();
    return hf::Value();
  }
  static hf::Result<hf::Value> stitchn(hf::Host& host, const hf::Call& call) {
    ++g_calls;
    hf::Result<void> r = paint_squares(host, call.integer("count"), call.real("pitch"), call.string("layer"));
    if (!r.ok()) return r.status();
    return hf::Value();
  }
  static hf::Result<hf::Value> stitch_fail(hf::Host& host, const hf::Call& call) {
    ++g_calls;
    hf::Result<void> r = paint_squares(host, call.integer("after"), 0.34, call.string("layer"));
    if (!r.ok()) return r.status();
    return hf::Result<hf::Value>::error(hf::Status::internal, "VIAFIX-STITCH-001", "stitch failed after painting");
  }
  static hf::Result<hf::Value> mark(hf::Host& host, const hf::Call& call) {
    ++g_calls;
    hf::Result<std::string> r = host.run("property viafix:pitch " + shortest(call.real("pitch")));
    if (!r.ok()) return r.status();
    return hf::Value();
  }
  static hf::Result<hf::Value> value(hf::Host& /*host*/, const hf::Call& call) {
    ++g_calls;
    return hf::Value(call.real("value"));
  }
  static hf::Result<hf::Value> spawn(hf::Host& host, const hf::Call& call) {
    ++g_calls;
    const std::string line(call.string("command"));
    hf::Status status = hf::Status::ok;
    std::thread worker([&] { status = host.run(line).status(); });
    worker.join();
    return hf::Value(std::int64_t{hf::to_c(status)});
  }
  static hf::Result<hf::Value> calls(hf::Host& /*host*/, const hf::Call& /*call*/) {
    return hf::Value(static_cast<std::int64_t>(g_calls));
  }
  static hf::Result<hf::Value> diag(hf::Host& host, const hf::Call& call) {
    ++g_calls;
    hf_diagnostic d{};
    d.struct_size = sizeof d;
    d.severity = severity_of(call.string("severity"));
    d.code = hf::str(call.string("code"));
    d.text = hf::str("diagnostic from viafix");
    host.api()->emit_diagnostic(host.ctx(), &d);
    return hf::Value();
  }
  static hf::Result<hf::Value> run(hf::Host& host, const hf::Call& call) {
    ++g_calls;
    return hf::Value(std::int64_t{hf::to_c(host.run(call.string("line")).status())});
  }
  static hf::Result<hf::Value> recurse(hf::Host& host, const hf::Call& call) {
    ++g_calls;
    const std::int64_t depth = call.integer("depth");
    if (depth <= 0) return hf::Value(std::int64_t{0});
    hf::Result<std::string> inner = host.run("viafix::recurse -depth " + std::to_string(depth - 1));
    if (!inner.ok()) return inner.status();
    return hf::Value(std::int64_t{0});
  }
};

}  // namespace

HF_PLUGIN(Viafix)
