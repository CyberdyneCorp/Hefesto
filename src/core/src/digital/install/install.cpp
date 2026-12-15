// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Launch modes, the tested set, the version query, pdk_hashes.yaml and the
// login environment (install/install.hpp).
//
// Owner: RUN.

#include "hefesto/digital/install/install.hpp"

#include <algorithm>
#include <array>
#include <cctype>
#include <filesystem>
#include <system_error>

#include "digital/run/json_detail.hpp"
#include "hefesto/digital/codes.hpp"

namespace hefesto::digital::install {

namespace {

std::string_view trim(std::string_view text) noexcept {
  const auto space = [](char c) { return c == ' ' || c == '\t' || c == '\r' || c == '\n'; };
  while (!text.empty() && space(text.front())) {
    text.remove_prefix(1);
  }
  while (!text.empty() && space(text.back())) {
    text.remove_suffix(1);
  }
  return text;
}

std::string_view unquote(std::string_view text) noexcept {
  if (text.size() >= 2 && (text.front() == '"' || text.front() == '\'') && text.back() == text.front()) {
    return text.substr(1, text.size() - 2);
  }
  return text;
}

diag::Diagnostic unusable(const Installation& installation, std::string reason, std::string_view stderr_text) {
  std::string text = "The LibreLane installation '" + installation.name + "' (" + installation.target +
                     ") is unusable: " + std::move(reason);
  const std::string_view err = trim(stderr_text);
  if (!err.empty()) {
    text += " Standard error: " + std::string{err};
  }
  return diag::make(codes::kInstallUnusable, std::move(text));
}

/// `<exe dir>/../lib/python3.*/site-packages/librelane/pdk_hashes.yaml`.
std::optional<platform::Path> beside_executable(const platform::Path& executable, platform::FileSystem& fs) {
  std::error_code ec;
  const platform::Path real = std::filesystem::weakly_canonical(executable, ec);
  const platform::Path lib = (ec ? executable : real).parent_path().parent_path() / "lib";
  const auto entries = fs.list(lib);
  if (!entries) {
    return std::nullopt;
  }
  for (const platform::Path& dir : entries.value()) {
    if (!dir.filename().string().starts_with("python3.")) {
      continue;
    }
    const platform::Path candidate = dir / "site-packages" / "librelane" / "pdk_hashes.yaml";
    if (fs.exists(candidate)) {
      return candidate;
    }
  }
  return std::nullopt;
}

}  // namespace

std::string_view mode_name(LaunchMode mode) noexcept {
  switch (mode) {
    case LaunchMode::native:
      return "native";
    case LaunchMode::nix:
      return "nix";
    case LaunchMode::container:
      return "container";
  }
  return "native";
}

std::optional<LaunchMode> parse_mode(std::string_view word) noexcept {
  for (const LaunchMode mode : {LaunchMode::native, LaunchMode::nix, LaunchMode::container}) {
    if (mode_name(mode) == word) {
      return mode;
    }
  }
  return std::nullopt;
}

const std::vector<std::string_view>& tested_versions() noexcept {
  static const std::vector<std::string_view> kTested{"3.0.17"};
  return kTested;
}

bool is_tested(std::string_view version) noexcept {
  const auto& tested = tested_versions();
  return std::find(tested.begin(), tested.end(), version) != tested.end();
}

std::vector<std::string> launch_prefix(const Installation& installation, const std::vector<std::string>& mounts) {
  if (installation.mode == LaunchMode::nix) {
    return {"nix", "run", installation.target, "--"};
  }
  std::vector<std::string> prefix{installation.target};
  if (installation.mode == LaunchMode::container) {
    for (const std::string& dir : mounts) {
      prefix.emplace_back("--container-mount");
      prefix.push_back(dir);
    }
    prefix.emplace_back("--containerized");
  }
  return prefix;
}

diag::Outcome<std::string> query_version(run::FlowProcessHost& host, platform::FileSystem& fs, run::Pacer& pacer,
                                         const Installation& installation, const run::Environment& environment,
                                         const platform::Path& scratch_dir, const run::RunLimits& limits) {
  run::FlowLaunch launch;
  launch.argv = launch_prefix(installation, {});
  launch.argv.emplace_back("--bare-version");
  launch.working_directory = scratch_dir;
  launch.environment = environment;
  for (const auto& [name, value] : installation.overrides) {
    launch.environment[name] = value;
  }
  auto ran = run::run_bounded(host, fs, pacer, launch, scratch_dir, run::kVersionTimeout, limits.version_output_bytes);
  if (!ran) {
    return unusable(installation, "its version query could not start: " + ran.error().text, {});
  }
  const run::BoundedResult& result = ran.value();
  if (result.timed_out) {
    return unusable(installation, "`--bare-version` did not finish within 60 s.", result.err);
  }
  if (result.exit_status.value_or(1) != 0) {
    return unusable(installation, "`--bare-version` exited with status " +
                                      std::to_string(result.exit_status.value_or(-1)) + ".",
                    result.err);
  }
  const std::string_view version = trim(result.out);
  if (version.empty() || result.truncated) {
    return unusable(installation, "`--bare-version` printed no version.", result.err);
  }
  return std::string{version};
}

std::optional<platform::Path> find_pdk_hashes(const Installation& installation, platform::FileSystem& fs) {
  if (!installation.pdk_hashes.empty()) {
    const platform::Path configured{installation.pdk_hashes};
    return fs.exists(configured) ? std::optional<platform::Path>{configured} : std::nullopt;
  }
  if (installation.mode == LaunchMode::nix || installation.target.find('/') == std::string::npos) {
    return std::nullopt;  // a flake or a bare command name: nothing to resolve
  }
  return beside_executable(platform::Path{installation.target}, fs);
}

std::map<std::string, std::string> parse_pdk_hashes(std::string_view text) {
  std::map<std::string, std::string> out;
  while (!text.empty()) {
    const std::size_t end = text.find('\n');
    std::string_view line = text.substr(0, end);
    text = end == std::string_view::npos ? std::string_view{} : text.substr(end + 1);
    if (const std::size_t hash = line.find('#'); hash != std::string_view::npos) {
      line = line.substr(0, hash);
    }
    const std::size_t colon = line.find(':');
    if (colon == std::string_view::npos || line.empty() || line.front() == ' ' || line.front() == '\t') {
      continue;
    }
    const std::string_view key = trim(line.substr(0, colon));
    const std::string_view value = unquote(trim(line.substr(colon + 1)));
    if (!key.empty() && !value.empty()) {
      out[std::string{key}] = std::string{value};
    }
  }
  return out;
}

run::Environment parse_env0(std::string_view text) {
  run::Environment env;
  while (!text.empty()) {
    const std::size_t end = text.find('\0');
    const std::string_view entry = text.substr(0, end);
    text = end == std::string_view::npos ? std::string_view{} : text.substr(end + 1);
    const std::size_t equals = entry.find('=');
    if (equals != std::string_view::npos && equals > 0) {
      env.emplace(std::string{entry.substr(0, equals)}, std::string{entry.substr(equals + 1)});
    }
  }
  return env;
}

diag::Outcome<run::Environment> capture_login_environment(run::FlowProcessHost& host, platform::FileSystem& fs,
                                                          run::Pacer& pacer, std::string shell,
                                                          const platform::Path& scratch_dir,
                                                          const run::RunLimits& limits) {
  if (shell.empty()) {
    shell = "/bin/sh";
  }
  run::FlowLaunch launch;
  launch.argv = {shell, "-l", "-c", "env -0"};
  launch.working_directory = scratch_dir;
  launch.environment = host.own_environment();
  auto ran = run::run_bounded(host, fs, pacer, launch, scratch_dir, run::kLoginEnvTimeout, limits.login_env_bytes);
  const auto failed = [&](std::string why) {
    return diag::make(codes::kLoginEnv, "The login environment could not be captured (" + shell + " -l -c 'env -0': " +
                                            std::move(why) + "); Hefesto's own environment is used.");
  };
  if (!ran) {
    return failed(ran.error().text);
  }
  if (ran.value().truncated) {
    return run::detail::limit_reached("login-environment output", "bytes", limits.login_env_bytes);
  }
  if (ran.value().timed_out) {
    return failed("no answer within 10 s");
  }
  if (ran.value().exit_status.value_or(1) != 0) {
    return failed("exit status " + std::to_string(ran.value().exit_status.value_or(-1)));
  }
  run::Environment env = parse_env0(ran.value().out);
  if (env.empty()) {
    return failed("empty output");
  }
  return env;
}

}  // namespace hefesto::digital::install
