// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Sign-off orchestration, run key and freshness (spec "Checklist model",
// "Default check order", "Sign-off input identity and freshness",
// "Sign-off run isolation and execution"; design D4, Q-TAPEOUT-53, -54,
// -55, -57).
//
// Owner: MODEL.

#include "hefesto/tapeout/signoff/run/run.hpp"

#include <algorithm>
#include <array>
#include <optional>
#include <span>
#include <string>
#include <utility>

#include "hefesto/diag/diagnostic.hpp"
#include "hefesto/gds/stream/gzip.hpp"
#include "hefesto/pdk/sha256.hpp"
#include "hefesto/tapeout/signoff/report/report.hpp"
#include "hefesto/tapeout/signoff/run/order.hpp"
#include "tapeout/signoff/model/codes.hpp"

namespace hefesto::tapeout::signoff {

namespace {

std::vector<std::byte> as_bytes(std::string_view text) {
  std::vector<std::byte> bytes(text.size());
  std::transform(text.begin(), text.end(), bytes.begin(), [](char c) { return static_cast<std::byte>(c); });
  return bytes;
}

// SHA-256 of the decompressed stream of gzip `compressed`.
diag::Outcome<std::string> decompressed_sha256(std::vector<std::byte> compressed, const platform::Path& input) {
  auto source = gds::make_gzip_source(std::move(compressed));
  pdk::Sha256 hash;
  std::array<std::byte, 64 * 1024> chunk{};
  while (true) {
    auto got = source->read(chunk);
    if (!got.ok()) {
      return diag::make(run_codes::kInputCorrupt,
                        "cannot decompress " + input.generic_string() + ": " + got.error().text);
    }
    if (got.value() == 0) {
      return hash.finish_hex();
    }
    hash.update(std::string_view{reinterpret_cast<const char*>(chunk.data()), got.value()});  // NOLINT(*-reinterpret-cast)
  }
}

ItemResult initial_item(const ItemSpec& spec) {
  ItemResult item;
  item.id = spec.id;
  item.title = spec.title;
  item.category = spec.category;
  item.severity = spec.severity;
  item.program_name = spec.program_name;
  item.waivable = spec.waivable;
  item.result = Result::not_run;
  return item;
}

std::string evidence_name(std::string_view id) {
  std::string name{id};
  std::replace(name.begin(), name.end(), ':', '_');
  return name;
}

void apply(ItemResult& item, ItemOutcome&& outcome) {
  item.result = outcome.result;
  item.messages = std::move(outcome.messages);
  item.markers = std::move(outcome.markers);
  item.unlisted_markers = outcome.unlisted_markers;
  item.evidence = std::move(outcome.evidence);
  item.fingerprint = std::move(outcome.fingerprint);
}

ItemOutcome not_available(const ItemSpec& spec) {
  ItemOutcome outcome;
  outcome.result = Result::not_run;
  outcome.messages.push_back(Message{std::string{run_codes::kNotAvailable},
                                     spec.title + ": not available in this build", std::nullopt});
  return outcome;
}

// One run in progress: the folder, the order and the bookkeeping of the loop.
class Runner {
 public:
  Runner(const RunRequest& request, RunContext& context, RunFolder folder, RunResult run,
         std::chrono::system_clock::time_point started)
      : request_(request), context_(context), folder_(std::move(folder)), run_(std::move(run)), started_(started) {}

  RunResult execute(const std::vector<ItemSpec>& order) {
    for (std::size_t k = 0; k < order.size(); ++k) {
      if (context_.cancel.load()) {
        cancel_from(order, k);
        break;
      }
      step(order, k);
    }
    finish();
    return std::move(run_);
  }

  void persist() {
    // An interrupted run is left on disk as `incomplete` (Q-TAPEOUT-55).
    RunResult snapshot = run_;
    if (snapshot.state == RunState::running) {
      snapshot.state = RunState::incomplete;
      snapshot.incomplete_reason = "interrupted";
    }
    (void)write_reports(folder_, snapshot, request_.profile, WaiverEvaluation{});
  }

 private:
  void step(const std::vector<ItemSpec>& order, std::size_t k) {
    const ItemSpec& spec = order[k];
    ItemResult& item = run_.items[k];
    if (stopped_by_) {
      item.messages.push_back(Message{std::string{run_codes::kStopped}, "not run: " + *stopped_by_ + " failed",
                                      std::nullopt});
      return;
    }
    if (context_.progress) {
      context_.progress(spec, k + 1, order.size());
    }
    const auto started = context_.clock.monotonic_now();
    ItemOutcome outcome = evaluate(spec);
    if (outcome.top) {
      run_.top = *outcome.top;
    }
    apply(item, std::move(outcome));
    item.timing.duration = std::chrono::duration_cast<std::chrono::nanoseconds>(context_.clock.monotonic_now() - started);
    if (is_stop_item(spec.id) && spec.severity == Severity::blocking && item.result == Result::fail) {
      stopped_by_ = spec.id;
    }
    persist();
  }

  ItemOutcome evaluate(const ItemSpec& spec) {
    const auto it = context_.evaluators.find(item_kind(spec.id));
    if (it == context_.evaluators.end() || !it->second) {
      return not_available(spec);
    }
    ItemContext item_context{request_, spec, run_, context_, folder_.path() / evidence_name(spec.id)};
    return it->second(item_context);
  }

  void cancel_from(const std::vector<ItemSpec>& order, std::size_t k) {
    for (; k < order.size(); ++k) {
      run_.items[k].messages.push_back(
          Message{std::string{run_codes::kCancelled}, "not run: the run was cancelled", std::nullopt});
    }
    run_.state = RunState::incomplete;
    run_.incomplete_reason = "cancelled";
  }

  void finish() {
    if (run_.state == RunState::running) {
      run_.state = RunState::complete;
    }
    const auto now = context_.clock.wall_now();
    run_.timing.finished_utc = platform::format_utc_timestamp(now);
    run_.timing.duration = std::chrono::duration_cast<std::chrono::nanoseconds>(now - started_);
    auto written = write_reports(folder_, run_, request_.profile, WaiverEvaluation{});
    if (written.ok()) {
      written = write_latest(context_.files, folder_.base(), run_);
    }
    if (!written.ok()) {
      write_failed();
    }
  }

  // A final report or latest.json that cannot be written leaves the run
  // `incomplete` (reason `write-failed`, Q-TAPEOUT-96): it is never ready
  // and the command exits 3, whatever its items say. The reports are tried
  // once more with that state so that a folder that took the earlier
  // writes does not keep `complete` without latest.json.
  void write_failed() {
    run_.state = RunState::incomplete;
    run_.incomplete_reason = "write-failed";
    (void)write_reports(folder_, run_, request_.profile, WaiverEvaluation{});
  }

 private:
  const RunRequest& request_;
  RunContext& context_;
  RunFolder folder_;
  RunResult run_;
  std::chrono::system_clock::time_point started_;
  std::optional<std::string> stopped_by_;
};

}  // namespace

std::string_view item_kind(std::string_view id) noexcept {
  return id.starts_with("klayout:") ? std::string_view{"klayout"} : id;
}

namespace {

diag::Diagnostic unreadable(const platform::Path& input, const diag::Diagnostic& error) {
  return diag::make(run_codes::kInputUnreadable,
                    "cannot read sign-off input " + input.generic_string() + ": " + error.text);
}

// The identity of a file read whole: a gzip input, or a file system
// without ranged reads. For a .gds.gz the text is released as soon as the
// inflater's copy is made, so one copy is held while inflating.
diag::Outcome<InputIdentity> whole_file_identity(platform::FileSystem& files, const platform::Path& input) {
  auto bytes = files.read(input);
  if (!bytes.ok()) {
    return unreadable(input, bytes.error());
  }
  std::string data = std::move(bytes).value();
  InputIdentity identity;
  pdk::Sha256 hash;
  hash.update(data);
  identity.sha256 = hash.finish_hex();
  identity.size = data.size();
  const auto head = as_bytes(std::string_view{data}.substr(0, 2));
  if (gds::is_gzip(head)) {
    std::vector<std::byte> compressed = as_bytes(data);
    std::string{}.swap(data);
    auto inner = decompressed_sha256(std::move(compressed), input);
    if (!inner.ok()) {
      return inner.error();
    }
    identity.decompressed_sha256 = std::move(inner).value();
  }
  return identity;
}

// The identity of a plain file hashed in chunks through ranged reads, so a
// 2 GiB input is never held whole (design D14); nullopt for a gzip file,
// whose decompressed hash needs whole_file_identity.
diag::Outcome<std::optional<InputIdentity>> streamed_identity(platform::FileSystem& files,
                                                              const platform::Path& input) {
  constexpr std::size_t kChunk = std::size_t{4} << 20;
  std::vector<std::byte> chunk(kChunk);
  pdk::Sha256 hash;
  std::uint64_t offset = 0;
  for (;;) {
    auto got = files.read_range(input, offset, chunk);
    if (!got.ok()) {
      return unreadable(input, got.error());
    }
    if (offset == 0 && gds::is_gzip(std::span{chunk}.first(std::min<std::size_t>(got.value(), 2)))) {
      return std::optional<InputIdentity>{};
    }
    if (got.value() == 0) {
      break;
    }
    hash.update(std::string_view{reinterpret_cast<const char*>(chunk.data()), got.value()});  // NOLINT(*-reinterpret-cast)
    offset += got.value();
  }
  InputIdentity identity;
  identity.sha256 = hash.finish_hex();
  identity.size = offset;
  return std::optional<InputIdentity>{std::move(identity)};
}

}  // namespace

diag::Outcome<InputIdentity> compute_input_identity(platform::FileSystem& files, const platform::Path& input) {
  if (files.ranged_reads()) {
    auto streamed = streamed_identity(files, input);
    if (!streamed.ok()) {
      return streamed.error();
    }
    if (streamed.value()) {
      return std::move(*streamed.value());
    }
  }
  return whole_file_identity(files, input);
}

RunKey make_run_key(const InputIdentity& identity, const RunRequest& request) {
  return RunKey{identity.sha256, identity.decompressed_sha256, request.pdk,
                ProfileRef{request.profile.id, request.profile.version}};
}

std::string_view layout_sha256(const RunKey& key) noexcept {
  return key.decompressed_sha256 ? std::string_view{*key.decompressed_sha256} : std::string_view{key.input_sha256};
}

diag::Outcome<RunResult> run_signoff(const RunRequest& request, RunContext& context) {
  auto identity = compute_input_identity(context.files, request.input);
  if (!identity.ok()) {
    return identity.error();
  }
  const RunKey key = make_run_key(identity.value(), request);
  auto folder = RunFolder::create(context.files, request.out_base, key, context.clock);
  if (!folder.ok()) {
    return folder.error();
  }
  const auto order = run_order(request.profile);
  RunResult run;
  run.run_id = folder.value().id();
  run.key = key;
  run.input_name = request.input.filename().generic_string();
  run.input_size = identity.value().size;
  run.hefesto_version = context.hefesto_version;
  run.state = RunState::running;
  const auto started = context.clock.wall_now();
  run.timing.started_utc = platform::format_utc_timestamp(started);
  run.timing.host = context.host;
  for (const auto& spec : order) {
    run.items.push_back(initial_item(spec));
  }
  Runner runner{request, context, std::move(folder).value(), std::move(run), started};
  runner.persist();
  return runner.execute(order);
}

namespace {

const ItemSpec* find_spec(const ChecklistProfile& profile, std::string_view id) noexcept {
  const auto it = std::find_if(profile.checks.begin(), profile.checks.end(),
                               [id](const ItemSpec& spec) { return spec.id == id; });
  return it == profile.checks.end() ? nullptr : &*it;
}

bool satisfied(const ItemResult& item, const ChecklistProfile& profile, const WaiverEvaluation& waivers) {
  if (item.result == Result::pass || item.result == Result::not_applicable) {
    return true;
  }
  if (item.result != Result::fail && item.result != Result::waived) {
    return false;  // warning, not-run, external: never a pass of a blocking item
  }
  const ItemSpec* spec = find_spec(profile, item.id);
  const bool waivable = spec != nullptr ? spec->waivable : item.waivable;
  return waivable && waivers.covers(item.id);
}

}  // namespace

Readiness evaluate_ready(const RunResult& run, const ChecklistProfile& profile, const WaiverEvaluation& waivers,
                         std::span<const Staleness> staleness) {
  Readiness readiness;
  for (std::size_t i = 0; i < run.items.size(); ++i) {
    const ItemResult& item = run.items[i];
    const bool stale = i < staleness.size() && staleness[i] != Staleness::fresh;
    const bool blocks = item.severity == Severity::blocking && !satisfied(item, profile, waivers);
    if (stale || blocks) {
      readiness.blocking.push_back(item.id);
    }
  }
  readiness.ready = run.state == RunState::complete && readiness.blocking.empty();
  return readiness;
}

std::vector<Staleness> staleness(const RunResult& run, const CurrentInputs& current) {
  std::vector<Staleness> out(run.items.size(), Staleness::fresh);
  if (current.key != run.key) {
    std::fill(out.begin(), out.end(), Staleness::stale_run_key);
    return out;
  }
  for (std::size_t i = 0; i < run.items.size(); ++i) {
    const auto it = current.fingerprints.find(run.items[i].id);
    if (it != current.fingerprints.end() && it->second != run.items[i].fingerprint) {
      out[i] = Staleness::stale_fingerprint;
    }
  }
  return out;
}

bool other_hefesto_version(const RunResult& run, std::string_view current_version) noexcept {
  return run.hefesto_version != current_version;
}

}  // namespace hefesto::tapeout::signoff
