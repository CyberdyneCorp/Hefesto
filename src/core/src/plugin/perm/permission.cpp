// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Owner: PERM (openspec/changes/m13-plugins design D13).

#include "hefesto/plugin/perm/permission.hpp"

#include <algorithm>
#include <array>
#include <optional>
#include <utility>

#include "hefesto/plugin/perm/codes.hpp"

namespace hefesto::plugin::perm {

namespace {

constexpr std::array<std::pair<Kind, std::string_view>, 17> kNames{{
    {Kind::layout_read, "layout.read"},
    {Kind::layout_write, "layout.write"},
    {Kind::project_read, "project.read"},
    {Kind::project_write, "project.write"},
    {Kind::files_read_user_picked, "files.read:user-picked"},
    {Kind::files_read_plugin_data, "files.read:plugin-data"},
    {Kind::files_write_user_picked, "files.write:user-picked"},
    {Kind::files_write_plugin_data, "files.write:plugin-data"},
    {Kind::simulation_read, "simulation.read"},
    {Kind::simulation_run, "simulation.run"},
    {Kind::pdk_read, "pdk.read"},
    {Kind::pdk_adapter, "pdk.adapter"},
    {Kind::ui_panel, "ui.panel"},
    {Kind::ui_overlay, "ui.overlay"},
    {Kind::network, "network"},
    {Kind::process_exec, "process.exec"},
    {Kind::clipboard, "clipboard"},
}};

constexpr std::string_view kNetworkPrefix = "network:";
constexpr std::size_t kMaxHostBytes = 253;
constexpr std::size_t kMaxLabelBytes = 63;

std::optional<Kind> fixed_kind(std::string_view text) {
  for (const auto& [kind, name] : kNames) {
    if (kind != Kind::network && name == text) {
      return kind;
    }
  }
  return std::nullopt;
}

bool ldh_char(char c) {
  return (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '-';
}

bool valid_label(std::string_view label) {
  if (label.empty() || label.size() > kMaxLabelBytes || label.front() == '-' || label.back() == '-') {
    return false;
  }
  return std::all_of(label.begin(), label.end(), ldh_char);
}

hefesto::diag::Diagnostic bad_permission(std::string_view text, std::string_view why) {
  return hefesto::diag::make(codes::kSecBadPermission,
                             "invalid permission '" + std::string{text} + "': " + std::string{why});
}

}  // namespace

std::string_view kind_name(Kind kind) noexcept {
  for (const auto& [k, name] : kNames) {
    if (k == kind) {
      return name;
    }
  }
  return {};
}

bool valid_network_host(std::string_view host) noexcept {
  if (host.empty() || host.size() > kMaxHostBytes) {
    return false;
  }
  std::size_t start = 0;
  while (true) {
    const auto dot = host.find('.', start);
    const auto label = host.substr(start, dot == std::string_view::npos ? std::string_view::npos : dot - start);
    if (!valid_label(label)) {
      return false;
    }
    if (dot == std::string_view::npos) {
      return true;
    }
    start = dot + 1;
  }
}

std::string Permission::text() const {
  if (kind == Kind::network) {
    return std::string{kNetworkPrefix} + host;
  }
  std::string out{kind_name(kind)};
  if (optional) {
    out += '?';
  }
  return out;
}

hefesto::diag::Outcome<Permission> Permission::parse(std::string_view text) {
  if (text.starts_with(kNetworkPrefix)) {
    const auto host = text.substr(kNetworkPrefix.size());
    if (!valid_network_host(host)) {
      return bad_permission(text, "the host must be lowercase LDH labels with no wildcard");
    }
    return Permission{Kind::network, std::string{host}, false};
  }
  const bool optional = text.ends_with('?');
  const auto base = optional ? text.substr(0, text.size() - 1) : text;
  const auto kind = fixed_kind(base);
  if (!kind) {
    return bad_permission(text, "not in the permission table");
  }
  if (optional && *kind != Kind::process_exec) {
    return bad_permission(text, "only process.exec may be marked optional");
  }
  return Permission{*kind, {}, optional};
}

hefesto::diag::Outcome<PermissionSet> PermissionSet::parse(std::span<const std::string> texts) {
  PermissionSet set;
  for (const auto& text : texts) {
    auto permission = Permission::parse(text);
    if (!permission) {
      return permission.error();
    }
    set.add(std::move(permission).value());
  }
  return set;
}

PermissionSet PermissionSet::all_fixed() {
  PermissionSet set;
  for (const auto& [kind, name] : kNames) {
    if (kind != Kind::network) {
      set.add(Permission{kind, {}, false});
    }
  }
  return set;
}

void PermissionSet::add(Permission permission) {
  items_.insert(std::move(permission));
}

bool PermissionSet::covers(Kind kind) const noexcept {
  if (kind == Kind::network) {
    return false;
  }
  return std::any_of(items_.begin(), items_.end(), [kind](const Permission& p) { return p.kind == kind; });
}

bool PermissionSet::covers_host(std::string_view host) const noexcept {
  return std::any_of(items_.begin(), items_.end(),
                     [host](const Permission& p) { return p.kind == Kind::network && p.host == host; });
}

bool PermissionSet::covers(const Permission& permission) const noexcept {
  return permission.kind == Kind::network ? covers_host(permission.host) : covers(permission.kind);
}

PermissionSet PermissionSet::for_platform(std::string_view platform) const {
  if (platform != "ipados-arm64") {
    return *this;
  }
  PermissionSet out;
  for (const auto& p : items_) {
    if (!p.optional) {
      out.add(p);
    }
  }
  return out;
}

std::vector<std::string> PermissionSet::sorted_texts() const {
  std::vector<std::string> out;
  out.reserve(items_.size());
  for (const auto& p : items_) {
    out.push_back(p.text());
  }
  std::sort(out.begin(), out.end());
  out.erase(std::unique(out.begin(), out.end()), out.end());
  return out;
}

}  // namespace hefesto::plugin::perm
