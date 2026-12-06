// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// hello-cpp: the C++20 sample plugin (capability plugin-sdk, Requirement "Sample plugins"; m13-plugins task
// 10.2). The same command as hello-c, `hellocpp::greet -name <string>` returning `hi <name>`, written with
// the header-only wrapper hefesto/plugin.hpp: a schema built with hf::CommandBuilder, a handler returning
// hf::Result<hf::Value> (the wrapper owns and releases the result), a diagnostic, and HF_PLUGIN for the
// entry point (hf_plugin_entry, or hf_plugin_entry_hellocpp as a built-in).

#include <hefesto/plugin.hpp>

#include <string>

namespace {

class Hello final : public hf::Plugin {
 public:
  Hello() : hf::Plugin("hellocpp") {}

  hf::Result<void> init(hf::Host& host) override {
    return add(host, hf::CommandBuilder("greet")
                         .help("returns hi <name>")
                         .arg_string("name")
                         .arg_help("who to greet")
                         .handler(&Hello::greet));
  }

 private:
  static hf::Result<hf::Value> greet(hf::Host& host, const hf::Call& call) {
    std::string text = "hi " + std::string(call.string("name"));
    host.emit(hf::Severity::info, "HELLOCPP-GREET-001", text);
    return hf::Value(std::move(text));
  }
};

}  // namespace

HF_PLUGIN(Hello)
