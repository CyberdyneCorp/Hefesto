// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Manifest verification and reading (design D9; Q-TAPEOUT-136, -137, -153).
// The signature is checked over the raw bytes before any JSON is parsed;
// the parse that follows is bounded by the size cap (64 KiB), a depth scan
// (8) and the artifact count (32). Every limit applies in both
// magic-compat modes.
//
// Owner: UPDATE.

#include "hefesto/ops/update/manifest.hpp"

#include <algorithm>
#include <array>
#include <optional>
#include <set>
#include <string>
#include <utility>

#include <nlohmann/json.hpp>

#include "hefesto/ops/net/endpoints.hpp"
#include "hefesto/ops/update/codes.hpp"
#include "hefesto/ops/update/semver.hpp"

namespace hefesto::ops::update {

namespace {

#include "hefesto_ops_keys.inc"

using Json = nlohmann::json;
using Error = std::optional<std::string>;

constexpr std::size_t kMaxKeys = 4;
constexpr std::size_t kMaxKeyId = 64;

bool is_key_id(std::string_view id) noexcept {
  return !id.empty() && id.size() <= kMaxKeyId && std::all_of(id.begin(), id.end(), [](char c) {
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '.' || c == '_' ||
           c == '-';
  });
}

int hex_value(char c) noexcept {
  if (c >= '0' && c <= '9') {
    return c - '0';
  }
  return c >= 'a' && c <= 'f' ? c - 'a' + 10 : -1;
}

/// Lower-case hexadecimal of exactly N bytes.
template <std::size_t N>
std::optional<std::array<std::uint8_t, N>> from_hex(std::string_view text) {
  if (text.size() != 2 * N) {
    return std::nullopt;
  }
  std::array<std::uint8_t, N> out{};
  for (std::size_t i = 0; i < N; ++i) {
    const int hi = hex_value(text[2 * i]);
    const int lo = hex_value(text[2 * i + 1]);
    if (hi < 0 || lo < 0) {
      return std::nullopt;
    }
    out[i] = static_cast<std::uint8_t>(hi * 16 + lo);
  }
  return out;
}

int base64_value(char c) noexcept {
  if (c >= 'A' && c <= 'Z') {
    return c - 'A';
  }
  if (c >= 'a' && c <= 'z') {
    return c - 'a' + 26;
  }
  if (c >= '0' && c <= '9') {
    return c - '0' + 52;
  }
  if (c == '+') {
    return 62;
  }
  return c == '/' ? 63 : -1;
}

/// Strict standard base64 (RFC 4648 section 4) of a 64-byte signature:
/// 88 characters, the last two `==`.
std::optional<std::array<std::uint8_t, 64>> signature_from_base64(std::string_view text) {
  if (text.size() != 88 || !text.ends_with("==")) {
    return std::nullopt;
  }
  std::array<std::uint8_t, 64> out{};
  std::uint32_t bits = 0;
  int count = 0;
  std::size_t written = 0;
  for (const char c : text.substr(0, 86)) {
    const int v = base64_value(c);
    if (v < 0) {
      return std::nullopt;
    }
    bits = (bits << 6U) | static_cast<std::uint32_t>(v);
    count += 6;
    if (count >= 8) {
      count -= 8;
      out[written++] = static_cast<std::uint8_t>((bits >> static_cast<unsigned>(count)) & 0xFFU);
    }
  }
  // The four unused bits of the last character must be zero (canonical form).
  if (written != 64 || (bits & ((1U << static_cast<unsigned>(count)) - 1U)) != 0) {
    return std::nullopt;
  }
  return out;
}

/// The deepest nesting of arrays and objects, strings skipped.
std::size_t nesting_depth(std::string_view text) noexcept {
  std::size_t depth = 0;
  std::size_t deepest = 0;
  bool in_string = false;
  bool escaped = false;
  for (const char c : text) {
    if (in_string) {
      escaped = !escaped && c == '\\';
      in_string = escaped || c != '"';
      continue;
    }
    if (c == '"') {
      in_string = true;
    } else if (c == '{' || c == '[') {
      deepest = std::max(deepest, ++depth);
    } else if ((c == '}' || c == ']') && depth > 0) {
      --depth;
    }
  }
  return deepest;
}

bool exact_keys(const Json& object, std::initializer_list<std::string_view> keys) {
  if (!object.is_object() || object.size() != keys.size()) {
    return false;
  }
  return std::all_of(keys.begin(), keys.end(), [&](std::string_view k) { return object.contains(k); });
}

std::optional<std::string> string_of(const Json& object, std::string_view key) {
  const auto it = object.find(key);
  if (it == object.end() || !it->is_string()) {
    return std::nullopt;
  }
  return it->get<std::string>();
}

bool is_published(std::string_view t) {
  constexpr std::string_view kShape = "dddd-dd-ddTdd:dd:ddZ";
  if (t.size() != kShape.size()) {
    return false;
  }
  for (std::size_t i = 0; i < t.size(); ++i) {
    const bool ok = kShape[i] == 'd' ? (t[i] >= '0' && t[i] <= '9') : t[i] == kShape[i];
    if (!ok) {
      return false;
    }
  }
  return true;
}

bool is_url(std::string_view url) {
  return !url.empty() && net::validate_endpoint(url).ok();
}

std::optional<Platform> parse_platform(std::string_view s) {
  if (s == "macos") {
    return Platform::macos;
  }
  if (s == "linux") {
    return Platform::linux_os;
  }
  return std::nullopt;
}

std::optional<PackageKind> parse_kind(std::string_view s) {
  if (s == "macos-zip") {
    return PackageKind::macos_zip;
  }
  if (s == "appimage") {
    return PackageKind::appimage;
  }
  if (s == "deb") {
    return PackageKind::deb;
  }
  return std::nullopt;
}

Error read_artifact(const Json& a, Artifact& out) {
  if (!exact_keys(a, {"platform", "arch", "kind", "url", "size", "sha256"})) {
    return "an artifact needs exactly platform, arch, kind, url, size and sha256";
  }
  const auto platform = parse_platform(string_of(a, "platform").value_or(""));
  const auto kind = parse_kind(string_of(a, "kind").value_or(""));
  const std::string arch = string_of(a, "arch").value_or("");
  if (!platform || !kind || (arch != "arm64" && arch != "x86_64" && arch != "aarch64")) {
    return "an artifact has an unknown platform, arch or kind";
  }
  const std::string url = string_of(a, "url").value_or("");
  const auto digest = from_hex<32>(string_of(a, "sha256").value_or(""));
  const Json& size = a["size"];
  if (!is_url(url) || !digest || !size.is_number_unsigned() || size.get<std::uint64_t>() == 0) {
    return "an artifact needs an https url, a size above 0 and a 64-digit lower-case sha256";
  }
  out = Artifact{*platform, arch, *kind, url, size.get<std::uint64_t>(), *digest};
  return std::nullopt;
}

Error read_minimum_os(const Json& m, Manifest& out) {
  if (!m.is_object()) {
    return "minimum_os is not an object";
  }
  for (const auto& [platform, version] : m.items()) {
    if (!parse_platform(platform) || !version.is_string() ||
        !compare_dotted(version.get<std::string>(), "0").has_value()) {
      return "minimum_os needs dotted versions of macos or linux";
    }
    out.minimum_os.emplace(platform, version.get<std::string>());
  }
  return std::nullopt;
}

Error read_header(const Json& j, Manifest& out) {
  if (!exact_keys(j, {"format", "channel", "version", "published", "minimum_os", "notes_url", "key_id", "artifacts"})) {
    return "the manifest needs exactly format, channel, version, published, minimum_os, notes_url, key_id and artifacts";
  }
  if (string_of(j, "format") != std::optional<std::string>{"hefesto-update/1"}) {
    return "format is not hefesto-update/1";
  }
  out.channel = string_of(j, "channel").value_or("");
  out.version = string_of(j, "version").value_or("");
  out.published = string_of(j, "published").value_or("");
  out.notes_url = string_of(j, "notes_url").value_or("");
  out.key_id = string_of(j, "key_id").value_or("");
  if (out.channel != "stable" && out.channel != "beta") {
    return "channel is not stable or beta";
  }
  if (!parse_semver(out.version)) {
    return "version is not SemVer 2.0";
  }
  if (!is_published(out.published)) {
    return "published is not YYYY-MM-DDTHH:MM:SSZ";
  }
  if (!is_url(out.notes_url) || !is_key_id(out.key_id)) {
    return "notes_url is not an https URL or key_id is not a key id";
  }
  return read_minimum_os(j["minimum_os"], out);
}

diag::Diagnostic schema_error(const std::string& why) {
  return diag::make(codes::kSchema, "update manifest refused: " + why);
}

}  // namespace

std::string_view platform_name(Platform platform) noexcept {
  return platform == Platform::linux_os ? "linux" : "macos";
}

std::string_view kind_name(PackageKind kind) noexcept {
  switch (kind) {
    case PackageKind::appimage:
      return "appimage";
    case PackageKind::deb:
      return "deb";
    case PackageKind::macos_zip:
      break;
  }
  return "macos-zip";
}

KeyRing::KeyRing(std::vector<PublicKey> keys, CryptoPort crypto) : keys_(std::move(keys)), crypto_(crypto) {}

const PublicKey* KeyRing::find(std::string_view id) const noexcept {
  const auto it = std::find_if(keys_.begin(), keys_.end(), [&](const PublicKey& k) { return k.id == id; });
  return it == keys_.end() ? nullptr : &*it;
}

bool test_keys_enabled() noexcept {
  return kTestKeysEnabled;
}

diag::Outcome<std::vector<PublicKey>> read_key_file(std::string_view json) {
  const auto j = Json::parse(json, nullptr, false);
  if (!exact_keys(j, {"format", "keys"}) || string_of(j, "format") != std::optional<std::string>{"hefesto-keys/1"} ||
      !j["keys"].is_array() || j["keys"].size() > kMaxKeys) {
    return schema_error("a key file holds {\"format\":\"hefesto-keys/1\",\"keys\":[...]} with at most four keys");
  }
  std::vector<PublicKey> keys;
  for (const auto& k : j["keys"]) {
    const auto id = exact_keys(k, {"id", "ed25519"}) ? string_of(k, "id") : std::nullopt;
    const auto key = from_hex<32>(exact_keys(k, {"id", "ed25519"}) ? string_of(k, "ed25519").value_or("") : "");
    if (!id || !is_key_id(*id) || !key) {
      return schema_error("a key needs an id and a 64-digit lower-case ed25519 public key");
    }
    keys.push_back(PublicKey{*id, *key, false});
  }
  return keys;
}

KeyRing builtin_key_ring() {
  auto release = read_key_file(kReleaseKeysJson);
  std::vector<PublicKey> keys = release ? std::move(release).value() : std::vector<PublicKey>{};
  if (kTestKeysEnabled) {
    if (const auto key = from_hex<32>(kTestKeyHex)) {
      keys.push_back(PublicKey{std::string{kTestKeyId}, *key, true});
    }
  }
  return KeyRing{std::move(keys), crypto_port()};
}

diag::Outcome<SignatureLine> parse_signature_line(std::string_view text, const Limits& limits) {
  if (text.size() > limits.max_signature_bytes) {
    return diag::make(codes::kSignatureLine, "update signature file of " + std::to_string(text.size()) +
                                                 " bytes refused; the limit is 512 bytes");
  }
  if (text.ends_with('\n')) {
    text.remove_suffix(1);
  }
  const auto space = text.find(' ');
  const auto signature =
      space == std::string_view::npos ? std::nullopt : signature_from_base64(text.substr(space + 1));
  if (!signature || !is_key_id(text.substr(0, space))) {
    return diag::make(codes::kSignatureLine,
                      "update signature file refused: not one line `<key id> <base64 Ed25519 signature>`");
  }
  return SignatureLine{std::string{text.substr(0, space)}, *signature};
}

diag::Outcome<Manifest> parse_manifest(std::string_view text, const Limits& limits) {
  if (text.size() > limits.max_manifest_bytes) {
    return diag::make(codes::kManifestTooLarge, "update manifest of " + std::to_string(text.size()) +
                                                    " bytes refused; the limit is 64 KiB");
  }
  if (nesting_depth(text) > limits.max_depth) {
    return diag::make(codes::kManifestJson, "update manifest refused: JSON nesting deeper than the limit of 8");
  }
  const auto j = Json::parse(text, nullptr, false);
  if (j.is_discarded()) {
    return diag::make(codes::kManifestJson, "update manifest refused: not valid JSON");
  }
  Manifest out;
  if (auto why = read_header(j, out)) {
    return schema_error(*why);
  }
  const Json& artifacts = j["artifacts"];
  if (!artifacts.is_array()) {
    return schema_error("artifacts is not an array");
  }
  if (artifacts.size() > limits.max_artifacts) {
    return diag::make(codes::kTooManyArtifacts, "update manifest with " + std::to_string(artifacts.size()) +
                                                    " artifacts refused; the limit is 32");
  }
  for (const auto& a : artifacts) {
    Artifact artifact;
    if (auto why = read_artifact(a, artifact)) {
      return schema_error(*why);
    }
    out.artifacts.push_back(std::move(artifact));
  }
  return out;
}

diag::Outcome<Manifest> verify_and_read(std::span<const std::byte> manifest, std::string_view signature_line,
                                        const KeyRing& keys, const Limits& limits) {
  if (manifest.size() > limits.max_manifest_bytes) {
    return diag::make(codes::kManifestTooLarge, "update manifest of " + std::to_string(manifest.size()) +
                                                    " bytes refused; the limit is 64 KiB");
  }
  auto line = parse_signature_line(signature_line, limits);
  if (!line) {
    return line.error();
  }
  const PublicKey* key = keys.find(line.value().key_id);
  if (key == nullptr) {
    return diag::make(codes::kUnknownKey, "update signature key '" + line.value().key_id + "' is not in the key ring");
  }
  if (!keys.crypto().available()) {
    return diag::make(codes::kNoCrypto, "update manifest refused: no signature verification service in this build");
  }
  const std::span<const std::uint8_t> bytes{reinterpret_cast<const std::uint8_t*>(manifest.data()), manifest.size()};
  if (!keys.crypto().verify_ed25519(key->key, bytes, line.value().signature)) {
    return diag::make(codes::kBadSignature, "update manifest refused before parsing: the signature does not verify");
  }
  auto parsed =
      parse_manifest(std::string_view{reinterpret_cast<const char*>(manifest.data()), manifest.size()}, limits);
  if (parsed && parsed.value().key_id != line.value().key_id) {
    return schema_error("key_id differs from the signature's key id");
  }
  return parsed;
}

}  // namespace hefesto::ops::update
