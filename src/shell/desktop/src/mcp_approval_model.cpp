// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The approval card's model (mcp_approval_model.hpp). Owner: SHELL.

#include "hefesto/shell/mcp_approval_model.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <limits>

#include "hefesto/mcp/json/json.hpp"

namespace hefesto::shell::mcp {

namespace {

using hefesto::mcp::Json;

constexpr std::size_t kMaxSummary = 160;
constexpr std::chrono::seconds kWarnLeft{10};

/// A number as short text: at most 4 decimals, trailing zeros dropped.
std::string short_number(double v) {
  std::array<char, 64> buf{};
  std::snprintf(buf.data(), buf.size(), "%.4f", v);
  std::string s{buf.data()};
  while (!s.empty() && s.back() == '0') s.pop_back();
  if (!s.empty() && s.back() == '.') s.pop_back();
  return s == "-0" ? std::string{"0"} : s;
}

/// A coordinate as the client wrote it: number text or a unit string.
std::string coordinate_text(const Json& v) {
  if (v.is_string()) return v.get<std::string>();
  if (const auto d = hefesto::mcp::number_as_double(v)) return short_number(*d);
  return "?";
}

/// A string member, cut to 40 bytes.
std::optional<std::string> string_member(const Json& args, std::string_view key) {
  const auto it = args.find(std::string{key});
  if (it == args.end() || !it->is_string()) return std::nullopt;
  std::string s = it->get<std::string>();
  if (s.size() > 40) s = s.substr(0, 39) + "…";
  return s;
}

/// `[x0,y0,x1,y1]` as numbers; nullopt when any is a unit string.
std::optional<std::array<double, 4>> numeric_rect(const Json& r) {
  if (!r.is_array() || r.size() != 4) return std::nullopt;
  std::array<double, 4> out{};
  for (std::size_t i = 0; i < 4; ++i) {
    const auto d = hefesto::mcp::number_as_double(r[i]);
    if (!d) return std::nullopt;
    out[i] = *d;
  }
  return out;
}

std::string region_text(const std::array<double, 4>& r) {
  return "(" + short_number(std::min(r[0], r[2])) + ", " + short_number(std::min(r[1], r[3])) + ")–(" +
         short_number(std::max(r[0], r[2])) + ", " + short_number(std::max(r[1], r[3])) + ") µm";
}

/// One rectangle as the client wrote it.
std::string rect_text(const Json& r) {
  if (const auto n = numeric_rect(r)) return region_text(*n);
  if (!r.is_array()) return "?";
  std::string s = "(";
  for (std::size_t i = 0; i < r.size() && i < 4; ++i) s += (i == 0 ? "" : i == 2 ? ")–(" : ", ") + coordinate_text(r[i]);
  return s + ")";
}

/// "3 rectangles in (0, 0)–(1.5, 2) µm" (the region only when every value is a number).
std::string rects_text(const Json& rects) {
  const std::size_t n = rects.size();
  std::string s = std::to_string(n) + (n == 1 ? " rectangle" : " rectangles");
  std::array<double, 4> u{std::numeric_limits<double>::max(), std::numeric_limits<double>::max(),
                          std::numeric_limits<double>::lowest(), std::numeric_limits<double>::lowest()};
  for (const Json& r : rects) {
    const auto v = numeric_rect(r);
    if (!v) return s;
    u = {std::min({u[0], (*v)[0], (*v)[2]}), std::min({u[1], (*v)[1], (*v)[3]}),
         std::max({u[2], (*v)[0], (*v)[2]}), std::max({u[3], (*v)[1], (*v)[3]})};
  }
  return n == 0 ? s : s + " in " + region_text(u);
}

std::string layers_text(const Json& layers) {
  if (layers.is_string()) return layers.get<std::string>();
  std::string s;
  for (const Json& l : layers) {
    if (l.is_string()) s += (s.empty() ? "" : ", ") + l.get<std::string>();
  }
  return s;
}

void add(std::vector<std::string>& parts, std::string part) {
  if (!part.empty()) parts.push_back(std::move(part));
}

/// The geometry parts: rectangles, a rectangle or region, a point.
void geometry_parts(const Json& args, std::vector<std::string>& parts) {
  if (const auto it = args.find("rects"); it != args.end() && it->is_array()) add(parts, rects_text(*it));
  for (const char* key : {"rect", "region"}) {
    if (const auto it = args.find(key); it != args.end()) add(parts, std::string{key} + " " + rect_text(*it));
  }
  for (const char* key : {"at", "by", "to"}) {
    if (const auto it = args.find(key); it != args.end() && it->is_array() && it->size() == 2) {
      add(parts, std::string{key} + " (" + coordinate_text((*it)[0]) + ", " + coordinate_text((*it)[1]) + ")");
    }
  }
}

}  // namespace

std::string_view approval_label_text(ApprovalLabel label) noexcept {
  switch (label) {
    case ApprovalLabel::allowed_once: return "allowed once";
    case ApprovalLabel::allowed_for_connection: return "allowed for this connection";
    case ApprovalLabel::denied: return "denied";
    case ApprovalLabel::timed_out: return "timed out";
    case ApprovalLabel::without_asking: return "without asking";
    case ApprovalLabel::not_asked: return "not asked";
  }
  return "not asked";
}

hefesto::mcp::Decision decision_of(ApprovalLabel label) noexcept {
  if (label == ApprovalLabel::denied) return hefesto::mcp::Decision::deny;
  if (label == ApprovalLabel::timed_out) return hefesto::mcp::Decision::timeout;
  return hefesto::mcp::Decision::allow;
}

namespace {

/// The named parts: cell, instance, ..., then the layers.
void named_parts(const Json& args, std::vector<std::string>& parts) {
  for (const char* key : {"cell", "instance", "child", "block", "label", "text", "path", "netlist", "analysis"}) {
    if (const auto s = string_member(args, key)) add(parts, std::string{key} + " " + *s);
  }
  for (const char* key : {"layer", "layers"}) {
    if (const auto it = args.find(key); it != args.end()) add(parts, layers_text(*it));
  }
}

}  // namespace

std::string approval_summary(std::string_view tool, const Json& arguments) {
  std::vector<std::string> parts;
  if (arguments.is_object()) {
    named_parts(arguments, parts);
    geometry_parts(arguments, parts);
    if (const auto it = arguments.find("steps"); it != arguments.end()) add(parts, coordinate_text(*it) + " steps");
  }
  std::string s;
  for (const std::string& p : parts) s += (s.empty() ? "" : " · ") + p;
  if (s.empty()) s = std::string{tool} + " (no arguments)";
  if (s.size() > kMaxSummary) s = s.substr(0, kMaxSummary - 3) + "…";
  return s;
}

std::string countdown_text(std::chrono::seconds left) {
  const long long total = std::max<long long>(0, left.count());
  std::array<char, 32> buf{};
  std::snprintf(buf.data(), buf.size(), "%lld:%02lld", total / 60, total % 60);
  return std::string{buf.data()};
}

McpApprovalModel::Posted McpApprovalModel::post(std::string connection_id, hefesto::mcp::ApprovalRequest request,
                                                time_point now, std::chrono::seconds timeout) {
  const std::lock_guard lock{mutex_};
  Posted posted{next_ticket_++, std::nullopt};
  if (without_asking_) {
    posted.immediate = ApprovalLabel::without_asking;
  } else if (standing_.contains(std::pair{connection_id, request.tool})) {
    posted.immediate = ApprovalLabel::allowed_for_connection;
  }
  if (posted.immediate) return posted;
  queue_.push_back(Entry{posted.ticket, std::move(connection_id), std::move(request), timeout, now});
  return posted;
}

std::optional<ApprovalLabel> McpApprovalModel::result(std::uint64_t ticket) {
  const std::lock_guard lock{mutex_};
  const auto it = answers_.find(ticket);
  if (it == answers_.end()) return std::nullopt;
  const ApprovalLabel label = it->second;
  answers_.erase(it);
  return label;
}

bool McpApprovalModel::wait(std::uint64_t ticket, std::chrono::milliseconds slice) {
  std::unique_lock lock{mutex_};
  return answered_.wait_for(lock, slice, [&] { return answers_.contains(ticket); });
}

void McpApprovalModel::give_up(std::uint64_t ticket, time_point now) {
  const std::lock_guard lock{mutex_};
  const auto it = std::find_if(queue_.begin(), queue_.end(), [ticket](const Entry& e) { return e.ticket == ticket; });
  if (it == queue_.end()) return;
  const bool front = it == queue_.begin();
  answers_[ticket] = ApprovalLabel::timed_out;
  queue_.erase(it);
  if (front && !queue_.empty()) queue_.front().front_since = now;
  answered_.notify_all();
}

std::optional<ApprovalCardView> McpApprovalModel::view(time_point now) const {
  const std::lock_guard lock{mutex_};
  if (queue_.empty()) return std::nullopt;
  const Entry& e = queue_.front();
  ApprovalCardView v;
  v.title = (e.request.client.empty() ? std::string{"An MCP client"} : e.request.client) + " wants to " +
            e.request.tool;
  v.class_text = std::string{hefesto::mcp::tools::class_name(e.request.cls)};
  v.summary = approval_summary(e.request.tool, e.request.arguments);
  const auto elapsed = std::chrono::duration_cast<std::chrono::seconds>(now - e.front_since);
  v.left = std::max(std::chrono::seconds{0}, e.timeout - elapsed);
  v.countdown = countdown_text(v.left);
  v.countdown_kind = v.left <= kWarnLeft ? StatusKind::warning : StatusKind::info;
  v.waiting = queue_.size() - 1;
  v.waiting_text = v.waiting == 0 ? std::string{} : "+" + std::to_string(v.waiting) + " waiting";
  v.accessible = v.title + ": " + v.summary + ". Denied in " + v.countdown + " without an answer.";
  return v;
}

void McpApprovalModel::answer_front(ApprovalLabel label, time_point now) {
  const Entry& e = queue_.front();
  answers_[e.ticket] = label;
  if (label == ApprovalLabel::allowed_for_connection) standing_.emplace(e.connection_id, e.request.tool);
  queue_.pop_front();
  if (!queue_.empty()) queue_.front().front_since = now;
  answered_.notify_all();
}

bool McpApprovalModel::choose(ApprovalChoice choice, time_point now) {
  const std::lock_guard lock{mutex_};
  if (queue_.empty()) return false;
  const ApprovalLabel label = choice == ApprovalChoice::allow_once            ? ApprovalLabel::allowed_once
                              : choice == ApprovalChoice::allow_for_connection ? ApprovalLabel::allowed_for_connection
                                                                               : ApprovalLabel::denied;
  answer_front(label, now);
  return true;
}

std::size_t McpApprovalModel::expire(time_point now) {
  const std::lock_guard lock{mutex_};
  std::size_t n = 0;
  while (!queue_.empty() && now - queue_.front().front_since >= queue_.front().timeout) {
    // The next card's countdown starts when this one closed, not now.
    answer_front(ApprovalLabel::timed_out, queue_.front().front_since + queue_.front().timeout);
    ++n;
  }
  return n;
}

std::size_t McpApprovalModel::pending() const {
  const std::lock_guard lock{mutex_};
  return queue_.size();
}

void McpApprovalModel::forget_connection(std::string_view connection_id, time_point now) {
  const std::lock_guard lock{mutex_};
  std::erase_if(standing_, [connection_id](const auto& grant) { return grant.first == connection_id; });
  const bool front_gone = !queue_.empty() && queue_.front().connection_id == connection_id;
  for (const Entry& e : queue_) {
    if (e.connection_id == connection_id) answers_[e.ticket] = ApprovalLabel::denied;
  }
  std::erase_if(queue_, [connection_id](const Entry& e) { return e.connection_id == connection_id; });
  if (front_gone && !queue_.empty()) queue_.front().front_since = now;
  answered_.notify_all();
}

void McpApprovalModel::set_approve_without_asking(bool on) {
  const std::lock_guard lock{mutex_};
  without_asking_ = on;
}

}  // namespace hefesto::shell::mcp
