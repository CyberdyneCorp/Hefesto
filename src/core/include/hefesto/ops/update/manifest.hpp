// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The update manifest, its signature line and the key ring (capability
// hefesto-product-operations "Update manifest and verification",
// "Operations input limits"; openspec/changes/m13-operations design D9,
// Q-TAPEOUT-136, -137, -153).
//
// `<feed>/channels/<channel>.json` (format hefesto-update/1):
//   {"format":"hefesto-update/1","channel":"stable","version":"1.2.0",
//    "published":"2026-12-01T00:00:00Z","minimum_os":{"macos":"14.0","linux":"2.31"},
//    "notes_url":"https://...","key_id":"...",
//    "artifacts":[{"platform":"macos","arch":"arm64","kind":"macos-zip",
//                  "url":"https://...","size":123,"sha256":"<64 hex>"}]}
// `<channel>.json.sig`: one line `<key id> <base64 Ed25519 signature of the
// exact manifest bytes>`.
//
// verify_and_read checks, in this order and in both magic-compat modes:
// the 64 KiB size cap, the signature line (512 bytes), the key id, the
// Ed25519 signature over the raw bytes, and only then parses the JSON with
// the depth (8) and artifact (32) limits and the schema.
//
// Owner: UPDATE.

#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <map>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "hefesto/diag/outcome.hpp"
#include "hefesto/ops/ports.hpp"

namespace hefesto::ops::update {

/// Limits of Q-TAPEOUT-153.
struct Limits {
  std::size_t max_manifest_bytes = 64 * 1024;
  std::size_t max_depth = 8;
  std::size_t max_artifacts = 32;
  std::size_t max_signature_bytes = 512;
};

enum class Platform : std::uint8_t { macos, linux_os };
enum class PackageKind : std::uint8_t { macos_zip, appimage, deb };

[[nodiscard]] std::string_view platform_name(Platform platform) noexcept;  // macos, linux
[[nodiscard]] std::string_view kind_name(PackageKind kind) noexcept;       // macos-zip, appimage, deb

using Sha256Digest = std::array<std::uint8_t, 32>;

struct Artifact {
  Platform platform = Platform::macos;
  std::string arch;
  PackageKind kind = PackageKind::macos_zip;
  std::string url;
  std::uint64_t size = 0;
  Sha256Digest sha256{};

  friend bool operator==(const Artifact&, const Artifact&) = default;
};

struct Manifest {
  std::string channel;
  std::string version;
  std::string published;  // YYYY-MM-DDTHH:MM:SSZ
  std::map<std::string, std::string, std::less<>> minimum_os;
  std::string notes_url;
  std::string key_id;
  std::vector<Artifact> artifacts;
};

/// One public key of the ring.
struct PublicKey {
  std::string id;
  std::array<std::uint8_t, 32> key{};
  bool test_only = false;
};

/// The release public keys built into the app, plus the TEST ONLY key in
/// builds configured with HEFESTO_OPS_TEST_KEYS=ON, and the crypto service
/// that verifies with them.
class KeyRing {
 public:
  KeyRing(std::vector<PublicKey> keys, CryptoPort crypto);

  [[nodiscard]] const PublicKey* find(std::string_view id) const noexcept;
  [[nodiscard]] std::span<const PublicKey> keys() const noexcept { return keys_; }
  [[nodiscard]] const CryptoPort& crypto() const noexcept { return crypto_; }

 private:
  std::vector<PublicKey> keys_;
  CryptoPort crypto_;
};

/// True in builds configured with HEFESTO_OPS_TEST_KEYS=ON.
[[nodiscard]] bool test_keys_enabled() noexcept;

/// Reads a key file (`{"format":"hefesto-keys/1","keys":[{"id":...,"ed25519":"<64 hex>"}]}`,
/// at most four keys): assets/ops/release-keys.json.
[[nodiscard]] diag::Outcome<std::vector<PublicKey>> read_key_file(std::string_view json);

/// The embedded release keys (assets/ops/release-keys.json at configure
/// time), the test key when test_keys_enabled(), and ops::crypto_port().
[[nodiscard]] KeyRing builtin_key_ring();

/// The detached signature line.
struct SignatureLine {
  std::string key_id;
  std::array<std::uint8_t, 64> signature{};
};

/// Parses `<key id> <base64>` with an optional final newline
/// (OPS-UPDATE-002).
[[nodiscard]] diag::Outcome<SignatureLine> parse_signature_line(std::string_view text, const Limits& limits = {});

/// Verifies `manifest` against `signature_line` with `keys` and then reads
/// it (see the file comment).
[[nodiscard]] diag::Outcome<Manifest> verify_and_read(std::span<const std::byte> manifest,
                                                      std::string_view signature_line, const KeyRing& keys,
                                                      const Limits& limits = {});

/// The JSON and schema half of verify_and_read. Call it only on verified
/// bytes (tests and the fuzz target reach it directly).
[[nodiscard]] diag::Outcome<Manifest> parse_manifest(std::string_view text, const Limits& limits = {});

}  // namespace hefesto::ops::update
