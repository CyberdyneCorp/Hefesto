// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// `hefesto-cli merge` (openspec/changes/m10-diff-collab design D7).
//
// Owner: MERGE.

#include "collab_merge.hpp"

#include <array>
#include <cstddef>
#include <cstdio>
#include <filesystem>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>
#include <vector>

#include "hefesto/cell/mag_io.hpp"
#include "hefesto/collab/cmd/sides.hpp"
#include "hefesto/collab/codes.hpp"
#include "hefesto/collab/merge/merge.hpp"
#include "hefesto/collab/merge/sidecar.hpp"
#include "hefesto/collab/merge/technology.hpp"
#include "hefesto/diag/format.hpp"
#include "hefesto/diag/sink.hpp"
#include "hefesto/pdk/manager.hpp"
#include "hefesto/tech/loader.hpp"

namespace hefesto::cli {

namespace {

constexpr int kMerged = 0;
constexpr int kConflicts = 1;
constexpr int kError = 2;

constexpr std::string_view kUsage = "usage: hefesto-cli merge [--tech <file>] <base> <ours> <theirs> [<path>]";

struct MergeArgs {
  std::optional<std::string> tech;
  std::vector<std::string> files;  // base, ours, theirs[, path]
};

void put(std::FILE* f, std::string_view text) {
  std::fwrite(text.data(), 1, text.size(), f);
}

void print(std::FILE* err, const diag::Diagnostic& d) {
  put(err, diag::format_text(d) + "\n");
}

int fail(std::FILE* err, const diag::Diagnostic& d) {
  print(err, d);
  return kError;
}

std::optional<std::string> parse(std::span<const std::string_view> args, MergeArgs& out) {
  for (std::size_t i = 0; i < args.size(); ++i) {
    if (args[i] == "--tech" && i + 1 < args.size()) {
      out.tech = std::string{args[++i]};
    } else if (args[i].starts_with("--")) {
      return "unknown or incomplete option \"" + std::string{args[i]} + "\"";
    } else {
      out.files.emplace_back(args[i]);
    }
  }
  if (out.files.size() != 3 && out.files.size() != 4) {
    return "expected 3 or 4 arguments, got " + std::to_string(out.files.size());
  }
  return std::nullopt;
}

// The merged file's name: git's %P, else ours.
const std::string& merged_name(const MergeArgs& args) {
  return args.files.size() == 4 ? args.files[3] : args.files[1];
}

diag::Outcome<std::array<std::string, 3>> read_sides(platform::FileSystem& fs, const MergeArgs& args) {
  std::array<std::string, 3> texts;
  for (std::size_t i = 0; i < texts.size(); ++i) {
    auto text = fs.read_at_most(args.files[i], static_cast<std::size_t>(cell::kMaxInflatedCellBytes));
    if (!text.ok()) {
      return diag::make(collab::codes::kMergeRead, "Cannot read " + args.files[i] + ": " + text.error().text);
    }
    texts[i] = std::move(text.value());
  }
  return texts;
}

platform::Path folder_of(const std::string& file) {
  std::error_code ec;
  const platform::Path absolute = std::filesystem::absolute(platform::Path{file}, ec);
  return (ec ? platform::Path{file} : absolute).parent_path();
}

// The technology to merge with: nullptr when none is found; an error when
// the one found cannot be loaded.
diag::Outcome<std::shared_ptr<const tech::Technology>> technology(platform::FileSystem& fs, const MergeArgs& args,
                                                                  const std::string& ours,
                                                                  const MergeEnvironment& env) {
  collab::TechnologyLookup lookup;
  lookup.start = folder_of(merged_name(args));
  lookup.tech_line = collab::tech_line_of(ours);
  if (args.tech) {
    lookup.explicit_file = platform::Path{*args.tech};
  }
  lookup.store = env.store;
  lookup.pinned = env.pinned;
  const auto found = collab::find_merge_technology(fs, lookup);
  if (!found) {
    return std::shared_ptr<const tech::Technology>{};
  }
  diag::CollectingSink sink;
  auto loaded = tech::load_technology(fs, found->file, tech::LoadOptions{}, sink);
  if (!loaded.ok()) {
    return diag::make(collab::codes::kMergeRead, "Cannot load the technology " + found->file.string() + " (from " +
                                                     found->source + "): " + loaded.error().text);
  }
  return loaded.value();
}

// Writes the sidecar and prints the conflicts, or removes a stale sidecar.
int finish(platform::FileSystem& fs, const std::string& file, const collab::MergeResult& result, std::FILE* err) {
  const std::string sidecar = collab::sidecar_path(file);
  if (result.conflicts.empty()) {
    if (fs.exists(sidecar) && !fs.remove(sidecar).ok()) {
      return fail(err, diag::make(collab::codes::kMergeWrite, "Cannot remove the stale sidecar " + sidecar));
    }
    return kMerged;
  }
  const collab::Sidecar data{collab::cell_name_of(file), result.scale, result.conflicts};
  if (!fs.write_atomic(sidecar, collab::to_sidecar_json(data)).ok()) {
    return fail(err, diag::make(collab::codes::kMergeWrite, "Cannot write the conflict sidecar " + sidecar));
  }
  for (const collab::Conflict& c : result.conflicts) {
    put(err, collab::conflict_line(file, c) + "\n");
  }
  return kConflicts;
}

int merge(platform::FileSystem& fs, const MergeArgs& args, std::FILE* err, const MergeEnvironment& env) {
  auto texts = read_sides(fs, args);
  if (!texts.ok()) {
    return fail(err, texts.error());
  }
  const auto& [base, ours, theirs] = texts.value();
  auto tech = technology(fs, args, ours, env);
  if (!tech.ok()) {
    return fail(err, tech.error());
  }
  const std::string& file = merged_name(args);
  collab::MergeOptions options;
  options.cell = collab::cell_name_of(file);
  auto result = collab::merge3(base, ours, theirs, tech.value().get(), options);
  if (!result.ok()) {
    return fail(err, result.error());
  }
  for (const diag::Diagnostic& d : result.value().diagnostics) {
    print(err, d);
  }
  if (!fs.write_atomic(args.files[1], result.value().text).ok()) {
    return fail(err, diag::make(collab::codes::kMergeWrite, "Cannot write the merge result " + args.files[1]));
  }
  return finish(fs, file, result.value(), err);
}

}  // namespace

bool is_merge_command(std::span<const std::string_view> args) noexcept {
  return !args.empty() && args.front() == "merge";
}

int run_merge(std::span<const std::string_view> args, std::FILE* out, std::FILE* err, const MergeEnvironment& env) {
  (void)out;
  MergeArgs parsed;
  if (auto error = parse(args, parsed)) {
    put(err, "error: " + std::string{collab::codes::kMergeUsage} + ": " + *error + "\n" + std::string{kUsage} + "\n");
    return kError;
  }
  platform::LocalFileSystem fs;
  return merge(fs, parsed, err, env);
}

int run_merge(std::span<const std::string_view> args, std::FILE* out, std::FILE* err) {
  platform::LocalFileSystem fs;
  pdk::SessionPdk session = pdk::make_session_pdk(fs, pdk::make_unsupported_fetcher());
  const std::unique_ptr<platform::PdkStore> store = pdk::make_managed_pdk_store(*session.manager, *session.host);
  MergeEnvironment env;
  env.store = store.get();
  env.pinned = [&session](const app::PdkPin& pin) -> diag::Outcome<platform::Path> {
    const auto pinned = pdk::make_managed_pdk_store(*session.manager, *session.host,
                                                    pdk::PinnedVersion{pin.family, pin.variant, pin.version});
    return pinned->find_technology(pin.variant);
  };
  return run_merge(args, out, err, env);
}

}  // namespace hefesto::cli
