// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Update policy, artifact verification and install plans (capability
// hefesto-product-operations "Desktop update channels", "Update manifest
// and verification"; openspec/changes/m13-operations design D9,
// Q-TAPEOUT-138, -139):
// - evaluate refuses a version that is not newer than the installed one
//   (rollback) and a manifest published before the channel's last accepted
//   manifest (freeze; <app state>/ops/update-state.json);
// - nothing is downloaded before the user confirms; plan_install is a pure
//   plan that the platform carries out (round 2);
// - an artifact is accepted only when its size and SHA-256 equal the signed
//   values ("Tampered update").
// No update path reads or writes a project's PDK pin or its magic-compat /
// netgen-compat settings.
//
// Owner: UPDATE.

#pragma once

#include <cstdint>
#include <map>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "hefesto/diag/diagnostic.hpp"
#include "hefesto/diag/outcome.hpp"
#include "hefesto/ops/consent/consent.hpp"
#include "hefesto/ops/ports.hpp"
#include "hefesto/ops/update/manifest.hpp"

namespace hefesto::ops::update {

/// The installed app.
struct InstalledState {
  std::string version;
  Platform platform = Platform::macos;
  std::string arch;
  PackageKind kind = PackageKind::macos_zip;
  std::string os_version;  // macOS version; glibc version on Linux
  consent::Channel channel = consent::Channel::stable;
  std::optional<std::string> last_published;  // the channel's last accepted manifest
};

/// An update to show; downloading waits for the user.
struct Offer {
  std::string version;
  std::string published;
  std::string notes_url;
  Artifact artifact;
};

/// The offer of a verified manifest, or the reason there is none
/// (OPS-UPDATE-008, -009, -010, -015).
[[nodiscard]] diag::Outcome<Offer> evaluate(const Manifest& manifest, const InstalledState& installed);

/// <app state>/ops/update-state.json: the last accepted `published` per channel.
struct UpdateState {
  std::map<std::string, std::string, std::less<>> last_published;
};

[[nodiscard]] UpdateState read_update_state(std::optional<std::string_view> text,
                                            std::vector<diag::Diagnostic>& warnings);
[[nodiscard]] std::string update_state_text(const UpdateState& state);
/// Records a verified manifest of its channel when it is newer than the last.
void accept(UpdateState& state, const Manifest& manifest);

/// OPS-UPDATE-011 unless `bytes` has the artifact's signed size and SHA-256
/// (OPS-UPDATE-012 without a crypto service).
[[nodiscard]] diag::Status verify_artifact(const Artifact& artifact, std::span<const std::byte> bytes,
                                           const CryptoPort& crypto);

enum class InstallStep : std::uint8_t {
  confirm_download,
  download,
  verify,
  unpack_to_staging,
  verify_code_signature,
  confirm_restart,
  swap_at_quit,
  rename_over_running,
  notify_package_manager,
};

/// What installing an offer takes on this package kind (Q-TAPEOUT-139).
struct InstallPlan {
  PackageKind kind = PackageKind::macos_zip;
  std::vector<InstallStep> steps;
  std::string download_url;  // empty for .deb
  std::uint64_t size = 0;
  Sha256Digest sha256{};
  std::string message;  // the .deb notice
};

[[nodiscard]] InstallPlan plan_install(const Offer& offer, PackageKind kind);

/// The two GET requests of a feed check as their exact bytes (the
/// preview); nullopt for an empty or invalid feed URL.
[[nodiscard]] std::optional<std::string> feed_request_text(std::string_view feed_url, consent::Channel channel,
                                                           std::string_view user_agent);
/// `Hefesto/<version> (<os>; <arch>)`.
[[nodiscard]] std::string user_agent(std::string_view version, std::string_view os_name, std::string_view arch);

}  // namespace hefesto::ops::update
