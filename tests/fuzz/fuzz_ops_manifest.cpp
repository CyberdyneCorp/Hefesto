// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// libFuzzer target for update manifests (capability
// hefesto-product-operations "Update manifest and verification",
// "Operations input limits"; openspec/changes/m13-operations design D20).
// The input is `<signature line>\n<manifest bytes>`. Fuzz builds have no
// Ed25519 service, so the key ring's verifier accepts a signature whose
// first byte is even: both the refusal and the parse paths are reached.
// An accepted manifest is evaluated, recorded in an update state and its
// state text read back unchanged.

#include <array>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <span>
#include <string>
#include <vector>

#include "fuzz_common.hpp"
#include "hefesto/ops/update/manifest.hpp"
#include "hefesto/ops/update/policy.hpp"

namespace {

namespace ops = hefesto::ops;
namespace update = hefesto::ops::update;

bool even_first_byte(std::span<const std::uint8_t, 32> /*key*/, std::span<const std::uint8_t> /*message*/,
                     std::span<const std::uint8_t, 64> signature) noexcept {
  return (signature[0] & 1U) == 0;
}

std::array<std::uint8_t, 32> zero_digest(std::span<const std::uint8_t> /*data*/) noexcept {
  return {};
}

void check_accepted(const update::Manifest& manifest) {
  update::InstalledState installed;
  installed.version = "0.0.1";
  installed.arch = "arm64";
  installed.os_version = "14.5";
  (void)update::evaluate(manifest, installed);
  update::UpdateState state;
  update::accept(state, manifest);
  const std::string text = update::update_state_text(state);
  std::vector<hefesto::diag::Diagnostic> warnings;
  if (update::update_state_text(update::read_update_state(text, warnings)) != text || !warnings.empty()) {
    std::abort();
  }
}

}  // namespace

extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t* data, std::size_t size) {
  const std::string_view text = hefesto::fuzz::as_text(data, size);
  const auto newline = text.find('\n');
  const std::string_view line = newline == std::string_view::npos ? text : text.substr(0, newline + 1);
  const std::string_view body = newline == std::string_view::npos ? std::string_view{} : text.substr(newline + 1);
  static const update::KeyRing ring{{update::PublicKey{"hefesto-test-ed25519", {}, true}},
                                    ops::CryptoPort{&even_first_byte, &zero_digest}};
  const auto manifest = update::verify_and_read(std::as_bytes(std::span{body.data(), body.size()}), line, ring);
  if (manifest.ok()) {
    check_accepted(manifest.value());
  }
  if (const auto direct = update::parse_manifest(body); direct.ok()) {
    check_accepted(direct.value());
  }
  return 0;
}
