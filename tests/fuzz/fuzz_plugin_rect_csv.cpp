// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// fuzz_plugin_rect_csv (openspec/changes/m13-plugins design D14, task 9.5): arbitrary bytes into the rect-csv-io
// sample's importer through an in-process host (tests/sdk/fake_host.hpp), with the sample statically linked as
// a built-in (hf_plugin_entry_example). Checks, beyond "no crash, no sanitizer report":
//   - a refused input names an EXAMPLE-CSV-nnn code and returns a non-OK status;
//   - an accepted input issued exactly two commands per rectangle, each a `box <int>i ...` or `paint <layer>`
//     line whose layer is a plain name, so no input can inject Tcl into the host;
//   - the incremental reader gives the same verdict for every chunking of the same bytes.

#define HF_BUILTIN_PREFIX example
#include "../../plugins/samples/rect-csv-io/src/rect_csv_io.cpp"  // NOLINT(bugprone-suspicious-include)

#include "../sdk/fake_host.hpp"

#include <cstdint>
#include <cstdlib>
#include <string_view>

namespace {

bool plain_command(const std::string& line) {
  if (line.rfind("paint ", 0) == 0) return rectcsv::valid_layer(std::string_view(line).substr(6));
  if (line.rfind("box ", 0) != 0) return false;
  for (char c : std::string_view(line).substr(4)) {
    if (!((c >= '0' && c <= '9') || c == '-' || c == 'i' || c == ' ')) return false;
  }
  return true;
}

std::uint64_t count_rows(std::string_view bytes, std::size_t chunk, bool& ok) {
  rectcsv::Reader reader([](const rectcsv::Row&) { return true; });
  for (std::size_t i = 0; i < bytes.size() && reader.ok(); i += chunk) reader.feed(bytes.substr(i, chunk));
  reader.finish();
  ok = reader.ok();
  return reader.rows();
}

}  // namespace

extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t* data, std::size_t size) {
  const std::string_view bytes(reinterpret_cast<const char*>(data), size);
  hefesto::sdk_test::FakeHost host;
  if (host.load(&hf_plugin_entry_example) != HF_OK) std::abort();
  const hf_status status = host.import("example.rect-csv", bytes);
  if (status != HF_OK) {
    if (host.diagnostics.empty()) std::abort();
    for (const auto& d : host.diagnostics) {
      if (d.code.rfind("EXAMPLE-CSV-", 0) != 0) std::abort();
    }
  } else if (!host.diagnostics.empty() || host.lines.size() % 2 != 0) {
    std::abort();
  }
  for (const std::string& line : host.lines) {
    if (!plain_command(line)) std::abort();
  }
  bool whole = false;
  bool split = false;
  const std::uint64_t rows = count_rows(bytes, bytes.empty() ? 1 : bytes.size(), whole);
  if (count_rows(bytes, 7, split) != rows || whole != split) std::abort();
  if (whole != (status == HF_OK) || (whole && host.lines.size() != rows * 2)) std::abort();
  return 0;
}
