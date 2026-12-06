// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Scripted doubles of the ops ports (hefesto/ops/ports.hpp; openspec/
// changes/m13-operations design D4). Header-only, for every ops test
// executable. None of them opens a socket: the uploader and downloader
// record requests and answer from a script.
//
// The fake crypto service is NOT Ed25519 or SHA-256: it is a keyed FNV-1a
// digest that lets the manifest, policy and artifact logic be tested in
// builds without src/platform_crypto. Tests of real signatures use
// hefesto/platform/signature.hpp behind HEFESTO_OPS_HAVE_PLATFORM_CRYPTO.
//
// Owner: SCAFFOLD.

#pragma once

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <optional>
#include <span>
#include <string>
#include <utility>
#include <vector>

#include "hefesto/ops/ports.hpp"

namespace hefesto::ops::test {

// --- fake crypto -------------------------------------------------------

inline std::uint64_t fnv1a(std::uint64_t hash, std::span<const std::uint8_t> bytes) noexcept {
  for (const std::uint8_t b : bytes) {
    hash ^= b;
    hash *= 0x100000001b3ULL;
  }
  return hash;
}

/// 32 bytes from four seeded FNV-1a passes over `a` then `b`.
inline std::array<std::uint8_t, 32> fake_digest(std::span<const std::uint8_t> a,
                                                std::span<const std::uint8_t> b = {}) noexcept {
  std::array<std::uint8_t, 32> out{};
  for (std::size_t lane = 0; lane < 4; ++lane) {
    std::uint64_t h = 0xcbf29ce484222325ULL ^ (lane * 0x9E3779B97F4A7C15ULL);
    h = fnv1a(fnv1a(h, a), b);
    for (std::size_t i = 0; i < 8; ++i) {
      out[lane * 8 + i] = static_cast<std::uint8_t>(h >> (8 * i));
    }
  }
  return out;
}

inline std::array<std::uint8_t, 32> fake_sha256(std::span<const std::uint8_t> data) noexcept {
  return fake_digest(data);
}

inline std::array<std::uint8_t, 64> fake_sign(std::span<const std::uint8_t, 32> key,
                                              std::span<const std::uint8_t> message) noexcept {
  std::array<std::uint8_t, 64> sig{};
  const auto first = fake_digest(key, message);
  const auto second = fake_digest(message, key);
  std::copy(first.begin(), first.end(), sig.begin());
  std::copy(second.begin(), second.end(), sig.begin() + 32);
  return sig;
}

inline bool fake_verify(std::span<const std::uint8_t, 32> key, std::span<const std::uint8_t> message,
                        std::span<const std::uint8_t, 64> signature) noexcept {
  const auto expected = fake_sign(key, message);
  return std::equal(expected.begin(), expected.end(), signature.begin());
}

inline CryptoPort fake_crypto() noexcept {
  return CryptoPort{&fake_verify, &fake_sha256};
}

/// Standard base64 with padding (RFC 4648 section 4).
inline std::string base64(std::span<const std::uint8_t> bytes) {
  static constexpr char kAlphabet[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
  std::string out;
  for (std::size_t i = 0; i < bytes.size(); i += 3) {
    const std::uint32_t b0 = bytes[i];
    const std::uint32_t b1 = i + 1 < bytes.size() ? bytes[i + 1] : 0U;
    const std::uint32_t b2 = i + 2 < bytes.size() ? bytes[i + 2] : 0U;
    const std::uint32_t triple = (b0 << 16U) | (b1 << 8U) | b2;
    out += kAlphabet[(triple >> 18U) & 63U];
    out += kAlphabet[(triple >> 12U) & 63U];
    out += i + 1 < bytes.size() ? kAlphabet[(triple >> 6U) & 63U] : '=';
    out += i + 2 < bytes.size() ? kAlphabet[triple & 63U] : '=';
  }
  return out;
}

/// The signature line `<key id> <base64>` of `text` under the fake crypto
/// service, for the public key `key`.
inline std::string fake_signature_line(std::string_view key_id, std::span<const std::uint8_t, 32> key,
                                       std::string_view text) {
  const std::span<const std::uint8_t> message{reinterpret_cast<const std::uint8_t*>(text.data()), text.size()};
  const auto signature = fake_sign(key, message);
  return std::string{key_id} + " " + base64(signature) + "\n";
}

// --- scripted ports ----------------------------------------------------

class ScriptedUploader final : public Uploader {
 public:
  struct Request {
    Endpoint endpoint;
    std::string content_type;
    std::vector<std::byte> body;
  };

  void push_status(int status) { statuses_.push_back(status); }

  diag::Outcome<int> post(const Endpoint& endpoint, std::string_view content_type, std::span<const std::byte> body,
                          const CancelToken& /*cancel*/) override {
    requests.push_back({endpoint, std::string{content_type}, {body.begin(), body.end()}});
    if (statuses_.empty()) {
      return 200;
    }
    const int status = statuses_.front();
    statuses_.pop_front();
    return status;
  }

  std::vector<Request> requests;

 private:
  std::deque<int> statuses_;
};

class ScriptedDownloader final : public Downloader {
 public:
  void push_body(std::vector<std::byte> body) { bodies_.push_back(std::move(body)); }

  diag::Outcome<std::vector<std::byte>> fetch(const Endpoint& endpoint, std::uint64_t max_bytes,
                                              const CancelToken& /*cancel*/) override {
    requested.push_back(endpoint);
    std::vector<std::byte> body = bodies_.empty() ? std::vector<std::byte>{} : std::move(bodies_.front());
    if (!bodies_.empty()) {
      bodies_.pop_front();
    }
    if (body.size() > max_bytes) {
      body.resize(static_cast<std::size_t>(max_bytes));
    }
    return body;
  }

  std::vector<Endpoint> requested;

 private:
  std::deque<std::vector<std::byte>> bodies_;
};

class ScriptedSystemProbe final : public SystemProbe {
 public:
  std::string os = "macOS";
  std::string version = "14.5";
  std::string architecture = "arm64";
  std::optional<std::string> glibc;
  std::uint64_t memory = 16ULL << 30U;
  std::optional<std::uint32_t> vulkan;

  std::string os_name() const override { return os; }
  std::string os_version() const override { return version; }
  std::string arch() const override { return architecture; }
  std::optional<std::string> glibc_version() const override { return glibc; }
  std::uint64_t physical_memory() const override { return memory; }
  std::optional<std::uint32_t> vulkan_api_version() const override { return vulkan; }
};

class ScriptedBundleInstaller final : public BundleInstaller {
 public:
  diag::Status stage(const platform::Path& artifact, const update::InstallPlan& /*plan*/) override {
    staged.push_back(artifact);
    return diag::Done{};
  }
  diag::Status verify_code_signature(const platform::Path& /*bundle*/, std::string_view /*team_id*/) override {
    return diag::Done{};
  }
  diag::Status schedule_swap_on_quit() override {
    swap_scheduled = true;
    return diag::Done{};
  }

  std::vector<platform::Path> staged;
  bool swap_scheduled = false;
};

class ScriptedCrashSink final : public CrashSink {
 public:
  void install(ProcessKind kind, const CrashConfig& config) override {
    installed_kind = kind;
    installed_config = config;
  }
  void set_gpu(std::string_view device, std::string_view driver) override {
    gpu = {std::string{device}, std::string{driver}};
  }
  void note_code(std::uint32_t code_index, diag::Severity severity) noexcept override {
    codes.emplace_back(code_index, severity);
  }

  std::optional<ProcessKind> installed_kind;
  CrashConfig installed_config;
  std::pair<std::string, std::string> gpu;
  std::vector<std::pair<std::uint32_t, diag::Severity>> codes;
};

}  // namespace hefesto::ops::test
