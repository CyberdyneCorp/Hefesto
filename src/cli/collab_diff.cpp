// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// `hefesto-cli diff` (openspec/changes/m10-diff-collab design D6).
//
// Owner: DIFF.

#include "collab_diff.hpp"

#include <cstddef>
#include <cstdio>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "hefesto/collab/cmd/sides.hpp"
#include "hefesto/collab/codes.hpp"
#include "hefesto/collab/diff/diff.hpp"
#include "hefesto/diag/format.hpp"
#include "hefesto/platform/file_system.hpp"

namespace hefesto::cli {

namespace {

constexpr int kSame = 0;
constexpr int kDifferent = 1;
constexpr int kError = 2;

constexpr std::string_view kUsage =
    "usage: hefesto-cli diff [--scope cell|hier|flat] [--metadata] [--json <file>] <a> <b>\n"
    "       hefesto-cli diff --git-driver <path> <old-file> <old-hex> <old-mode> <new-file> <new-hex> <new-mode>";

struct DiffArgs {
  collab::DiffOptions options;
  std::optional<std::string> json;
  std::vector<std::string> sides;
  bool git_driver = false;
};

void put(std::FILE* f, std::string_view text) {
  std::fwrite(text.data(), 1, text.size(), f);
}

int usage_error(std::FILE* err, std::string_view what) {
  put(err, "error: " + std::string{collab::codes::kDiffUsage} + ": " + std::string{what} + "\n" +
               std::string{kUsage} + "\n");
  return kError;
}

std::optional<collab::Scope> scope_of(std::string_view word) {
  if (word == "cell") {
    return collab::Scope::cell;
  }
  if (word == "hier") {
    return collab::Scope::hier;
  }
  return word == "flat" ? std::optional{collab::Scope::flat} : std::nullopt;
}

// An error text, or nullopt when `args` parsed.
std::optional<std::string> parse(std::span<const std::string_view> args, DiffArgs& out) {
  for (std::size_t i = 0; i < args.size(); ++i) {
    const std::string_view a = args[i];
    const bool has_value = i + 1 < args.size();
    if (a == "--git-driver") {
      out.git_driver = true;
    } else if (a == "--metadata") {
      out.options.metadata = true;
    } else if (a == "--scope" && has_value) {
      const auto scope = scope_of(args[++i]);
      if (!scope) {
        return "unknown scope \"" + std::string{args[i]} + "\"";
      }
      out.options.scope = *scope;
    } else if (a == "--json" && has_value) {
      out.json = std::string{args[++i]};
    } else if (a.starts_with("--")) {
      return "unknown or incomplete option \"" + std::string{a} + "\"";
    } else {
      out.sides.emplace_back(a);
    }
  }
  const std::size_t wanted = out.git_driver ? 7 : 2;
  if (out.sides.size() != wanted) {
    return "expected " + std::to_string(wanted) + " arguments, got " + std::to_string(out.sides.size());
  }
  return std::nullopt;
}

void print_diagnostics(const std::vector<diag::Diagnostic>& diagnostics, std::FILE* err) {
  for (const diag::Diagnostic& d : diagnostics) {
    put(err, diag::format_text(d) + "\n");
  }
}

diag::Outcome<collab::Side> side_of(platform::FileSystem& fs, const std::string& file, const std::string& label,
                                    const std::string& cell) {
  if (file == "/dev/null") {
    return collab::empty_side(cell, label);
  }
  auto side = collab::file_side(fs, file, label);
  if (side.ok() && !cell.empty()) {
    side.value().cell = cell;  // git's temporary files have other names
  }
  return side;
}

// The report, or the exit status of a failure.
std::optional<collab::Report> compare(const DiffArgs& args, std::FILE* err, int& status) {
  platform::LocalFileSystem fs;
  const std::size_t ia = args.git_driver ? 1 : 0;
  const std::size_t ib = args.git_driver ? 4 : 1;
  const std::string cell = args.git_driver ? collab::cell_name_of(args.sides[0]) : std::string{};
  const std::string label_a = args.git_driver ? "a/" + args.sides[0] : args.sides[ia];
  const std::string label_b = args.git_driver ? "b/" + args.sides[0] : args.sides[ib];
  auto a = side_of(fs, args.sides[ia], label_a, cell);
  auto b = a.ok() ? side_of(fs, args.sides[ib], label_b, cell) : a;
  if (!a.ok() || !b.ok()) {
    print_diagnostics({a.ok() ? b.error() : a.error()}, err);
    status = kError;
    return std::nullopt;
  }
  auto report = collab::diff(a.value(), b.value(), args.options);
  print_diagnostics(report->diagnostics, err);
  if (args.json) {
    if (auto written = fs.write_atomic(*args.json, collab::to_json(*report)); !written.ok()) {
      print_diagnostics({diag::make(collab::codes::kDiffWrite, "Cannot write the diff report " + *args.json)}, err);
      status = kError;
      return std::nullopt;
    }
  }
  return report;
}

}  // namespace

bool is_diff_command(std::span<const std::string_view> args) noexcept {
  return !args.empty() && args.front() == "diff";
}

int run_diff(std::span<const std::string_view> args, std::FILE* out, std::FILE* err) {
  DiffArgs parsed;
  if (auto error = parse(args, parsed)) {
    return usage_error(err, *error);
  }
  int status = kSame;
  const auto report = compare(parsed, err, status);
  if (!report) {
    return status;
  }
  const std::string text = collab::to_text(*report);
  if (parsed.git_driver) {
    if (!text.empty()) {
      put(out, "diff --hefesto a/" + parsed.sides[0] + " b/" + parsed.sides[0] + "\n" + text);
    }
    return kSame;
  }
  put(out, text);
  return report->has_layout_differences() ? kDifferent : kSame;
}

}  // namespace hefesto::cli
