// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Internal to the snapshot reader: the line source, word splitting and the
// record parsers shared by reader.cpp (header, body, paint, use blocks) and
// records.cpp (labels, ports, elements, properties).
//
// Owner: SNAPSHOT.

#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "hefesto/collab/snapshot/snapshot.hpp"

namespace hefesto::collab::snapshot_detail {

/// The logical lines of a cell file: CR dropped, comment (`#`) and blank
/// lines (also lines of only spaces and tabs) skipped (cell-file-format
/// "Line reading model"). Lines are not split at 2047 characters.
class Lines {
 public:
  explicit Lines(std::string_view text) : text_(text) {}

  /// The next logical line without consuming it; nullopt at end of file.
  [[nodiscard]] std::optional<std::string_view> peek();
  /// Consumes the line peek() returned.
  void next() { pending_.reset(); }
  /// The physical line number of the last line read.
  [[nodiscard]] std::size_t line_number() const noexcept { return line_; }

 private:
  std::string_view text_;
  std::size_t pos_ = 0;
  std::size_t line_ = 0;
  std::optional<std::string> pending_;
};

/// Whitespace-separated words of a line.
[[nodiscard]] std::vector<std::string_view> words(std::string_view line);

/// The text after the first `n` words and the whitespace that follows them
/// (a label's text, a property value); empty when the line has fewer.
[[nodiscard]] std::string_view rest_after(std::string_view line, std::size_t n);

/// A decimal integer (optional leading `-`); nullopt otherwise.
[[nodiscard]] std::optional<std::int64_t> to_int(std::string_view word);

/// Parses `count` integers from words[first..]; false when one is missing
/// or not an integer.
[[nodiscard]] bool to_ints(const std::vector<std::string_view>& w, std::size_t first, std::size_t count,
                           std::int64_t* out);

/// The reader's state: the snapshot being filled and its diagnostics.
struct ReadState {
  explicit ReadState(const ReadOptions& o) : options(o) { snapshot.cell = o.cell; }

  const ReadOptions& options;
  Snapshot snapshot;
  std::vector<diag::Diagnostic> diagnostics;
  std::uint64_t paint_records = 0;

  /// A format error: the message, then the read ends as partial.
  void format_error(std::string text);
  /// A skipped record or a warning; reading continues.
  void warn(std::string text);
};

/// Reads the records of a `<< labels >>`, `<< elements >>` or
/// `<< properties >>` section until a line that does not belong to it
/// (left unconsumed).
void read_labels(Lines& lines, ReadState& state);
void read_elements(Lines& lines, ReadState& state);
void read_properties(Lines& lines, ReadState& state);

}  // namespace hefesto::collab::snapshot_detail
