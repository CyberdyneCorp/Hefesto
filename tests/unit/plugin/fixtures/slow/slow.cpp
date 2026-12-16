// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// slow (org.example.slow 1.0.0, prefix slow): `slow::sleep -ms <n>` sleeps n milliseconds on the command thread
// and returns n (capability plugin-api, Requirement "Threading rules": a command-thread callback longer than 2 s
// gives PLUGIN-PERF-001; PLUGIN-THR-02, m13-plugins task 12.2). `slow::task -ms <n>` submits a task that sleeps
// n milliseconds, reporting progress and honouring cancellation, and returns at once.

#include <hefesto/plugin.hpp>

#include <chrono>
#include <thread>

namespace {

class Slow final : public hf::Plugin {
 public:
  Slow() : hf::Plugin("slow") {}

  hf::Result<void> init(hf::Host& host) override {
    hf::Result<void> r = add(host, hf::CommandBuilder("sleep").arg_int("ms").handler(&sleep));
    if (r.ok()) r = add(host, hf::CommandBuilder("task").arg_int("ms").handler(&task));
    return r;
  }

 private:
  static hf::Result<hf::Value> sleep(hf::Host& /*host*/, const hf::Call& call) {
    const std::int64_t ms = call.integer("ms");
    std::this_thread::sleep_for(std::chrono::milliseconds(ms));
    return hf::Value(ms);
  }

  static hf::Result<hf::Value> task(hf::Host& host, const hf::Call& call) {
    const std::int64_t ms = call.integer("ms");
    hf::Result<void> submitted = host.submit("slow sleep", [ms](hf::Host& /*h*/, hf::Task& t) {
      for (std::int64_t done = 0; done < ms; done += 10) {
        if (t.cancelled()) return hf::Status::cancelled;
        (void)t.progress(static_cast<double>(done) / static_cast<double>(ms), "sleeping");
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
      }
      return hf::Status::ok;
    });
    if (!submitted.ok()) return submitted.status();
    return hf::Value(ms);
  }
};

}  // namespace

HF_PLUGIN(Slow)
