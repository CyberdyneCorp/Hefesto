// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// throwing (org.example.thrower, prefix thrower): a hefesto/plugin.hpp plugin whose handler throws and does not
// catch (capability plugin-api, Requirement "Stable C ABI", scenario "Exception at the boundary"; PLUGIN-ABI-04).
//   thrower::boom                 throws std::runtime_error("boom")
//   thrower::opaque               throws an int (not a std::exception)
//   thrower::ok                   returns 1 (the plugin keeps working after a throw)
// The wrapper must turn each throw into HF_E_INTERNAL with one error diagnostic THROWER-EXCEPTION-001 whose
// text is what() ("boom") or "unknown exception", and no exception may reach the host.

#include <hefesto/plugin.hpp>

#include <stdexcept>

namespace {

class Thrower final : public hf::Plugin {
 public:
  Thrower() : hf::Plugin("thrower") {}

  hf::Result<void> init(hf::Host& host) override {
    hf::Result<void> r = add(host, hf::CommandBuilder("boom").handler(&boom));
    if (r.ok()) r = add(host, hf::CommandBuilder("opaque").handler(&opaque));
    if (r.ok()) r = add(host, hf::CommandBuilder("ok").handler(&fine));
    return r;
  }

 private:
  static hf::Result<hf::Value> boom(hf::Host& /*host*/, const hf::Call& /*call*/) { throw std::runtime_error("boom"); }
  static hf::Result<hf::Value> opaque(hf::Host& /*host*/, const hf::Call& /*call*/) { throw 42; }
  static hf::Result<hf::Value> fine(hf::Host& /*host*/, const hf::Call& /*call*/) { return hf::Value(1); }
};

}  // namespace

HF_PLUGIN(Thrower)
