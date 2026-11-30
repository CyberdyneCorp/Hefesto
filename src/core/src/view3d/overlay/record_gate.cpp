// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// E2's record and token caps checked on the text (record_gate.hpp).
//
// Owner: OVERLAY (round 7).

#include <cerrno>
#include <system_error>
#include <utility>

#include "hefesto/diag/diagnostic.hpp"
#include "view3d/overlay/internal.hpp"
#include "view3d/overlay/record_gate.hpp"

namespace hefesto::view3d::overlay::detail {

namespace {

bool blank(char c) noexcept {
  return c == ' ' || c == '\t' || c == '\n' || c == '\r' || c == '\f' || c == '\v';
}

}  // namespace

RecordCount count_records(std::string_view text) noexcept {
  RecordCount count;
  bool line_start = true;
  bool comment = false;  // the physical line starts with '#'
  bool counted = false;  // the physical line was counted as a record
  bool in_run = false;
  for (const char c : text) {
    if (c == '\n') {
      line_start = true;
      in_run = false;
      continue;
    }
    if (line_start) {
      comment = c == '#';
      counted = false;
      line_start = false;
    }
    if (blank(c)) {
      in_run = false;
      continue;
    }
    if (!in_run) {
      ++count.tokens;
      in_run = true;
    }
    if (!comment && !counted) {
      ++count.records;
      counted = true;
    }
  }
  return count;
}

bool RecordGate::admit(std::string_view text) {
  const RecordCount count = count_records(text);
  if (count.records > bounds_.max_records) {
    refused_ = "more than " + std::to_string(bounds_.max_records) + " records";
  } else if (count.tokens > bounds_.max_tokens) {
    refused_ = "more than " + std::to_string(bounds_.max_tokens) + " tokens";
  } else {
    return true;
  }
  return false;
}

diag::Outcome<std::string> RecordGate::read(const platform::Path& path) {
  diag::Outcome<std::string> text = base_.read(path);
  if (text.ok() && !admit(text.value())) {
    return diag::make_native(kNoResData, path.string() + ": " + *refused_);
  }
  return text;
}

diag::Outcome<std::string> RecordGate::read_at_most(const platform::Path& path, std::size_t max_bytes) {
  diag::Outcome<std::string> text = base_.read_at_most(path, max_bytes);
  if (text.ok() && !admit(text.value())) {
    return diag::make_native(kNoResData, path.string() + ": " + *refused_);
  }
  return text;
}

platform::StreamRead RecordGate::read_stream(const platform::Path& path) {
  platform::StreamRead stream = base_.read_stream(path);
  if (!stream.error && !admit(stream.text)) {
    return platform::StreamRead{{}, std::make_error_code(std::errc::file_too_large)};
  }
  return stream;
}

diag::Status RecordGate::write_atomic(const platform::Path& path, std::string_view data) {
  return base_.write_atomic(path, data);
}

diag::Status RecordGate::append(const platform::Path& path, std::string_view data) {
  return base_.append(path, data);
}

bool RecordGate::exists(const platform::Path& path) {
  return base_.exists(path);
}

diag::Outcome<std::uint64_t> RecordGate::size(const platform::Path& path) {
  return base_.size(path);
}

diag::Outcome<std::vector<platform::Path>> RecordGate::list(const platform::Path& directory) {
  return base_.list(directory);
}

diag::Status RecordGate::create_directories(const platform::Path& directory) {
  return base_.create_directories(directory);
}

diag::Status RecordGate::rename(const platform::Path& from, const platform::Path& to) {
  return base_.rename(from, to);
}

diag::Status RecordGate::remove(const platform::Path& path) {
  return base_.remove(path);
}

std::optional<std::filesystem::file_time_type> RecordGate::modified_time(const platform::Path& path) {
  return base_.modified_time(path);
}

}  // namespace hefesto::view3d::overlay::detail
