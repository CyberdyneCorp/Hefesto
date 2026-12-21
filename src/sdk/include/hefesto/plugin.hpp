// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// hefesto/plugin.hpp: the header-only C++20 layer over the C ABI hefesto/plugin.h (capability plugin-api,
// Requirement "Header-only C++20 wrapper"; capability plugin-sdk, Requirement "Header guarantees";
// openspec/changes/m13-plugins design D6, Q-PLUGIN-1).
//
//   class Hello final : public hf::Plugin {
//    public:
//     Hello() : hf::Plugin("hellocpp") {}
//     hf::Result<void> init(hf::Host& host) override {
//       return add(host, hf::CommandBuilder("greet").arg_string("name").handler(
//                            [](hf::Host&, const hf::Call& call) -> hf::Result<hf::Value> {
//                              return hf::Value("hi " + std::string(call.string("name")));
//                            }));
//     }
//   };
//   HF_PLUGIN(Hello)
//
// Guarantees:
//   - Depends only on hefesto/plugin.h and the C++20 standard library; needs no RTTI.
//   - Everything is inline or a template, and the whole hf namespace has hidden visibility (a pragma below),
//     so no wrapper symbol is exported whatever the compiler flags: plugins built with different compilers or
//     standard libraries load into one host. HF_PLUGIN exports exactly hf_plugin_entry (or
//     hf_plugin_entry_<prefix> under -DHF_BUILTIN_PREFIX=<prefix>, Q-PLUGIN-26).
//   - Handles are move-only RAII types released in their destructors; strings are std::string_view and
//     arrays std::span; fallible calls return hf::Result<T> instead of throwing.
//   - Every callback trampoline is noexcept. With exceptions enabled (__cpp_exceptions), an exception that
//     escapes a plugin callback becomes HF_E_INTERNAL plus one error diagnostic whose text is what()
//     (code <PREFIX>-EXCEPTION-001); with exceptions disabled that conversion is compiled out.
//
// The C ABI is the compatibility contract; this wrapper may change between SDK releases as long as it keeps
// compiling against the same C ABI version. Owner: SDK (openspec/changes/m13-plugins design D3).

#ifndef HEFESTO_PLUGIN_HPP
#define HEFESTO_PLUGIN_HPP

#include "hefesto/plugin.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <functional>
#include <iterator>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>

#if defined(__cpp_exceptions)
#include <exception>
#define HF_HPP_EXCEPTIONS 1
#else
#define HF_HPP_EXCEPTIONS 0
#endif

#if defined(__GNUC__) || defined(__clang__)
#pragma GCC visibility push(hidden)
#endif

namespace hf {

// ---- statuses, strings, diagnostics ---------------------------------------------------------------------

// The hf_status codes of plugin.h. Any int32_t converts with static_cast (HF_OK and the negative codes are
// the documented set; the host treats others as faults).
enum class Status : std::int32_t {
  ok = HF_OK,
  invalid_arg = HF_E_INVALID_ARG,
  internal = HF_E_INTERNAL,
  state = HF_E_STATE,
  undeclared = HF_E_UNDECLARED,
  permission = HF_E_PERMISSION,
  wrong_thread = HF_E_WRONG_THREAD,
  recursion = HF_E_RECURSION,
  limit = HF_E_LIMIT,
  not_found = HF_E_NOT_FOUND,
  cancelled = HF_E_CANCELLED,
  unsupported = HF_E_UNSUPPORTED,
  io = HF_E_IO,
};

inline constexpr hf_status to_c(Status s) noexcept { return static_cast<hf_status>(s); }
inline constexpr Status from_c(hf_status s) noexcept { return static_cast<Status>(s); }

// No casts between size_t and uint64_t: they are one type on LP64 Linux
// (GCC -Wuseless-cast) and both 64-bit on every supported target.
inline hf_str str(std::string_view s) noexcept {
  const std::uint64_t len = s.size();
  return hf_str{s.data(), len};
}
inline std::string_view view(hf_str s) noexcept {
  const std::size_t len = s.len;
  return s.data == nullptr ? std::string_view{} : std::string_view{s.data, len};
}

enum class Severity : std::int32_t { info = HF_SEVERITY_INFO, warning = HF_SEVERITY_WARNING, error = HF_SEVERITY_ERROR };

// A diagnostic the plugin attaches to a result; the host sets the origin (plugin:<id>@<version>).
struct Diagnostic {
  Severity severity = Severity::error;
  std::string code;  // <PREFIX>-<WORD>-<nnn> (Requirement "Diagnostics from plugins")
  std::string text;
};

// ---- Result<T> ------------------------------------------------------------------------------------------

// A value, or a status with diagnostics. Never throws; value() on an error result is a precondition
// violation (checked by the caller with ok()).
template <class T>
class Result {
 public:
  Result(T value) : value_(std::move(value)) {}  // NOLINT(google-explicit-constructor): implicit success
  Result(Status status, std::vector<Diagnostic> diagnostics = {})  // NOLINT(google-explicit-constructor)
      : status_(status == Status::ok ? Status::internal : status), diagnostics_(std::move(diagnostics)) {}

  static Result error(Status status, std::string code, std::string text) {
    return Result(status, {Diagnostic{Severity::error, std::move(code), std::move(text)}});
  }

  [[nodiscard]] bool ok() const noexcept { return value_.has_value(); }
  explicit operator bool() const noexcept { return ok(); }
  [[nodiscard]] Status status() const noexcept { return ok() ? Status::ok : status_; }
  [[nodiscard]] T& value() & noexcept { return *value_; }
  [[nodiscard]] const T& value() const& noexcept { return *value_; }
  [[nodiscard]] T&& value() && noexcept { return std::move(*value_); }
  [[nodiscard]] const std::vector<Diagnostic>& diagnostics() const noexcept { return diagnostics_; }
  Result& with(Diagnostic diagnostic) {
    diagnostics_.push_back(std::move(diagnostic));
    return *this;
  }

 private:
  std::optional<T> value_;
  Status status_ = Status::ok;
  std::vector<Diagnostic> diagnostics_;
};

template <>
class Result<void> {
 public:
  Result() = default;
  Result(Status status, std::vector<Diagnostic> diagnostics = {})  // NOLINT(google-explicit-constructor)
      : status_(status), diagnostics_(std::move(diagnostics)) {}

  static Result error(Status status, std::string code, std::string text) {
    return Result(status == Status::ok ? Status::internal : status,
                  {Diagnostic{Severity::error, std::move(code), std::move(text)}});
  }

  [[nodiscard]] bool ok() const noexcept { return status_ == Status::ok; }
  explicit operator bool() const noexcept { return ok(); }
  [[nodiscard]] Status status() const noexcept { return status_; }
  [[nodiscard]] const std::vector<Diagnostic>& diagnostics() const noexcept { return diagnostics_; }
  Result& with(Diagnostic diagnostic) {
    diagnostics_.push_back(std::move(diagnostic));
    return *this;
  }

 private:
  Status status_ = Status::ok;
  std::vector<Diagnostic> diagnostics_;
};

// ---- values ---------------------------------------------------------------------------------------------

// A command result: none, int, double, string, bool or a list of these (Requirement "Plugin commands in the
// command API"). Converted to an hf_value tree whose memory the plugin owns until the host releases it.
class Value {
 public:
  using List = std::vector<Value>;
  Value() = default;
  Value(std::int64_t i) : data_(i) {}           // NOLINT(google-explicit-constructor)
  Value(int i) : data_(std::int64_t{i}) {}      // NOLINT(google-explicit-constructor)
  Value(double d) : data_(d) {}                 // NOLINT(google-explicit-constructor)
  Value(bool b) : data_(b) {}                   // NOLINT(google-explicit-constructor)
  Value(std::string s) : data_(std::move(s)) {} // NOLINT(google-explicit-constructor)
  Value(const char* s) : data_(std::string(s)) {}  // NOLINT(google-explicit-constructor)
  Value(List items) : data_(std::move(items)) {}   // NOLINT(google-explicit-constructor)

  [[nodiscard]] std::int32_t kind() const noexcept {
    static constexpr std::array<std::int32_t, 6> kinds{HF_VALUE_NONE, HF_VALUE_INT,  HF_VALUE_DOUBLE,
                                                       HF_VALUE_STRING, HF_VALUE_BOOL, HF_VALUE_LIST};
    return kinds[data_.index()];
  }
  template <class T>
  [[nodiscard]] const T* get() const noexcept {
    return std::get_if<T>(&data_);
  }

 private:
  std::variant<std::monostate, std::int64_t, double, std::string, bool, List> data_;
};

namespace detail {

// The hf_value tree of a Value, kept alive until the host calls the plugin's release with it.
class OwnedValue {
 public:
  explicit OwnedValue(const Value& value) { root_ = fill(value); }
  [[nodiscard]] const hf_value& root() const noexcept { return root_; }

 private:
  hf_value fill(const Value& value) {
    hf_value out{};
    out.struct_size = sizeof(hf_value);
    out.kind = value.kind();
    if (const auto* i = value.get<std::int64_t>()) out.i = *i;
    if (const auto* b = value.get<bool>()) out.i = *b ? 1 : 0;
    if (const auto* d = value.get<double>()) out.d = *d;
    if (const auto* s = value.get<std::string>()) out.s = str(*strings_.emplace_back(std::make_unique<std::string>(*s)));
    if (const auto* list = value.get<Value::List>()) fill_list(*list, out);
    return out;
  }
  void fill_list(const Value::List& list, hf_value& out) {
    auto& items = lists_.emplace_back(std::make_unique<std::vector<hf_value>>());
    items->reserve(list.size());
    for (const Value& item : list) items->push_back(fill(item));
    out.items = items->data();
    out.count = items->size();
  }

  hf_value root_{};
  std::vector<std::unique_ptr<std::string>> strings_;
  std::vector<std::unique_ptr<std::vector<hf_value>>> lists_;
};

inline hf_diagnostic to_c(const Diagnostic& d) noexcept {
  hf_diagnostic out{};
  out.struct_size = sizeof(hf_diagnostic);
  out.severity = static_cast<std::int32_t>(d.severity);
  out.code = str(d.code);
  out.text = str(d.text);
  return out;
}

inline std::string upper(std::string_view s) {
  std::string out(s);
  for (char& c : out) {
    if (c >= 'a' && c <= 'z') c = static_cast<char>(c - 'a' + 'A');
  }
  return out;
}

}  // namespace detail

// ---- arguments ------------------------------------------------------------------------------------------

// The arguments of one call, in schema order with defaults applied (the host validated them, so a getter of
// the declared type always succeeds). Lookup by name uses the schema of the command.
class Call {
 public:
  Call(const hf_command_call* call, const std::vector<std::string>* names) noexcept : call_(call), names_(names) {}

  [[nodiscard]] std::size_t size() const noexcept { return call_ == nullptr ? 0 : call_->arg_count; }
  [[nodiscard]] std::string_view command() const noexcept { return call_ == nullptr ? std::string_view{} : view(call_->name); }
  [[nodiscard]] const hf_value* at(std::size_t index) const noexcept {
    return index < size() ? &call_->args[index] : nullptr;
  }
  [[nodiscard]] const hf_value* find(std::string_view name) const noexcept {
    for (std::size_t i = 0; names_ != nullptr && i < names_->size(); ++i) {
      if ((*names_)[i] == name) return at(i);
    }
    return nullptr;
  }
  [[nodiscard]] std::int64_t integer(std::string_view name, std::int64_t fallback = 0) const noexcept {
    const hf_value* v = find(name);
    return v != nullptr && (v->kind == HF_VALUE_INT || v->kind == HF_VALUE_BOOL) ? v->i : fallback;
  }
  [[nodiscard]] double real(std::string_view name, double fallback = 0.0) const noexcept {
    const hf_value* v = find(name);
    if (v == nullptr) return fallback;
    if (v->kind == HF_VALUE_DOUBLE) return v->d;
    return v->kind == HF_VALUE_INT ? static_cast<double>(v->i) : fallback;
  }
  [[nodiscard]] bool boolean(std::string_view name, bool fallback = false) const noexcept {
    const hf_value* v = find(name);
    return v != nullptr && (v->kind == HF_VALUE_BOOL || v->kind == HF_VALUE_INT) ? v->i != 0 : fallback;
  }
  [[nodiscard]] std::string_view string(std::string_view name) const noexcept {
    const hf_value* v = find(name);
    return v != nullptr && v->kind == HF_VALUE_STRING ? view(v->s) : std::string_view{};
  }

 private:
  const hf_command_call* call_;
  const std::vector<std::string>* names_;
};

// ---- streams --------------------------------------------------------------------------------------------

// An importer's input (Q-PLUGIN-15): reading, seeking and the total size. Borrowed from the host.
class IStream {
 public:
  IStream(const hf_host_api* api, hf_ctx ctx, hf_istream stream) noexcept : api_(api), ctx_(ctx), stream_(stream) {}
  // Reads up to buffer.size() bytes; an empty span at the end.
  Result<std::span<std::byte>> read(std::span<std::byte> buffer) {
    std::uint64_t got = 0;
    const hf_status s = api_->istream_read(ctx_, stream_, buffer.data(), buffer.size(), &got);
    if (s != HF_OK) return from_c(s);
    const std::size_t count = got < buffer.size() ? got : buffer.size();
    return buffer.first(count);
  }
  Result<void> seek(std::uint64_t offset) { return from_c(api_->istream_seek(ctx_, stream_, offset)); }
  Result<std::uint64_t> size() {
    std::uint64_t n = 0;
    const hf_status s = api_->istream_size(ctx_, stream_, &n);
    if (s != HF_OK) return from_c(s);
    return n;
  }

 private:
  const hf_host_api* api_;
  hf_ctx ctx_;
  hf_istream stream_;
};

// An exporter's output: writing only (HF_E_LIMIT past plugins.export.maxBytes). Borrowed from the host.
class OStream {
 public:
  OStream(const hf_host_api* api, hf_ctx ctx, hf_ostream stream) noexcept : api_(api), ctx_(ctx), stream_(stream) {}
  Result<void> write(std::string_view bytes) {
    return from_c(api_->ostream_write(ctx_, stream_, bytes.data(), bytes.size()));
  }

 private:
  const hf_host_api* api_;
  hf_ctx ctx_;
  hf_ostream stream_;
};

// ---- snapshots and paint ------------------------------------------------------------------------------

// A paint iterator (Requirement "Snapshot paint enumeration", Q-PLUGIN-28): pulls batches of rectangles into
// the caller's buffer. Move-only; released in the destructor; valid only while its snapshot is.
class PaintIter {
 public:
  PaintIter(const hf_host_api* api, hf_ctx ctx, hf_paint_iter iter) noexcept : api_(api), ctx_(ctx), iter_(iter) {}
  PaintIter(PaintIter&& other) noexcept : api_(other.api_), ctx_(other.ctx_), iter_(std::exchange(other.iter_, nullptr)) {}
  PaintIter& operator=(PaintIter&& other) noexcept {
    if (this != &other) {
      reset();
      api_ = other.api_;
      ctx_ = other.ctx_;
      iter_ = std::exchange(other.iter_, nullptr);
    }
    return *this;
  }
  PaintIter(const PaintIter&) = delete;
  PaintIter& operator=(const PaintIter&) = delete;
  ~PaintIter() { reset(); }

  // The next batch, at most buffer.size() rectangles; empty at the end.
  Result<std::span<hf_rect>> next(std::span<hf_rect> buffer) {
    if (buffer.empty()) return Status::invalid_arg;
    // The host reads the element stride from the first element and writes
    // struct_size into every element it fills.
    buffer.front().struct_size = sizeof(hf_rect);
    std::uint32_t count = 0;
    const auto capacity = static_cast<std::uint32_t>(buffer.size() > UINT32_MAX ? UINT32_MAX : buffer.size());
    const hf_status s = api_->paint_iter_next(ctx_, iter_, buffer.data(), capacity, &count);
    if (s != HF_OK) return from_c(s);
    return buffer.first(count < capacity ? count : capacity);
  }

  // A range over the batches: `for (std::span<hf_rect> batch : iter.batches(buffer))`. Iteration stops at the
  // end or at an error, which status() then reports.
  class Batches {
   public:
    class iterator {
     public:
      using value_type = std::span<hf_rect>;
      using difference_type = std::ptrdiff_t;
      iterator() = default;
      explicit iterator(Batches* owner) : owner_(owner) { advance(); }
      std::span<hf_rect> operator*() const { return current_; }
      iterator& operator++() {
        advance();
        return *this;
      }
      void operator++(int) { advance(); }
      friend bool operator==(const iterator& it, std::default_sentinel_t) { return it.owner_ == nullptr; }

     private:
      void advance() {
        Result<std::span<hf_rect>> r = owner_->iter_->next(owner_->buffer_);
        owner_->status_ = r.status();
        if (!r.ok() || r.value().empty()) {
          owner_ = nullptr;
          return;
        }
        current_ = r.value();
      }
      Batches* owner_ = nullptr;
      std::span<hf_rect> current_;
    };
    Batches(PaintIter* iter, std::span<hf_rect> buffer) : iter_(iter), buffer_(buffer) {}
    iterator begin() { return iterator(this); }
    std::default_sentinel_t end() const { return {}; }
    [[nodiscard]] Status status() const noexcept { return status_; }

   private:
    PaintIter* iter_;
    std::span<hf_rect> buffer_;
    Status status_ = Status::ok;
  };
  Batches batches(std::span<hf_rect> buffer) { return Batches(this, buffer); }

 private:
  void reset() noexcept {
    if (iter_ != nullptr) api_->release(ctx_, iter_);
    iter_ = nullptr;
  }
  const hf_host_api* api_;
  hf_ctx ctx_;
  hf_paint_iter iter_;
};

// A read-only snapshot (Requirement "Layout access"). Move-only; an owning snapshot (Host::snapshot) is
// released in the destructor, a borrowed one (an exporter's) is not.
class Snapshot {
 public:
  Snapshot(const hf_host_api* api, hf_ctx ctx, hf_snapshot snapshot, bool owned) noexcept
      : api_(api), ctx_(ctx), snapshot_(snapshot), owned_(owned) {}
  Snapshot(Snapshot&& other) noexcept
      : api_(other.api_), ctx_(other.ctx_), snapshot_(std::exchange(other.snapshot_, nullptr)), owned_(other.owned_) {}
  Snapshot& operator=(Snapshot&& other) noexcept {
    if (this != &other) {
      reset();
      api_ = other.api_;
      ctx_ = other.ctx_;
      snapshot_ = std::exchange(other.snapshot_, nullptr);
      owned_ = other.owned_;
    }
    return *this;
  }
  Snapshot(const Snapshot&) = delete;
  Snapshot& operator=(const Snapshot&) = delete;
  ~Snapshot() { reset(); }

  [[nodiscard]] hf_snapshot get() const noexcept { return snapshot_; }

  Result<hf_cell> find_cell(std::string_view name) const {
    hf_cell cell = nullptr;
    const hf_status s = api_->snapshot_cell_find(ctx_, snapshot_, str(name), &cell);
    if (s != HF_OK) return from_c(s);
    return cell;
  }
  // Paint of one layer type in the cell's own paint, clipped to `clip` when given.
  Result<PaintIter> paint(hf_cell cell, std::string_view layer, const hf_rect* clip = nullptr) const {
    hf_paint_iter iter = nullptr;
    const hf_status s = api_->snapshot_paint_begin(ctx_, snapshot_, cell, str(layer), clip, &iter);
    if (s != HF_OK) return from_c(s);
    return PaintIter(api_, ctx_, iter);
  }
  // A LIST query (snapshot_tech, _cell_info, _children, _labels, _properties, _selection): `visit` sees the
  // borrowed hf_value before the host buffer is released.
  template <class Visit>
  Result<void> tech(Visit&& visit) const {
    hf_value out{};
    hf_buffer owner = nullptr;
    out.struct_size = sizeof(hf_value);
    const hf_status s = api_->snapshot_tech(ctx_, snapshot_, &out, &owner);
    if (s == HF_OK) std::forward<Visit>(visit)(static_cast<const hf_value&>(out));
    if (owner != nullptr) api_->release(ctx_, owner);
    return from_c(s);
  }

 private:
  void reset() noexcept {
    if (owned_ && snapshot_ != nullptr) api_->release(ctx_, snapshot_);
    snapshot_ = nullptr;
  }
  const hf_host_api* api_;
  hf_ctx ctx_;
  hf_snapshot snapshot_;
  bool owned_;
};

// ---- tasks ----------------------------------------------------------------------------------------------

// The running task, as its body sees it (Requirement "Threading rules"): progress and the host's request to
// stop. Move-only; valid while the body runs.
class Task {
 public:
  Task(const hf_host_api* api, hf_ctx ctx, hf_task task) noexcept : api_(api), ctx_(ctx), task_(task) {}
  Task(const Task&) = delete;
  Task& operator=(const Task&) = delete;
  Task(Task&& other) noexcept
      : api_(other.api_), ctx_(other.ctx_), task_(std::exchange(other.task_, nullptr)) {}
  Task& operator=(Task&& other) noexcept {
    api_ = other.api_;
    ctx_ = other.ctx_;
    task_ = std::exchange(other.task_, nullptr);
    return *this;
  }
  ~Task() = default;

  // Reports `fraction` (0 to 1) done, with a short message.
  Status progress(double fraction, std::string_view message = {}) const noexcept {
    return from_c(api_->task_progress(ctx_, task_, fraction, str(message)));
  }
  // The host asked the task to stop (the body then returns Status::cancelled).
  [[nodiscard]] bool cancelled() const noexcept {
    bool out = false;
    return api_->task_cancelled(ctx_, task_, &out) == HF_OK && out;
  }
  [[nodiscard]] hf_task handle() const noexcept { return task_; }

 private:
  const hf_host_api* api_;
  hf_ctx ctx_;
  hf_task task_;
};

class Host;
// The body of a task: runs once on a host background worker, unless the task is cancelled before it starts.
using TaskBody = std::function<Status(Host&, Task&)>;

// ---- the host -------------------------------------------------------------------------------------------

// Thin calls over hf_host_api for the callback in progress (`ctx`).
class Host {
 public:
  Host(const hf_host_api* api, hf_ctx ctx) noexcept : api_(api), ctx_(ctx) {}
  // `prefix` names the wrapper's own diagnostics of tasks submitted through this Host (<PREFIX>-EXCEPTION-001).
  Host(const hf_host_api* api, hf_ctx ctx, std::string_view prefix) : api_(api), ctx_(ctx), prefix_(prefix) {}

  [[nodiscard]] const hf_host_api* api() const noexcept { return api_; }
  [[nodiscard]] hf_ctx ctx() const noexcept { return ctx_; }
  // Whether the host's table holds the function HF_FN_<name> (a plugin built for a newer minor checks).
  [[nodiscard]] bool has(std::uint32_t index) const noexcept { return hf_host_has(api_, index); }

  Status emit(const Diagnostic& diagnostic) const noexcept {
    const hf_diagnostic d = detail::to_c(diagnostic);
    return from_c(api_->emit_diagnostic(ctx_, &d));
  }
  Status emit(Severity severity, std::string_view code, std::string_view text) const noexcept {
    hf_diagnostic d{};
    d.struct_size = sizeof(hf_diagnostic);
    d.severity = static_cast<std::int32_t>(severity);
    d.code = str(code);
    d.text = str(text);
    return from_c(api_->emit_diagnostic(ctx_, &d));
  }
  void emit_all(const std::vector<Diagnostic>& diagnostics) const noexcept {
    for (const Diagnostic& d : diagnostics) emit(d);
  }

  // Runs one command line (command-thread). The result text is copied before the host buffer is released.
  Result<std::string> run(std::string_view line) const {
    hf_str result{};
    hf_buffer owner = nullptr;
    const hf_status s = api_->run_command(ctx_, str(line), &result, &owner);
    std::string text(view(result));
    if (owner != nullptr) api_->release(ctx_, owner);
    if (s != HF_OK) return from_c(s);
    return text;
  }

  Result<Snapshot> snapshot() const {
    hf_snapshot snap = nullptr;
    const hf_status s = api_->snapshot_open(ctx_, &snap);
    if (s != HF_OK) return from_c(s);
    return Snapshot(api_, ctx_, snap, true);
  }

  // Queues one command line for the command thread (any-thread): it runs later, between two commands, as its
  // own undo group. Use it from tasks and other threads, where run() answers Status::wrong_thread.
  Status post(std::string_view line) const noexcept { return from_c(api_->post_command(ctx_, str(line))); }

  // Runs `body` once on a host background worker (any-thread); `name` labels its progress. The body gets
  // its own Host and the running Task.
  Result<void> submit(std::string_view name, TaskBody body) const;

 private:
  struct TaskRecord;

  const hf_host_api* api_;
  hf_ctx ctx_;
  std::string prefix_;
};

struct Host::TaskRecord {
  const hf_host_api* api = nullptr;
  std::string prefix;
  TaskBody body;

  static hf_status run(hf_ctx ctx, void* user, hf_task task) noexcept {
    std::unique_ptr<TaskRecord> self(static_cast<TaskRecord*>(user));  // one run per submission
    Host host(self->api, ctx, self->prefix);
    Task running(self->api, ctx, task);
    if (running.cancelled()) return HF_E_CANCELLED;  // stopped before it started: the body never runs
#if HF_HPP_EXCEPTIONS
    try {
#endif
      return to_c(self->body(host, running));
#if HF_HPP_EXCEPTIONS
    } catch (const std::exception& e) {
      host.emit(Severity::error, detail::upper(self->prefix) + "-EXCEPTION-001", e.what());
    } catch (...) {
      host.emit(Severity::error, detail::upper(self->prefix) + "-EXCEPTION-001", "unknown exception");
    }
    return HF_E_INTERNAL;
#endif
  }
};

inline Result<void> Host::submit(std::string_view name, TaskBody body) const {
  auto record = std::make_unique<TaskRecord>();
  record->api = api_;
  record->prefix = prefix_;
  record->body = std::move(body);
  const hf_status s = api_->submit_task(ctx_, &TaskRecord::run, record.get(), str(name));
  if (s != HF_OK) return from_c(s);
  (void)record.release();  // the host calls run exactly once for an accepted task, which frees it
  return {};
}

// ---- panels and overlays --------------------------------------------------------------------------------

// A plugin's declarative panels (Requirement "Panels and views"): trees of hf::Value lists whose layout is
// the panel tree format (design D20). register in init only; set from any thread.
class Panel {
 public:
  explicit Panel(const Host& host) noexcept : host_(host) {}
  Status add(const Value& tree) const { return call(host_.api()->register_panel, tree); }
  Status set(const Value& update) const { return call(host_.api()->panel_set, update); }

 private:
  Status call(hf_status (*fn)(hf_ctx, const hf_value*), const Value& value) const {
    const detail::OwnedValue owned(value);  // copied by the host before the call returns
    return from_c(fn(host_.ctx(), &owned.root()));
  }
  const Host& host_;
};

// A plugin's overlay datasets (Requirement "Overlays"): publish from any thread; not saved with the design.
class Overlay {
 public:
  explicit Overlay(const Host& host) noexcept : host_(host) {}
  Status publish(const Value& dataset) const {
    const detail::OwnedValue owned(dataset);
    return from_c(host_.api()->overlay_publish(host_.ctx(), &owned.root()));
  }
  // Clears the dataset `name`, or every dataset of the plugin when `name` is empty.
  Status clear(std::string_view name = {}) const {
    const detail::OwnedValue owned(name.empty() ? Value() : Value(std::string(name)));
    return from_c(host_.api()->overlay_clear(host_.ctx(), &owned.root()));
  }

 private:
  const Host& host_;
};

// ---- command schema -------------------------------------------------------------------------------------

class Plugin;

using CommandHandler = std::function<Result<Value>(Host&, const Call&)>;

// The schema of one command `<prefix>::<name>` (Requirement "Plugin commands in the command API"): ordered
// arguments with a type, required or a default, and `mutates`. A required argument has no default.
class CommandBuilder {
 public:
  explicit CommandBuilder(std::string name) : name_(std::move(name)) {}

  CommandBuilder& help(std::string text) { return set(help_, std::move(text)); }
  CommandBuilder& mutates(bool value = true) {
    mutates_ = value;
    return *this;
  }
  CommandBuilder& arg_int(std::string name) { return add(HF_ARG_INT, std::move(name)); }
  CommandBuilder& arg_int(std::string name, std::int64_t fallback) { return add(HF_ARG_INT, std::move(name), Value(fallback)); }
  CommandBuilder& arg_double(std::string name) { return add(HF_ARG_DOUBLE, std::move(name)); }
  CommandBuilder& arg_double(std::string name, double fallback) { return add(HF_ARG_DOUBLE, std::move(name), Value(fallback)); }
  CommandBuilder& arg_bool(std::string name) { return add(HF_ARG_BOOL, std::move(name)); }
  CommandBuilder& arg_bool(std::string name, bool fallback) { return add(HF_ARG_BOOL, std::move(name), Value(fallback)); }
  CommandBuilder& arg_string(std::string name) { return add(HF_ARG_STRING, std::move(name)); }
  CommandBuilder& arg_string(std::string name, std::string fallback) {
    return add(HF_ARG_STRING, std::move(name), Value(std::move(fallback)));
  }
  CommandBuilder& arg_coord(std::string name) { return add(HF_ARG_COORD, std::move(name)); }
  CommandBuilder& arg_coord(std::string name, std::int64_t fallback) { return add(HF_ARG_COORD, std::move(name), Value(fallback)); }
  CommandBuilder& arg_layer(std::string name) { return add(HF_ARG_LAYER, std::move(name)); }
  CommandBuilder& arg_layer(std::string name, std::string fallback) {
    return add(HF_ARG_LAYER, std::move(name), Value(std::move(fallback)));
  }
  CommandBuilder& arg_cell(std::string name) { return add(HF_ARG_CELL, std::move(name)); }
  CommandBuilder& arg_enum(std::string name, std::vector<std::string> values) {
    add(HF_ARG_ENUM, std::move(name));
    args_.back().enum_values = std::move(values);
    return *this;
  }
  CommandBuilder& arg_enum(std::string name, std::vector<std::string> values, std::string fallback) {
    add(HF_ARG_ENUM, std::move(name), Value(std::move(fallback)));
    args_.back().enum_values = std::move(values);
    return *this;
  }
  CommandBuilder& arg_help(std::string text) {
    if (!args_.empty()) args_.back().help = std::move(text);
    return *this;
  }
  CommandBuilder& handler(CommandHandler fn) {
    handler_ = std::move(fn);
    return *this;
  }

 private:
  friend class Plugin;
  struct Arg {
    std::int32_t type = 0;
    std::string name;
    std::string help;
    std::optional<Value> fallback;
    std::vector<std::string> enum_values;
  };
  CommandBuilder& set(std::string& field, std::string text) {
    field = std::move(text);
    return *this;
  }
  // An argument without a default: built in place, with no disengaged std::optional<Value> temporary (GCC 13
  // at -O2 reports a false -Wmaybe-uninitialized when one is destroyed inline).
  CommandBuilder& add(std::int32_t type, std::string name) {
    Arg& arg = args_.emplace_back();
    arg.type = type;
    arg.name = std::move(name);
    return *this;
  }
  CommandBuilder& add(std::int32_t type, std::string name, std::optional<Value> fallback) {
    args_.push_back(Arg{type, std::move(name), {}, std::move(fallback), {}});
    return *this;
  }

  std::string name_;
  std::string help_;
  bool mutates_ = false;
  std::vector<Arg> args_;
  CommandHandler handler_;
};

// An importer or exporter format (Requirement "Importers and exporters"): id `<prefix>.<name>`.
struct Format {
  std::string id;
  std::string display_name;
  std::vector<std::string> extensions;
  std::int32_t data_kind = HF_DATA_LAYOUT;
};

using ImportHandler = std::function<Result<void>(Host&, IStream&)>;
using ExportHandler = std::function<Result<void>(Host&, const Snapshot&, hf_cell, OStream&)>;

// ---- the plugin base class ------------------------------------------------------------------------------

namespace detail {
template <class T>
struct Entry;
}

// Base class of a C++ plugin: override init (registrations happen there) and optionally shutdown. The prefix
// is the manifest's; it names the wrapper's own diagnostics (<PREFIX>-EXCEPTION-001).
class Plugin {
 public:
  explicit Plugin(std::string prefix) : prefix_(std::move(prefix)) {}
  virtual ~Plugin() = default;
  Plugin(const Plugin&) = delete;
  Plugin& operator=(const Plugin&) = delete;

  virtual Result<void> init(Host& host) = 0;
  virtual void shutdown(Host& /*host*/) {}

  [[nodiscard]] const std::string& prefix() const noexcept { return prefix_; }

 protected:
  // Registers a command; the host copies the schema, the handler stays owned by this plugin.
  Result<void> add(Host& host, CommandBuilder builder);
  Result<void> add_importer(Host& host, Format format, ImportHandler handler);
  Result<void> add_exporter(Host& host, Format format, ExportHandler handler);

 private:
  template <class T>
  friend struct detail::Entry;
  struct CommandRecord;
  struct FormatRecord;

  // Runs `body` for a callback: diagnostics of a failed Result are emitted; an escaping exception becomes
  // HF_E_INTERNAL with what() as the diagnostic text (compiled out without exceptions).
  template <class Body>
  hf_status guard(Host& host, Body&& body) noexcept;
  void begin_init() noexcept {
    commands_.clear();
    formats_.clear();
  }

  std::string prefix_;
  std::vector<std::unique_ptr<CommandRecord>> commands_;
  std::vector<std::unique_ptr<FormatRecord>> formats_;
};

struct Plugin::CommandRecord {
  Plugin* plugin = nullptr;
  const hf_host_api* api = nullptr;
  std::vector<std::string> names;
  CommandHandler handler;

  static hf_status trampoline(hf_ctx ctx, void* user, const hf_command_call* call, hf_value* result) noexcept {
    auto* self = static_cast<CommandRecord*>(user);
    Host host(self->api, ctx, self->plugin->prefix());
    return self->plugin->guard(host, [&]() -> Result<void> {
      Result<Value> r = self->handler(host, Call(call, &self->names));
      if (!r.ok()) return Result<void>(r.status(), r.diagnostics());
      host.emit_all(r.diagnostics());
      if (result != nullptr && r.value().kind() != HF_VALUE_NONE) {
        auto* owned = new detail::OwnedValue(r.value());  // NOLINT(cppcoreguidelines-owning-memory)
        *result = owned->root();
        result->owner_token = owned;
      }
      return {};
    });
  }
};

struct Plugin::FormatRecord {
  Plugin* plugin = nullptr;
  const hf_host_api* api = nullptr;
  Format format;
  std::vector<hf_str> extensions;
  ImportHandler importer;
  ExportHandler exporter;

  hf_format_desc desc() {
    extensions.clear();
    for (const std::string& e : format.extensions) extensions.push_back(str(e));
    hf_format_desc d{};
    d.struct_size = sizeof(hf_format_desc);
    d.data_kind = format.data_kind;
    d.id = str(format.id);
    d.display_name = str(format.display_name);
    d.extensions = extensions.data();
    d.extension_count = static_cast<std::uint32_t>(extensions.size());
    return d;
  }
  static hf_status import_trampoline(hf_ctx ctx, void* user, hf_istream in) noexcept {
    auto* self = static_cast<FormatRecord*>(user);
    Host host(self->api, ctx, self->plugin->prefix());
    return self->plugin->guard(host, [&]() -> Result<void> {
      IStream stream(self->api, ctx, in);
      return self->importer(host, stream);
    });
  }
  static hf_status export_trampoline(hf_ctx ctx, void* user, hf_snapshot snapshot, hf_cell cell, hf_ostream out) noexcept {
    auto* self = static_cast<FormatRecord*>(user);
    Host host(self->api, ctx, self->plugin->prefix());
    return self->plugin->guard(host, [&]() -> Result<void> {
      const Snapshot snap(self->api, ctx, snapshot, false);
      OStream stream(self->api, ctx, out);
      return self->exporter(host, snap, cell, stream);
    });
  }
};

template <class Body>
hf_status Plugin::guard(Host& host, Body&& body) noexcept {
#if HF_HPP_EXCEPTIONS
  try {
#endif
    Result<void> r = std::forward<Body>(body)();
    host.emit_all(r.diagnostics());
    return to_c(r.status());
#if HF_HPP_EXCEPTIONS
  } catch (const std::exception& e) {
    host.emit(Severity::error, detail::upper(prefix_) + "-EXCEPTION-001", e.what());
  } catch (...) {
    host.emit(Severity::error, detail::upper(prefix_) + "-EXCEPTION-001", "unknown exception");
  }
  return HF_E_INTERNAL;
#endif
}

inline Result<void> Plugin::add(Host& host, CommandBuilder builder) {
  auto record = std::make_unique<CommandRecord>();
  record->plugin = this;
  record->api = host.api();
  record->handler = std::move(builder.handler_);
  std::vector<hf_arg_desc> args;
  std::vector<std::vector<hf_str>> enums(builder.args_.size());
  std::vector<std::unique_ptr<detail::OwnedValue>> defaults;
  for (std::size_t i = 0; i < builder.args_.size(); ++i) {
    const CommandBuilder::Arg& a = builder.args_[i];
    record->names.push_back(a.name);
    for (const std::string& v : a.enum_values) enums[i].push_back(str(v));
    hf_arg_desc d{};
    d.struct_size = sizeof(hf_arg_desc);
    d.type = a.type;
    d.name = str(a.name);
    d.help = str(a.help);
    d.required = a.fallback.has_value() ? 0u : 1u;
    d.enum_count = static_cast<std::uint32_t>(enums[i].size());
    d.enum_values = enums[i].empty() ? nullptr : enums[i].data();
    if (a.fallback) d.default_value = defaults.emplace_back(std::make_unique<detail::OwnedValue>(*a.fallback))->root();
    args.push_back(d);
  }
  hf_command_desc desc{};
  desc.struct_size = sizeof(hf_command_desc);
  desc.flags = builder.mutates_ ? HF_COMMAND_MUTATES : 0u;
  desc.name = str(builder.name_);
  desc.help = str(builder.help_);
  desc.args = args.empty() ? nullptr : args.data();
  desc.arg_count = static_cast<std::uint32_t>(args.size());
  desc.handler = &CommandRecord::trampoline;
  desc.user = record.get();
  const hf_status s = host.api()->register_command(host.ctx(), &desc);
  if (s != HF_OK) return from_c(s);
  commands_.push_back(std::move(record));
  return {};
}

inline Result<void> Plugin::add_importer(Host& host, Format format, ImportHandler handler) {
  auto record = std::make_unique<FormatRecord>();
  record->plugin = this;
  record->api = host.api();
  record->format = std::move(format);
  record->importer = std::move(handler);
  hf_importer_desc desc{};
  desc.struct_size = sizeof(hf_importer_desc);
  desc.format = record->desc();
  desc.run = &FormatRecord::import_trampoline;
  desc.user = record.get();
  const hf_status s = host.api()->register_importer(host.ctx(), &desc);
  if (s != HF_OK) return from_c(s);
  formats_.push_back(std::move(record));
  return {};
}

inline Result<void> Plugin::add_exporter(Host& host, Format format, ExportHandler handler) {
  auto record = std::make_unique<FormatRecord>();
  record->plugin = this;
  record->api = host.api();
  record->format = std::move(format);
  record->exporter = std::move(handler);
  hf_exporter_desc desc{};
  desc.struct_size = sizeof(hf_exporter_desc);
  desc.format = record->desc();
  desc.run = &FormatRecord::export_trampoline;
  desc.user = record.get();
  const hf_status s = host.api()->register_exporter(host.ctx(), &desc);
  if (s != HF_OK) return from_c(s);
  formats_.push_back(std::move(record));
  return {};
}

// ---- the entry point ------------------------------------------------------------------------------------

namespace detail {

// The hf_plugin_api of plugin class T: one instance for the life of the process (a native library is never
// unloaded; re-enabling re-runs init on the same instance).
template <class T>
struct Entry {
  struct Instance {
    const hf_host_api* api = nullptr;
    T plugin;
  };

  static hf_status init(hf_ctx ctx, void* user) noexcept {
    auto* self = static_cast<Instance*>(user);
    Host host(self->api, ctx, self->plugin.prefix());
    Plugin& base = self->plugin;
    base.begin_init();
    return base.guard(host, [&]() -> Result<void> { return base.init(host); });
  }
  static hf_status shutdown(hf_ctx ctx, void* user) noexcept {
    auto* self = static_cast<Instance*>(user);
    Host host(self->api, ctx, self->plugin.prefix());
    Plugin& base = self->plugin;
    return base.guard(host, [&]() -> Result<void> {
      base.shutdown(host);
      return {};
    });
  }
  static hf_status release(void* /*user*/, void* ptr) noexcept {
    delete static_cast<OwnedValue*>(ptr);  // NOLINT(cppcoreguidelines-owning-memory)
    return HF_OK;
  }

  static hf_status entry(const hf_host_api* host, hf_plugin_api* out) noexcept {
    if (host == nullptr || out == nullptr) return HF_E_INVALID_ARG;
    static Instance* instance = make(host);
    if (instance == nullptr) return HF_E_INTERNAL;
    instance->api = host;
    std::memset(out, 0, sizeof(hf_plugin_api));
    out->struct_size = sizeof(hf_plugin_api);
    out->api_major = HF_API_VERSION_MAJOR;
    out->api_minor = HF_API_VERSION_MINOR;
    out->build_id = HF_API_BUILD_ID;
    out->user = instance;
    out->init = &Entry::init;
    out->shutdown = &Entry::shutdown;
    out->release = &Entry::release;
    return HF_OK;
  }

 private:
  static Instance* make(const hf_host_api* host) noexcept {
#if HF_HPP_EXCEPTIONS
    try {
      return new Instance{host, T{}};  // NOLINT(cppcoreguidelines-owning-memory): lives until exit
    } catch (...) {
      return nullptr;
    }
#else
    return new Instance{host, T{}};  // NOLINT(cppcoreguidelines-owning-memory)
#endif
  }
};

}  // namespace detail
}  // namespace hf

#if defined(__GNUC__) || defined(__clang__)
#pragma GCC visibility pop
#endif

// HF_PLUGIN(Class): defines the plugin's one exported symbol, hf_plugin_entry (hf_plugin_entry_<prefix> under
// -DHF_BUILTIN_PREFIX=<prefix>), for a default-constructible subclass of hf::Plugin. Use it once per plugin.
#define HF_PLUGIN(Class)                                                                     \
  HF_EXTERN_C HF_EXPORT hf_status HF_PLUGIN_ENTRY(const hf_host_api* host, hf_plugin_api* out) { \
    return ::hf::detail::Entry<Class>::entry(host, out);                                     \
  }

#endif  // HEFESTO_PLUGIN_HPP
