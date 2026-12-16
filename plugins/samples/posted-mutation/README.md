# posted-mutation

The threading sample plugin of the Hefesto plugin SDK (`org.hefesto.samples.posted-mutation`, prefix `postmut`). Licence: Apache-2.0.

Plugin callbacks that change the design run on the command thread. Work on another thread, such as a task submitted with `submit_task`, may not call `run_command`: the host answers `HF_E_WRONG_THREAD` and runs nothing. It queues the command with `post_command` instead, and the host runs it later on the command thread, between two commands, as its own undo step, logged like a command the user typed (capability `plugin-api`, Requirement "Threading rules", scenario "Posted command").

`postmut::demo [-layer <layer>]` (default `metal1`) shows both:
- the handler submits a task with `hf::Host::submit`;
- on the worker, `worker.run("paint <layer>")` answers `hf::Status::wrong_thread` (-6), then `worker.post("paint <layer>")` answers `hf::Status::ok` (0);
- the handler waits for the task and returns `-6 0`; the paint runs right after the command, inside the box.

The manifest declares `layout.write`, which the posted `paint` needs when it runs.

```sh
cmake -S . -B build -DCMAKE_PREFIX_PATH=<sdk prefix> && cmake --build build && ctest --test-dir build
hefesto-cli --developer-mode --plugin-path build/plugins --yes-permissions layout.write \
  -c "tech load <a technology with metal1>; box values 0 0 10 10; puts [postmut::demo]"   # -6 0, then the paint
```
