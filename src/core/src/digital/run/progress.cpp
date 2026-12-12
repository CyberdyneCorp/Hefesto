// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Step lists, step-directory naming, snapshots and progress
// (run/progress.hpp).
//
// Owner: RUN.

#include "hefesto/digital/run/progress.hpp"

#include <algorithm>
#include <cctype>
#include <memory>
#include <mutex>

#include "digital/run/json_detail.hpp"
#include "digital/run/steps_data.hpp"
#include "hefesto/digital/codes.hpp"
#include "hefesto/digital/results/metrics.hpp"

namespace hefesto::digital::run {

namespace {

using detail::Json;

bool slug_char(char c) noexcept {
  const auto u = static_cast<unsigned char>(c);
  return std::isalnum(u) != 0 || c == '_' || c == '-';
}

std::optional<StepEntry> entry_from(const Json& step) {
  const std::string id = detail::string_member(step, "id");
  if (id.empty()) {
    return std::nullopt;
  }
  StepEntry entry{id, {}};
  if (const auto gates = step.find("gated_by"); gates != step.end() && gates->is_array()) {
    for (const Json& g : *gates) {
      if (g.is_string()) {
        entry.gated_by.push_back(g.get<std::string>());
      }
    }
  }
  return entry;
}

/// Index range [first, last] of the steps a restriction keeps.
std::pair<std::size_t, std::size_t> restricted_range(const StepList& list, const StepRestriction& r) {
  const auto index_of = [&](const std::optional<std::string>& id, std::size_t fallback) {
    if (!id) {
      return fallback;
    }
    for (std::size_t i = 0; i < list.steps.size(); ++i) {
      if (list.steps[i].id == *id) {
        return i;
      }
    }
    return fallback;
  };
  if (r.only) {
    const std::size_t i = index_of(r.only, 0);
    return {i, i};
  }
  const std::size_t last = list.steps.empty() ? 0 : list.steps.size() - 1;
  return {index_of(r.from, 0), index_of(r.to, last)};
}

bool gated_off(const StepEntry& step, const std::map<std::string, bool>& flags) {
  return std::any_of(step.gated_by.begin(), step.gated_by.end(), [&](const std::string& flag) {
    const auto it = flags.find(flag);
    return it != flags.end() && !it->second;
  });
}

bool finished_slug(const RunDirSnapshot& snapshot, const std::string& slug) {
  return std::any_of(snapshot.steps.begin(), snapshot.steps.end(),
                     [&](const StepDirInfo& s) { return s.finished && s.slug == slug; });
}

std::size_t skipped_steps(const RunDirSnapshot& snapshot, const StepList& list, std::size_t first, std::size_t last,
                          const StepRestriction& r) {
  std::size_t skipped = 0;
  for (std::size_t i = first; i <= last && i < list.steps.size(); ++i) {
    const StepEntry& step = list.steps[i];
    const bool user_skip = std::find(r.skip.begin(), r.skip.end(), step.id) != r.skip.end();
    if ((user_skip || gated_off(step, snapshot.flags)) && !finished_slug(snapshot, step_slug(step.id))) {
      ++skipped;
    }
  }
  return skipped;
}

std::map<std::string, bool> read_flags(platform::FileSystem& fs, const platform::Path& run_dir,
                                       const RunLimits& limits) {
  std::map<std::string, bool> flags;
  const auto resolved =
      detail::read_json_file(fs, run_dir / "resolved.json", limits.run_json_bytes, limits.json_depth, codes::kRunLimit);
  if (!resolved || !resolved.value().is_object()) {
    return flags;
  }
  for (const auto& item : resolved.value().items()) {
    if (item.value().is_boolean()) {
      flags.emplace(item.key(), item.value().get<bool>());
    }
  }
  return flags;
}

std::uint64_t size_or_zero(platform::FileSystem& fs, const platform::Path& path) {
  const auto size = fs.size(path);
  return size ? size.value() : 0;
}

StepDirInfo step_info(platform::FileSystem& fs, const platform::Path& dir, int ordinal, std::string slug) {
  StepDirInfo info{ordinal, std::move(slug), dir.filename().string(), false, false};
  info.finished = fs.exists(dir / "state_out.json");
  info.started = info.finished || fs.exists(dir / "state_in.json") || fs.exists(dir / "config.json");
  return info;
}

std::size_t count_newlines(std::string_view text) {
  return static_cast<std::size_t>(std::count(text.begin(), text.end(), '\n'));
}

}  // namespace

std::optional<StepList> parse_step_list(std::string_view text, std::string_view flow) {
  auto parsed = detail::parse_json(text, 16, codes::kRunLimit, "step list");
  if (!parsed || !parsed.value().is_object()) {
    return std::nullopt;
  }
  const Json& root = parsed.value();
  const auto flows = root.find("flows");
  if (flows == root.end() || !flows->is_object() || !flows->contains(flow)) {
    return std::nullopt;
  }
  const Json& steps = (*flows)[std::string{flow}]["steps"];
  if (!steps.is_array()) {
    return std::nullopt;
  }
  StepList list{detail::string_member(root, "version"), std::string{flow}, {}};
  for (const Json& step : steps) {
    if (auto entry = entry_from(step)) {
      list.steps.push_back(std::move(*entry));
    }
  }
  return list;
}

const StepList* bundled_steps(std::string_view version, std::string_view flow) {
  static std::mutex mutex;
  static std::map<std::string, std::unique_ptr<StepList>, std::less<>> cache;
  const std::string key = std::string{version} + "\n" + std::string{flow};
  std::lock_guard lock{mutex};
  if (const auto it = cache.find(key); it != cache.end()) {
    return it->second.get();
  }
  const std::string_view text = detail::bundled_step_list_text(version);
  std::unique_ptr<StepList> list;
  if (!text.empty()) {
    if (auto parsed = parse_step_list(text, flow)) {
      list = std::make_unique<StepList>(std::move(*parsed));
    }
  }
  return cache.emplace(key, std::move(list)).first->second.get();
}

std::string step_slug(std::string_view id) {
  std::string out;
  bool pending_dash = false;
  for (const char c : id) {
    if (c == ' ' || c == '.') {
      pending_dash = true;
      continue;
    }
    if (!slug_char(c)) {
      continue;  // removed; a run of spaces and dots continues across it
    }
    if (pending_dash) {
      out += '-';
      pending_dash = false;
    }
    out += static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
  }
  if (pending_dash) {
    out += '-';
  }
  return out;
}

std::optional<std::pair<int, std::string>> parse_step_dir(std::string_view name) {
  std::size_t i = 0;
  int ordinal = 0;
  while (i < name.size() && i < 6 && std::isdigit(static_cast<unsigned char>(name[i])) != 0) {
    ordinal = ordinal * 10 + (name[i] - '0');
    ++i;
  }
  if (i == 0 || i >= name.size() || name[i] != '-' || i + 1 == name.size()) {
    return std::nullopt;
  }
  return std::make_pair(ordinal, std::string{name.substr(i + 1)});
}

diag::Outcome<RunDirSnapshot> take_snapshot(platform::FileSystem& fs, const platform::Path& run_dir,
                                            const RunLimits& limits, bool read_flags_now) {
  RunDirSnapshot snap;
  const auto entries = fs.list(run_dir);
  if (!entries) {
    return snap;  // not created yet: nothing to show
  }
  for (const platform::Path& entry : entries.value()) {
    const auto step = parse_step_dir(entry.filename().string());
    if (!step) {
      continue;
    }
    if (snap.steps.size() >= limits.step_dirs) {
      return detail::limit_reached(run_dir.string(), "step directories", limits.step_dirs);
    }
    snap.steps.push_back(step_info(fs, entry, step->first, step->second));
  }
  std::stable_sort(snap.steps.begin(), snap.steps.end(),
                   [](const StepDirInfo& a, const StepDirInfo& b) { return a.ordinal < b.ordinal; });
  snap.has_final_metrics = fs.exists(run_dir / "final" / "metrics.json");
  snap.has_final = snap.has_final_metrics || fs.exists(run_dir / "final");
  snap.error_log_bytes = size_or_zero(fs, run_dir / "error.log");
  snap.warning_log_bytes = size_or_zero(fs, run_dir / "warning.log");
  snap.flow_log_bytes = size_or_zero(fs, run_dir / "flow.log");
  if (read_flags_now) {
    snap.flags = read_flags(fs, run_dir, limits);
  }
  return snap;
}

RunProgress read_progress(const RunDirSnapshot& snapshot, const StepList* steps, const StepRestriction& restriction) {
  RunProgress p;
  for (const StepDirInfo& s : snapshot.steps) {
    p.finished += s.finished ? 1 : 0;
  }
  if (!snapshot.steps.empty()) {
    p.current_ordinal = snapshot.steps.back().ordinal;
    p.current_slug = snapshot.steps.back().slug;
  }
  if (steps == nullptr || steps->steps.empty()) {
    return p;  // untested version or unknown flow: indeterminate (Q-DIGITAL-21)
  }
  for (const StepEntry& e : steps->steps) {
    if (step_slug(e.id) == p.current_slug) {
      p.current_id = e.id;
    }
  }
  const auto [first, last] = restricted_range(*steps, restriction);
  p.total = last >= first ? last - first + 1 : 0;
  p.skipped = skipped_steps(snapshot, *steps, first, last, restriction);
  if (*p.total > 0) {
    p.fraction = std::min(1.0, static_cast<double>(p.finished + p.skipped) / static_cast<double>(*p.total));
  }
  return p;
}

RunWatcher::RunWatcher(platform::FileSystem& fs, Pacer& pacer, platform::Path run_dir, const StepList* steps,
                       StepRestriction restriction, RunLimits limits)
    : fs_(fs), pacer_(pacer), run_dir_(std::move(run_dir)), steps_(steps), restriction_(std::move(restriction)),
      limits_(limits) {}

WatchUpdate RunWatcher::poll() {
  WatchUpdate update;
  auto snap = take_snapshot(fs_, run_dir_, limits_, !flags_read_);
  if (!snap) {
    update.notes.push_back(snap.error());
    return update;
  }
  if (!flags_read_ && fs_.exists(run_dir_ / "resolved.json")) {
    flags_ = snap.value().flags;
    flags_read_ = true;
  }
  snap.value().flags = flags_;
  update.progress = read_progress(snap.value(), steps_, restriction_);
  if (update.progress.current_ordinal != seen_ordinal_) {
    seen_ordinal_ = update.progress.current_ordinal;
    seen_at_ = pacer_.now();
  }
  update.step_elapsed = std::chrono::duration_cast<std::chrono::milliseconds>(pacer_.now() - seen_at_);
  update_tail(update);
  count_lines(run_dir_ / "warning.log", warning_offset_, warnings_);
  count_lines(run_dir_ / "error.log", error_offset_, errors_);
  update.warnings = warnings_;
  update.errors = errors_;
  read_metrics(update, snap.value());
  return update;
}

void RunWatcher::count_lines(const platform::Path& path, std::uint64_t& offset, std::size_t& lines) {
  const std::uint64_t size = size_or_zero(fs_, path);
  if (size < offset) {
    offset = 0;  // truncated or replaced: count again
    lines = 0;
  }
  if (size == offset) {
    return;
  }
  // FileSystem reads from the start only; the prefix already counted is skipped.
  const auto text = fs_.read_at_most(path, to_size(size));
  if (text && text.value().size() > offset) {
    lines += count_newlines(std::string_view{text.value()}.substr(to_size(offset)));
    offset = text.value().size();
  }
}

void RunWatcher::update_tail(WatchUpdate& update) {
  const platform::Path path = run_dir_ / "flow.log";
  const std::uint64_t size = size_or_zero(fs_, path);
  if (size < flow_offset_) {
    flow_offset_ = 0;
    tail_.clear();
  }
  if (size > flow_offset_) {
    const auto text = fs_.read_at_most(path, to_size(size));
    if (text && text.value().size() > flow_offset_) {
      tail_ += std::string_view{text.value()}.substr(to_size(flow_offset_));
      flow_offset_ = text.value().size();
    }
  }
  if (tail_.size() > limits_.log_tail_bytes) {
    tail_.erase(0, tail_.size() - to_size(limits_.log_tail_bytes));
  }
  update.log_tail = tail_;
}

void RunWatcher::read_metrics(WatchUpdate& update, const RunDirSnapshot& snapshot) {
  const auto newest = std::find_if(snapshot.steps.rbegin(), snapshot.steps.rend(),
                                   [](const StepDirInfo& s) { return s.finished; });
  if (newest != snapshot.steps.rend() && newest->ordinal != metrics_ordinal_) {
    metrics_ordinal_ = newest->ordinal;
    metrics_.clear();
    const platform::Path path = run_dir_ / newest->name / "state_out.json";
    const auto text = fs_.read_at_most(path, to_size(limits_.run_json_bytes) + 1);
    if (!text) {
      update.notes.push_back(text.error());
      update.metrics = metrics_;
      return;
    }
    // The results scanner reads Python's NaN and Infinity as numbers without
    // a value (Q-DIGITAL-80); nlohmann refuses them.
    results::ResultLimits read_limits;
    read_limits.run_json_bytes = limits_.run_json_bytes;
    read_limits.run_json_depth = limits_.json_depth;
    read_limits.metrics = limits_.metrics;
    results::Metrics read = results::read_state_metrics(text.value(), read_limits);
    for (results::Metric& m : read.items) {
      metrics_.emplace_back(std::move(m.name), m.kind == results::MetricKind::string
                                                   ? detail::compact(detail::Json(m.text))
                                                   : std::move(m.text));
    }
    for (diag::Diagnostic& d : read.diagnostics) {
      update.notes.push_back(std::move(d));
    }
  }
  update.metrics = metrics_;
}

}  // namespace hefesto::digital::run
