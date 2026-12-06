# hello-c

The C11 sample plugin of the Hefesto plugin SDK (`org.hefesto.samples.hello-c`, prefix `hello`). Licence: Apache-2.0.

It shows the C ABI of `hefesto/plugin.h` without the wrapper:
- the one exported symbol `hf_plugin_entry` (`HF_PLUGIN_ENTRY`, renamed `hf_plugin_entry_hello` when the sample is compiled into a host as a built-in);
- a command registered in `init`: `hello::greet -name <string>` returns `hi <name>`;
- result memory owned by the plugin and freed in its `release` callback;
- an info diagnostic `HELLO-GREET-001`.

Build it with the SDK and run it:

```sh
cmake -S . -B build -DCMAKE_PREFIX_PATH=<sdk prefix> && cmake --build build && ctest --test-dir build
hefesto-cli --developer-mode --plugin-path build/plugins -c "puts [hello::greet -name ada]"   # hi ada
```

`ctest` runs `plugin_sample_hello_c_check_exports`, which checks that `hf_plugin_entry` is the only exported symbol.
