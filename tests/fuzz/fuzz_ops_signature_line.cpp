// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// libFuzzer target for update signature lines (capability
// hefesto-product-operations "Update manifest and verification",
// "Operations input limits"; openspec/changes/m13-operations design D20).
// An accepted line is written back as `<key id> <base64>\n`; that text must
// parse to the same key id and signature.

#include <array>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <string>

#include "fuzz_common.hpp"
#include "hefesto/ops/update/manifest.hpp"

namespace {

std::string base64(const std::array<std::uint8_t, 64>& bytes) {
  static constexpr char kAlphabet[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
  std::string out;
  for (std::size_t i = 0; i < bytes.size(); i += 3) {
    const std::uint32_t b1 = i + 1 < bytes.size() ? bytes[i + 1] : 0U;
    const std::uint32_t b2 = i + 2 < bytes.size() ? bytes[i + 2] : 0U;
    const std::uint32_t triple = (static_cast<std::uint32_t>(bytes[i]) << 16U) | (b1 << 8U) | b2;
    out += kAlphabet[(triple >> 18U) & 63U];
    out += kAlphabet[(triple >> 12U) & 63U];
    out += i + 1 < bytes.size() ? kAlphabet[(triple >> 6U) & 63U] : '=';
    out += i + 2 < bytes.size() ? kAlphabet[triple & 63U] : '=';
  }
  return out;
}

}  // namespace

extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t* data, std::size_t size) {
  namespace update = hefesto::ops::update;
  const auto line = update::parse_signature_line(hefesto::fuzz::as_text(data, size));
  if (!line.ok()) {
    return 0;
  }
  const std::string text = line.value().key_id + " " + base64(line.value().signature) + "\n";
  const auto again = update::parse_signature_line(text);
  if (!again.ok() || again.value().key_id != line.value().key_id ||
      again.value().signature != line.value().signature) {
    std::abort();
  }
  return 0;
}
