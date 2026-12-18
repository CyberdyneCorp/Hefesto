# Writing a Hefesto plugin

This page explains how to build a native plugin with the plugin SDK, run it in `hefesto-cli`, and test it. The contract is in the specs: `openspec/specs/plugin-api` (what a plugin can do and the C ABI), `plugin-sdk` (headers, samples, harness), `plugin-packaging-and-distribution` (manifest, packages) and `plugin-security-and-platforms` (permissions, trust). The plan and its decisions are in `openspec/changes/m13-plugins/` and `docs/decisions/m13-plugins-decision-table.md`.

> **Round 1 status (Desktop 1.0 is not out yet).** The API is **provisional** (Q-PLUGIN-9): `hefesto/plugin.h` is version 1.0 with `HF_API_PROVISIONAL 1`, and a plugin loads only into a Hefesto built from the same header. The header carries a build id (`HF_API_BUILD_ID`) and Hefesto refuses a plugin built from another one with `PLUGIN-LOAD-001`. Rebuild your plugin whenever you update Hefesto. Signed packages, `hefesto-plugin`, the test harness, script plugins, panels and the Plugin Manager come in later rounds. Until then a plugin runs only from a development root in developer mode.

## The pieces

| Item | Where | What it is |
|---|---|---|
| `hefesto/plugin.h` | `src/sdk/include/` | The C ABI. C11 and C++20. Only fixed-width types, plain structs that start with `struct_size`, and function tables. |
| `hefesto/plugin.hpp` | `src/sdk/include/` | A header-only C++20 wrapper: `hf::Plugin`, `hf::CommandBuilder`, `hf::Result<T>`, RAII handles, and `HF_PLUGIN(Class)`. No RTTI is needed, and it works with exceptions off. No `hf::` symbol is ever exported. |
| `HefestoPluginSDKConfig.cmake` | `src/sdk/cmake/` | `find_package(HefestoPluginSDK 1.0 REQUIRED)` gives the target `Hefesto::PluginSDK` and the function `hefesto_add_plugin`. |
| `hefesto-plugin.pc` | `src/sdk/pkgconfig/` | pkg-config, for builds without CMake. |
| Samples | `plugins/samples/` | `hello-c` (C11), `hello-cpp` (the wrapper) and `rect-csv-io` (an importer and exporter). All are Apache-2.0. |
| Test fixtures | `tests/unit/plugin/fixtures/` | Small plugins the Hefesto tests use, such as `viafix`, a throwing plugin, and a plugin with a foreign build id. Their target names are in that folder's `CMakeLists.txt`. |

The SDK has no GPL code. Its headers, samples and fixtures are Apache-2.0. Your plugin may use any licence, and the catalog shows its SPDX expression (Q-PLUGIN-5).

## Getting the SDK

From a Hefesto build:

```sh
cmake --install build/macos-debug --component PluginSDK --prefix ~/hefesto-sdk
```

This installs `include/hefesto/` (`plugin.h`, `plugin.hpp`, `plugin_build_id.h`), `cmake/`, `lib/pkgconfig/hefesto-plugin.pc`, `samples/` and `LICENSE`. A plain `cmake --install` leaves the component out. The CTest `plugin.sdk.out_of_tree` (PLUGIN-SDK-01) does exactly this and then builds `hello-cpp` from the prefix alone.

## A plugin in C++

```cpp
#include <hefesto/plugin.hpp>

namespace {
class Hello final : public hf::Plugin {
 public:
  Hello() : hf::Plugin("hellocpp") {}  // the manifest's prefix
  hf::Result<void> init(hf::Host& host) override {
    return add(host, hf::CommandBuilder("greet").arg_string("name").handler(
                         [](hf::Host&, const hf::Call& call) -> hf::Result<hf::Value> {
                           return hf::Value("hi " + std::string(call.string("name")));
                         }));
  }
};
}  // namespace

HF_PLUGIN(Hello)
```

- **Registration only in `init`.** Registrations made outside `init` fail with `HF_E_STATE`. Kinds the manifest does not declare in `provides` fail with `HF_E_UNDECLARED`.
- **Arguments are named.** Arguments are written `-name value` (Q-PLUGIN-12). The host checks every argument against the schema before your handler runs, and `call.integer/real/boolean/string("name")` read them. An argument without a default is required.
- **Mutating commands.** Use `.mutates()` for a command that edits the layout. It runs as one undo group, and the host rolls the group back if the handler fails. Edit the layout only through `host.run("paint m1")`. A plugin never gets a pointer into the database.
- **Errors.** Return `hf::Result<T>::error(status, "<PREFIX>-<WORD>-<nnn>", text)`. A code without your prefix is rewritten to `PLUGIN-DIAG-001` (Q-PLUGIN-17). An exception that escapes a handler becomes `HF_E_INTERNAL` plus the diagnostic `<PREFIX>-EXCEPTION-001` with `what()` as its text.
- **Built-ins.** Keep the plugin class in an anonymous namespace. When a plugin is compiled into a host as a built-in (`-DHF_BUILTIN_PREFIX=<prefix>`, Q-PLUGIN-26), two plugins whose classes have the same name would otherwise clash.

In C, follow `plugins/samples/hello-c/hello.c`. Define the entry point as `HF_EXTERN_C HF_EXPORT hf_status HF_PLUGIN_ENTRY(const hf_host_api*, hf_plugin_api*)`, fill `hf_plugin_api` (including `build_id = HF_API_BUILD_ID`), and free in your `release` callback any result memory you hand to the host.

## Building

```cmake
cmake_minimum_required(VERSION 3.21)
project(hello LANGUAGES CXX)
find_package(HefestoPluginSDK 1.0 REQUIRED)
enable_testing()
hefesto_add_plugin(hello OUTPUT_NAME hellocpp MANIFEST plugin.json SOURCES hello.cpp)
```

`hefesto_add_plugin` builds a `MODULE` library with hidden visibility. An export list (macOS) or a version script (Linux) makes it export **only** `hf_plugin_entry`. The function stages the library in installed form, as `<build>/plugins/<id>/<version>/plugin.json` plus `bin/<platform>/lib<name>.so|.dylib`. It also adds the CTest `<target>_check_exports`, which fails if `nm` shows any other exported symbol. The manifest's `entry.<platform>` must name that library; a mismatch stops the configure step.

The manifest (`plugin.json`) follows `plugin-packaging-and-distribution`, "Manifest format". The samples' manifests are complete examples. Platforms are `linux-x86_64`, `linux-aarch64` and `macos-arm64`.

Inside the Hefesto build, the samples build when `HEFESTO_BUILD_PLUGIN_SAMPLES` is ON (the default except for `Release` builds). They use the same package through the build-tree config in `<build>/sdk/cmake`. Their staging root is `<build>/plugins/samples`. The fixtures are staged one root per fixture under `<build>/plugins/fixtures/<name>`.

## Running a plugin in `hefesto-cli`

In round 1, a plugin outside the built-in table loads only from an extra root, in developer mode. Its grants must be given explicitly (Q-PLUGIN-19):

```sh
hefesto-cli --developer-mode --plugin-path build/plugins/samples \
            --plugin org.hefesto.samples.hello-c -c "puts [hello::greet -name ada]"
```

| Flag | Effect |
|---|---|
| `--plugin-path <dir>` | Adds an extra plugin root (repeatable). Plugins are never read from environment variables or from project folders. |
| `--developer-mode` | Required for plugins from extra roots (unsigned in round 1). |
| `--yes-permissions <list>` | Grants exactly the listed permissions, comma-separated. If the plugin declares a permission the list leaves out, the load fails with `PLUGIN-SEC-004`. |
| `--plugin <id>[@<range>]` | Restricts the enabled set (repeatable). |
| `--no-plugins` | Loads no plugin. |
| `--safe-mode` | Loads no third-party plugin. |

Inside a session, `plugin list [-json]`, `plugin info <id>`, `plugin enable <id>` and `plugin disable <id>` manage loaded plugins (Q-PLUGIN-22). A script plugin, a PDK script or a project script cannot run them.

## Testing

- **Unit level.** `tests/sdk/fake_host.hpp` is an in-process stand-in for the host table, which the SDK tests use to call a plugin's commands, importers and exporters without a loader. Link your plugin as a built-in (`-DHF_BUILTIN_PREFIX=<prefix>`) and call `hf_plugin_entry_<prefix>`. `tests/sdk/wrapper_test.cpp` and `rect_csv_test.cpp` are examples.
- **Exports.** Every `hefesto_add_plugin` target has `<target>_check_exports`.
- **Headers.** `plugin.sdk.header_matrix.<compiler>` compiles `plugin.h` as C11 and C++20, and `plugin.hpp` with exceptions on, with exceptions off and without RTTI, at `-Wall -Wextra -pedantic -Werror`, with every compiler found on the machine.
- **Golden cases.** The PLUGIN cases are in `tests/golden/PLUGIN/`, written by `tools/golden/authoring/plugin_cases.py`. Six of them (PLUGIN-CMD-01/-02, -IO-01, -DB-02, -CLI-01, -ARG-01) compare the `.mag` a plugin produces with Magic running the same built-in commands, captured in CI only. To replay them locally, run `python3 tools/golden/authoring/plugin_cases.py --stage build/<preset>/plugins/fixtures/viafix` (and the samples root for IO-01) so the plugins sit in each case's `input/plugins/`.
- **Fuzzing.** An importer is a file reader. Bound every allocation and refuse malformed input with your own diagnostic codes. `tests/fuzz/fuzz_plugin_rect_csv.cpp` shows how to fuzz an importer in process.
- **Test harness.** `hefesto-plugin-test` runs your plugin in a real headless session. Point `--plugin` at the installed-form folder `hefesto_add_plugin` stages (`<staging>/<id>/<version>`), add `--plugin-path` for roots holding its dependencies and `--tech` for the technology fixture, and give it Tcl test files or folders. Each file runs in a fresh copy of its own folder, so put fixtures and golden files next to it. Assertions: `expect_ok {script}`, `expect_error <code> {script}`, `expect_result <value> {script}`, `expect_layout_equal <cell> <golden.mag>` and `expect_diagnostics <golden.jsonl>`, whose lines name only the members you care about (for example `{"code":"EXAMPLE-CSV-004"}`). `--junit out.xml` writes JUnit XML; `--fuzz-importer <format-id> --seconds 600 --corpus <dir>` fuzzes an importer through `import`; `--sanitize` needs a sanitizer build (`-DHEFESTO_SANITIZERS=address,undefined`). `tests/sdk/harness/` has examples, including one that fails on purpose.

## Samples

| Sample | Prefix | Shows |
|---|---|---|
| `hello-c` | `hello` | The C ABI by hand: entry point, one command, result ownership, a diagnostic |
| `hello-cpp` | `hellocpp` | The same with `plugin.hpp` |
| `rect-csv-io` | `example` | Format `example.rect-csv`: an importer that paints through `run_command` and a bounded reader (500 000 rows, 4 KiB lines; codes `EXAMPLE-CSV-001`..`-007`), and an exporter over snapshot paint batches |

Use them with `import -format example.rect-csv <file>` and `export -format example.rect-csv [-cell <name>] <file>`. The export writes to `<file>.hf-tmp` and renames it into place only on success (Q-PLUGIN-14).
