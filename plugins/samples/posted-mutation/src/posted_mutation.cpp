// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// posted-mutation: the threading sample plugin (capability plugin-sdk, Requirement "Sample plugins";
// capability plugin-api, Requirement "Threading rules", scenario "Posted command"; m13-plugins task 10.7,
// golden case PLUGIN-THR-01).
//
//   postmut::demo [-layer <layer>]
//
// submits a task. On the host's background worker the task first tries `paint <layer>` with run_command,
// which a worker may not do (HF_E_WRONG_THREAD, nothing runs), then queues the same line with post_command
// (HF_OK). The handler waits for the task and returns both statuses, `-6 0`. The paint itself runs after the
// command, on the command thread, between two commands: its own undo group, logged as a top-level command.

#include <hefesto/plugin.hpp>

#include <future>
#include <memory>
#include <string>
#include <utility>

namespace {

class PostedMutation final : public hf::Plugin {
 public:
  PostedMutation() : hf::Plugin("postmut") {}

  hf::Result<void> init(hf::Host& host) override {
    return add(host, hf::CommandBuilder("demo")
                         .help("from a worker: run_command (refused off the command thread), then post_command")
                         .arg_layer("layer", "metal1")
                         .arg_help("the layer the posted paint uses")
                         .handler(&PostedMutation::demo));
  }

 private:
  // The statuses the worker saw: run_command, then post_command.
  using Statuses = std::pair<hf::Status, hf::Status>;

  static hf::Result<hf::Value> demo(hf::Host& host, const hf::Call& call) {
    const std::string line = "paint " + std::string(call.string("layer"));
    auto done = std::make_shared<std::promise<Statuses>>();
    std::future<Statuses> statuses = done->get_future();
    hf::Result<void> submitted = host.submit("posted-mutation demo", [line, done](hf::Host& worker, hf::Task&) {
      const hf::Status run = worker.run(line).status();  // a worker is not the command thread
      const hf::Status post = worker.post(line);         // runs later, on the command thread
      done->set_value({run, post});
      return hf::Status::ok;
    });
    if (!submitted.ok()) {
      return submitted.status();
    }
    const Statuses seen = statuses.get();  // the task neither blocks on nor waits for the command thread
    return hf::Value(hf::Value::List{hf::Value(static_cast<std::int64_t>(seen.first)),
                                     hf::Value(static_cast<std::int64_t>(seen.second))});
  }
};

}  // namespace

HF_PLUGIN(PostedMutation)
