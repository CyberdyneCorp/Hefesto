# hello-cpp

The C++20 sample plugin of the Hefesto plugin SDK (`org.hefesto.samples.hello-cpp`, prefix `hellocpp`). Licence: Apache-2.0.

It provides the same command as `hello-c`, `hellocpp::greet -name <string>`, which returns `hi <name>`, written with the header-only wrapper `hefesto/plugin.hpp`:
- `hf::Plugin` with `init`, and the schema built by `hf::CommandBuilder`;
- a handler that returns `hf::Result<hf::Value>`; the wrapper owns the result memory and releases it;
- `HF_PLUGIN(Hello)` for the entry point (`hf_plugin_entry`, or `hf_plugin_entry_hellocpp` as a built-in);
- no exception can leave the plugin: the wrapper turns one into `HF_E_INTERNAL` with the text as a diagnostic.

This is the sample that `tests/sdk/out_of_tree` builds from an installed SDK alone (PLUGIN-SDK-01):

```sh
cmake -S . -B build -DCMAKE_PREFIX_PATH=<sdk prefix> && cmake --build build && ctest --test-dir build
hefesto-cli --developer-mode --plugin-path build/plugins -c "puts [hellocpp::greet -name ada]"   # hi ada
```
