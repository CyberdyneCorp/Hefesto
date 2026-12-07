// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The log viewer model (hefesto/digital/results/log.hpp; digital-flow-results
// "Log viewer"; design D10). Native.
//
// Owner: RESULTS.

#include "hefesto/digital/results/log.hpp"

#include <algorithm>
#include <fstream>
#include <system_error>
#include <utility>

#include "digital/reports/text_util.hpp"
#include "hefesto/digital/codes.hpp"

namespace hefesto::digital::results {

namespace {

constexpr std::size_t kChunk = std::size_t{1} << 20U;  // 1 MiB reads
constexpr std::size_t kFindPage = 4096;                // lines per find() step

class FileRange final : public RangeSource {
 public:
  explicit FileRange(platform::Path path) : path_(std::move(path)), stream_(path_, std::ios::binary) {}

  [[nodiscard]] bool good() const { return stream_.is_open(); }

  std::uint64_t size() override {
    std::error_code ec;
    const auto n = std::filesystem::file_size(path_, ec);
    if (ec) {
      return 0;
    }
    return n;
  }

  diag::Outcome<std::string> read(std::uint64_t offset, std::size_t length) override {
    stream_.clear();
    stream_.seekg(static_cast<std::streamoff>(offset));
    std::string out(length, '\0');
    stream_.read(out.data(), static_cast<std::streamsize>(length));
    out.resize(static_cast<std::size_t>(stream_.gcount()));
    if (stream_.bad()) {
      return diag::make(codes::kMalformedReport, path_.generic_string() + " cannot be read.");
    }
    return out;
  }

 private:
  platform::Path path_;
  std::ifstream stream_;
};

class MemoryRange final : public RangeSource {
 public:
  explicit MemoryRange(std::string bytes) : bytes_(std::move(bytes)) {}
  std::uint64_t size() override { return bytes_.size(); }
  diag::Outcome<std::string> read(std::uint64_t offset, std::size_t length) override {
    if (offset >= bytes_.size()) {
      return std::string{};
    }
    return bytes_.substr(to_size(offset), length);
  }

 private:
  std::string bytes_;
};

bool has_prefix_marker(std::string_view line, std::string_view bracket, std::string_view word) {
  const std::string_view t = reports::detail::trim(line);
  return t.find(bracket) != std::string_view::npos || t.starts_with(word);
}

// The state of LogIndex::page between chunks.
struct PageCursor {
  std::uint64_t first;
  std::size_t count;
  std::uint64_t& line;
  std::string& pending;
  std::vector<std::string>& out;
};

// The lines of one chunk: complete ones from line `first` on go to `out`
// (up to `count`), the unfinished tail stays in `pending`.
void take_lines(const std::string& bytes, PageCursor& c) {
  std::size_t start = 0;
  for (std::size_t nl = bytes.find('\n'); nl != std::string::npos && c.out.size() < c.count;
       nl = bytes.find('\n', start)) {
    if (c.line >= c.first) {
      c.pending.append(bytes, start, nl - start);
      c.out.push_back(std::move(c.pending));
    }
    c.pending.clear();
    start = nl + 1;
    ++c.line;
  }
  if (c.line >= c.first && c.out.size() < c.count) {
    c.pending.append(bytes, start, std::string::npos);
  }
}

void strip_cr(std::vector<std::string>& lines) {
  for (std::string& text : lines) {
    if (!text.empty() && text.back() == '\r') {
      text.pop_back();
    }
  }
}

}  // namespace

diag::Outcome<std::unique_ptr<RangeSource>> open_file_range(const platform::Path& path) {
  auto file = std::make_unique<FileRange>(path);
  if (!file->good()) {
    return diag::make(codes::kMalformedReport, path.generic_string() + " cannot be opened.");
  }
  return std::unique_ptr<RangeSource>{std::move(file)};
}

std::unique_ptr<RangeSource> memory_range(std::string bytes) {
  return std::make_unique<MemoryRange>(std::move(bytes));
}

LogSeverity classify_line(std::string_view line, const std::set<std::string, std::less<>>* warnings,
                          const std::set<std::string, std::less<>>* errors) {
  if ((errors != nullptr && errors->contains(line)) || has_prefix_marker(line, "[ERROR", "Error:")) {
    return LogSeverity::error;
  }
  if ((warnings != nullptr && warnings->contains(line)) || has_prefix_marker(line, "[WARNING", "Warning:")) {
    return LogSeverity::warning;
  }
  return LogSeverity::info;
}

diag::Outcome<bool> LogIndex::extend(RangeSource& source, std::uint64_t max_bytes) {
  const std::uint64_t end = source.size();
  std::uint64_t budget = max_bytes;
  while (scanned_ < end && budget > 0) {
    const auto want = to_size(std::min<std::uint64_t>({kChunk, end - scanned_, budget}));
    auto chunk = source.read(scanned_, want);
    if (!chunk.ok()) {
      return chunk.error();
    }
    const std::string& bytes = chunk.value();
    if (bytes.empty()) {
      break;  // the file shrank
    }
    for (std::size_t i = 0; i < bytes.size(); ++i) {
      if (bytes[i] == '\n' && ++newline_count_ % stride_ == 0) {
        checkpoints_.push_back(scanned_ + i + 1);
      }
    }
    partial_last_ = bytes.back() != '\n';
    scanned_ += bytes.size();
    budget -= bytes.size();
  }
  return scanned_ >= end;
}

std::uint64_t LogIndex::lines() const noexcept {
  return newline_count_ + (partial_last_ ? 1 : 0);
}

diag::Outcome<std::vector<std::string>> LogIndex::page(RangeSource& source, std::uint64_t first,
                                                       std::size_t count) const {
  std::vector<std::string> out;
  if (count == 0 || first >= lines()) {
    return out;
  }
  const std::uint64_t checkpoint = std::min<std::uint64_t>(first / stride_, checkpoints_.size() - 1);
  std::uint64_t offset = checkpoints_[to_size(checkpoint)];
  std::uint64_t line = checkpoint * stride_;
  std::string pending;
  while (offset < scanned_ && out.size() < count) {
    auto chunk = source.read(offset, to_size(std::min<std::uint64_t>(kChunk, scanned_ - offset)));
    if (!chunk.ok()) {
      return chunk.error();
    }
    const std::string& bytes = chunk.value();
    if (bytes.empty()) {
      break;
    }
    offset += bytes.size();
    PageCursor cursor{first, count, line, pending, out};
    take_lines(bytes, cursor);
  }
  if (!pending.empty() && out.size() < count && offset >= scanned_) {
    out.push_back(std::move(pending));  // the last line has no LF
  }
  strip_cr(out);
  return out;
}

diag::Outcome<LogView> LogView::open(std::unique_ptr<RangeSource> source, const ResultLimits& limits) {
  LogView view;
  view.limits_ = limits;
  view.index_ = LogIndex{limits.log_index_stride};
  view.source_ = std::move(source);
  view.paged_ = view.source_->size() > limits.log_paged_threshold;
  auto added = view.follow();
  if (!added.ok()) {
    return added.error();
  }
  return view;
}

std::uint64_t LogView::line_count() const noexcept {
  if (paged_) {
    return index_.lines();
  }
  const bool partial = !whole_.empty() && whole_.back() != '\n';
  return starts_.size() - (partial ? 0 : (starts_.empty() ? 0 : 1));
}

diag::Outcome<std::uint64_t> LogView::follow() {
  const std::uint64_t before = line_count();
  if (!paged_ && source_->size() > limits_.log_paged_threshold) {
    paged_ = true;  // the file grew past the threshold: drop the text, page from now on
    whole_.clear();
    whole_.shrink_to_fit();
    starts_.clear();
    starts_.shrink_to_fit();
  }
  if (paged_) {
    auto done = index_.extend(*source_);
    if (!done.ok()) {
      return done.error();
    }
    return index_.lines() - before;
  }
  const std::uint64_t size = source_->size();
  auto tail = source_->read(whole_.size(), to_size(size - std::min<std::uint64_t>(size, whole_.size())));
  if (!tail.ok()) {
    return tail.error();
  }
  if (starts_.empty()) {
    starts_.push_back(0);
  }
  const std::size_t old = whole_.size();
  whole_ += tail.value();
  for (std::size_t i = old; i < whole_.size(); ++i) {
    if (whole_[i] == '\n') {
      starts_.push_back(i + 1);
    }
  }
  return line_count() - before;
}

LogLine LogView::make_line(std::uint64_t number, std::string text) const {
  LogLine line;
  line.number = number + 1;
  line.severity = classify_line(text, &warnings_, &errors_);
  line.text = std::move(text);
  return line;
}

diag::Outcome<std::vector<LogLine>> LogView::page(std::uint64_t first, std::size_t count) {
  std::vector<LogLine> out;
  if (paged_) {
    auto lines = index_.page(*source_, first, count);
    if (!lines.ok()) {
      return lines.error();
    }
    for (std::size_t i = 0; i < lines.value().size(); ++i) {
      out.push_back(make_line(first + i, std::move(lines.value()[i])));
    }
    return out;
  }
  const std::uint64_t total = line_count();
  for (std::uint64_t n = first; n < total && out.size() < count; ++n) {
    const auto i = to_size(n);
    const std::size_t begin = starts_[i];
    std::size_t end = i + 1 < starts_.size() ? starts_[i + 1] - 1 : whole_.size();
    if (end > begin && whole_[end - 1] == '\r') {
      --end;
    }
    out.push_back(make_line(n, whole_.substr(begin, end - begin)));
  }
  return out;
}

diag::Outcome<std::vector<LogLine>> LogView::find(const LogFilter& filter, std::uint64_t from, std::size_t max) {
  std::vector<LogLine> out;
  const std::uint64_t total = line_count();
  for (std::uint64_t at = from; at < total && out.size() < max; at += kFindPage) {
    auto lines = page(at, kFindPage);
    if (!lines.ok()) {
      return lines.error();
    }
    for (LogLine& line : lines.value()) {
      const bool severity_ok = filter.severities.empty() || filter.severities.contains(line.severity);
      const bool text_ok = filter.text.empty() || line.text.find(filter.text) != std::string::npos;
      if (severity_ok && text_ok && out.size() < max) {
        out.push_back(std::move(line));
      }
    }
  }
  return out;
}

void LogView::set_severity_sets(std::set<std::string, std::less<>> warnings,
                                std::set<std::string, std::less<>> errors) {
  warnings_ = std::move(warnings);
  errors_ = std::move(errors);
}

std::size_t LogView::memory_bytes() const noexcept {
  return paged_ ? index_.memory_bytes() : whole_.capacity() + starts_.capacity() * sizeof(std::size_t);
}

std::set<std::string, std::less<>> line_set(std::string_view text, const ResultLimits& limits) {
  if (text.size() > limits.log_set_bytes) {
    text = reports::detail::whole_lines(text.substr(0, limits.log_set_bytes));
  }
  std::set<std::string, std::less<>> out;
  reports::detail::Lines lines{text};
  std::string_view line;
  while (lines.next(line)) {
    if (!line.empty()) {
      out.emplace(line);
    }
  }
  return out;
}

}  // namespace hefesto::digital::results
