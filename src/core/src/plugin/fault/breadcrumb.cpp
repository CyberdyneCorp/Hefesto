// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Crash breadcrumbs (see fault/breadcrumb.hpp). Owner: FAULT
// (openspec/changes/m13-plugins design D15, Q-PLUGIN-21).

#include "hefesto/plugin/fault/breadcrumb.hpp"

#include <algorithm>
#include <bit>
#include <cstring>
#include <mutex>
#include <utility>

#include "hefesto/plugin/fault/codes.hpp"

namespace hefesto::plugin::fault {

namespace {

// Header: magic "HFBC", layout, clean byte.
constexpr std::array<std::byte, 4> kMagic{std::byte{'H'}, std::byte{'F'}, std::byte{'B'}, std::byte{'C'}};
constexpr std::byte kLayout{1};
constexpr std::size_t kLayoutOffset = 4;
constexpr std::size_t kCleanOffset = 8;
// Slot: open, kind, id length, version length, sequence, id, version.
constexpr std::size_t kOpenOffset = 0;
constexpr std::size_t kKindOffset = 1;
constexpr std::size_t kIdLengthOffset = 2;
constexpr std::size_t kVersionLengthOffset = 3;
constexpr std::size_t kSequenceOffset = 8;
constexpr std::size_t kIdOffset = 16;
constexpr std::size_t kVersionOffset = kIdOffset + kBreadcrumbIdBytes;
static_assert(kVersionOffset + kBreadcrumbVersionBytes <= kBreadcrumbSlotBytes);
static_assert(kBreadcrumbSlots <= 32);
constexpr std::uint32_t kAllSlots = (1U << kBreadcrumbSlots) - 1U;
constexpr std::size_t kKindCount = 10;

std::span<std::byte> slot_of(std::span<std::byte> span, std::size_t index) {
  return span.subspan(kBreadcrumbHeaderBytes + index * kBreadcrumbSlotBytes, kBreadcrumbSlotBytes);
}

std::span<const std::byte> slot_of(std::span<const std::byte> span, std::size_t index) {
  return span.subspan(kBreadcrumbHeaderBytes + index * kBreadcrumbSlotBytes, kBreadcrumbSlotBytes);
}

std::string text_at(std::span<const std::byte> slot, std::size_t offset, std::size_t length) {
  std::string out(length, '\0');
  std::memcpy(out.data(), slot.data() + offset, length);
  return out;
}

// A slot's record, when it is open and well formed.
std::optional<BreadcrumbRecord> read_slot(std::span<const std::byte> slot) {
  const auto kind = std::to_integer<std::size_t>(slot[kKindOffset]);
  const auto id_length = std::to_integer<std::size_t>(slot[kIdLengthOffset]);
  const auto version_length = std::to_integer<std::size_t>(slot[kVersionLengthOffset]);
  if (slot[kOpenOffset] != std::byte{1} || kind >= kKindCount || id_length == 0 || id_length > kBreadcrumbIdBytes ||
      version_length > kBreadcrumbVersionBytes) {
    return std::nullopt;
  }
  BreadcrumbRecord record;
  std::memcpy(&record.sequence, slot.data() + kSequenceOffset, sizeof record.sequence);
  record.id = text_at(slot, kIdOffset, id_length);
  record.version = text_at(slot, kVersionOffset, version_length);
  record.kind = std::string{callback_kind_name(static_cast<CallbackKind>(kind))};
  return record;
}

std::mutex& last_mutex() {
  static std::mutex mutex;
  return mutex;
}

std::optional<BreadcrumbRecord>& last_record() {
  static std::optional<BreadcrumbRecord> record;
  return record;
}

}  // namespace

std::string_view callback_kind_name(CallbackKind kind) noexcept {
  switch (kind) {
    case CallbackKind::init: return "init";
    case CallbackKind::shutdown: return "shutdown";
    case CallbackKind::command: return "command";
    case CallbackKind::importer: return "importer";
    case CallbackKind::exporter: return "exporter";
    case CallbackKind::task: return "task";
    case CallbackKind::panel: return "panel";
    case CallbackKind::overlay: return "overlay";
    case CallbackKind::check: return "check";
    case CallbackKind::script: return "script";
  }
  return "command";
}

namespace {

std::byte* usable(std::span<std::byte> span) noexcept {
  return span.size() >= kBreadcrumbBytes ? span.data() : nullptr;
}

void start_in(std::span<std::byte> span) noexcept {
  std::fill(span.begin(), span.end(), std::byte{0});
  std::copy(kMagic.begin(), kMagic.end(), span.begin());
  span[kLayoutOffset] = kLayout;
}

}  // namespace

Breadcrumb::Breadcrumb(std::span<std::byte> span) noexcept : base_(usable(span)) {}

std::span<std::byte> Breadcrumb::span() const noexcept {
  std::byte* base = base_.load(std::memory_order_acquire);
  return base != nullptr ? std::span<std::byte>{base, kBreadcrumbBytes} : std::span<std::byte>{};
}

void Breadcrumb::start_session() noexcept {
  if (const auto span_now = span(); !span_now.empty()) {
    start_in(span_now);
  }
}

void Breadcrumb::rebind(std::span<std::byte> span) noexcept {
  std::byte* base = usable(span);
  if (base == nullptr) {
    return;
  }
  start_in({base, kBreadcrumbBytes});
  base_.store(base, std::memory_order_release);  // the new span is started before a writer sees it
}

void Breadcrumb::mark_clean() noexcept {
  if (const auto span_now = span(); !span_now.empty()) {
    span_now[kCleanOffset] = std::byte{1};
  }
}

Breadcrumb::Ticket Breadcrumb::open(std::string_view id, std::string_view version, CallbackKind kind) noexcept {
  const std::span<std::byte> span_now = span();
  if (span_now.empty()) {
    return kNone;
  }
  std::uint32_t claimed = claimed_.load(std::memory_order_relaxed);
  std::uint32_t bit = 0;
  do {
    const std::uint32_t free = ~claimed & kAllSlots;
    if (free == 0) {
      return kNone;
    }
    bit = static_cast<std::uint32_t>(std::countr_zero(free));
  } while (!claimed_.compare_exchange_weak(claimed, claimed | (1U << bit), std::memory_order_acquire,
                                          std::memory_order_relaxed));
  const std::span<std::byte> slot = slot_of(span_now, bit);
  const std::size_t id_length = std::min(id.size(), kBreadcrumbIdBytes);
  const std::size_t version_length = std::min(version.size(), kBreadcrumbVersionBytes);
  const std::uint64_t sequence = sequence_.fetch_add(1, std::memory_order_relaxed) + 1;
  slot[kOpenOffset] = std::byte{0};
  slot[kKindOffset] = static_cast<std::byte>(kind);
  slot[kIdLengthOffset] = static_cast<std::byte>(id_length);
  slot[kVersionLengthOffset] = static_cast<std::byte>(version_length);
  std::memcpy(slot.data() + kSequenceOffset, &sequence, sizeof sequence);
  std::memcpy(slot.data() + kIdOffset, id.data(), id_length);
  std::memcpy(slot.data() + kVersionOffset, version.data(), version_length);
  std::atomic_thread_fence(std::memory_order_release);  // the record before its open byte
  slot[kOpenOffset] = std::byte{1};
  return bit;
}

void Breadcrumb::close(Ticket ticket) noexcept {
  if (ticket >= kBreadcrumbSlots) {
    return;
  }
  if (const auto span_now = span(); !span_now.empty()) {
    slot_of(span_now, ticket)[kOpenOffset] = std::byte{0};
  }
  claimed_.fetch_and(~(1U << ticket), std::memory_order_release);
}

std::optional<BreadcrumbRecord> Breadcrumb::read_open(std::span<const std::byte> span) {
  if (span.size() < kBreadcrumbBytes || !std::equal(kMagic.begin(), kMagic.end(), span.begin()) ||
      span[kLayoutOffset] != kLayout || span[kCleanOffset] != std::byte{0}) {
    return std::nullopt;
  }
  std::optional<BreadcrumbRecord> latest;
  for (std::size_t i = 0; i < kBreadcrumbSlots; ++i) {
    auto record = read_slot(slot_of(span, i));
    if (record && (!latest || record->sequence > latest->sequence)) {
      latest = std::move(record);
    }
  }
  return latest;
}

std::optional<BreadcrumbRecord> check_previous_session(BreadcrumbStore& store) {
  auto record = Breadcrumb::read_open(store.bytes());
  const std::scoped_lock lock{last_mutex()};
  last_record() = record;
  return record;
}

hefesto::diag::Diagnostic previous_session_warning(const BreadcrumbRecord& record) {
  return hefesto::diag::make(codes::kPreviousSession,
                             "the previous session ended during a call into " + record.id + " " + record.version +
                                 " (" + record.kind + " callback); start with --safe-mode, or run `plugin disable " +
                                 record.id + "`, to start without it");
}

}  // namespace hefesto::plugin::fault

namespace hefesto::plugin {

std::optional<fault::BreadcrumbRecord> last_breadcrumb() {
  const std::scoped_lock lock{fault::last_mutex()};
  return fault::last_record();
}

}  // namespace hefesto::plugin
