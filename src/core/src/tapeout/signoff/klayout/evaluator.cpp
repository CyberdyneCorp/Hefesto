// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// KLayout deck items as run evaluators and report attachment (see
// hefesto/tapeout/signoff/klayout/evaluator.hpp; design D8, Q-TAPEOUT-61, -62).
//
// Owner: KLAYOUT.

#include "hefesto/tapeout/signoff/klayout/evaluator.hpp"

#include <algorithm>
#include <memory>
#include <optional>
#include <string>
#include <utility>

#include "hefesto/diag/diagnostic.hpp"
#include "hefesto/gds/stream/io.hpp"
#include "hefesto/pdk/sha256.hpp"
#include "tapeout/signoff/klayout/codes.hpp"

namespace hefesto::tapeout::signoff {

namespace {

constexpr std::size_t kMessageTail = 4096;

ItemOutcome with_message(Result result, std::string_view code, std::string text) {
  ItemOutcome outcome;
  outcome.result = result;
  outcome.messages.push_back(Message{std::string{code}, std::move(text), std::nullopt});
  return outcome;
}

std::string tail(std::string_view log) {
  return std::string{log.size() > kMessageTail ? log.substr(log.size() - kMessageTail) : log};
}

std::string deck_name(std::string_view id) {
  return std::string{id.starts_with("klayout:") ? id.substr(8) : id};
}

// `klayout -v` of one run, asked once.
struct VersionCache {
  std::string run_id;
  std::optional<std::string> version;  // nullopt: klayout could not run
};

class DeckRun {
 public:
  DeckRun(ItemContext& item, const KlayoutSettings& settings, VersionCache& cache)
      : item_(item), settings_(settings), cache_(cache) {}

  ItemOutcome evaluate() {
    ExternalToolRunner* runner = item_.context.tool_runner;
    if (runner == nullptr || !runner->supported() || !item_.spec.deck) {
      return with_message(Result::not_run, klayout_codes::kNeedsDesktop, std::string{kNeedsKlayoutText});
    }
    const platform::Path run_folder = item_.evidence_dir.parent_path();
    working_ = run_folder / "klayout" / deck_name(item_.spec.id);
    relative_ = platform::Path{"klayout"} / deck_name(item_.spec.id);
    (void)item_.context.files.create_directories(working_);
    const auto version = klayout_version(*runner);
    if (!version) {
      return with_message(Result::not_run, klayout_codes::kNeedsDesktop,
                          std::string{kNeedsKlayoutText} + " (" + settings_.executable + " -v failed)");
    }
    return run_deck(*runner, *version);
  }

 private:
  std::optional<std::string> klayout_version(ExternalToolRunner& runner) {
    if (cache_.run_id == item_.run.run_id) {
      return cache_.version;
    }
    cache_.run_id = item_.run.run_id;
    auto ran = runner.run(version_invocation(settings_.executable, working_), item_.context.cancel,
                          std::chrono::seconds{60});
    const bool ok = ran.ok() && ran.value().exit_code == 0 && !ran.value().timed_out && !ran.value().cancelled;
    cache_.version = ok ? std::optional<std::string>{std::string{trimmed(ran.value().stdout_tail)}} : std::nullopt;
    return cache_.version;
  }

  static std::string_view trimmed(std::string_view text) {
    while (!text.empty() && (text.back() == '\n' || text.back() == '\r' || text.back() == ' ')) {
      text.remove_suffix(1);
    }
    return text;
  }

  ItemOutcome run_deck(ExternalToolRunner& runner, const std::string& version) {
    const DeckSpec& deck = *item_.spec.deck;
    const platform::Path report = working_ / (deck_name(item_.spec.id) + ".lyrdb");
    RunPaths paths{item_.request.pdk_root, item_.request.pdk.variant, item_.request.input, report, working_};
    auto request = build_deck_invocation(deck, paths, item_.run.top);
    if (!request.ok()) {
      return with_message(Result::fail, request.error().code, request.error().text);
    }
    request.value().program = settings_.executable;
    auto ran = runner.run(request.value(), item_.context.cancel, settings_.timeout);
    ItemOutcome outcome = deck_outcome(ran, report);
    fingerprint(outcome, deck, version);
    outcome.messages.push_back(Message{std::string{klayout_codes::kVersion}, "klayout -v: " + version, std::nullopt});
    for (const char* log : {"stdout.log", "stderr.log"}) {
      outcome.evidence.push_back((relative_ / log).generic_string());
    }
    return outcome;
  }

  ItemOutcome deck_outcome(const diag::Outcome<ToolOutcome>& ran, const platform::Path& report) {
    if (!ran.ok()) {
      return with_message(Result::fail, klayout_codes::kStartFailed, "cannot start the deck: " + ran.error().text);
    }
    const ToolOutcome& tool = ran.value();
    if (tool.cancelled) {
      return with_message(Result::not_run, klayout_codes::kCancelled, "not run: the deck was stopped (run cancelled)");
    }
    if (tool.timed_out) {
      return with_message(Result::not_run, klayout_codes::kTimedOut,
                          "not run: the deck ran past " + std::to_string(settings_.timeout.count()) + " s and was stopped");
    }
    if (tool.exit_code != 0) {
      return with_message(Result::fail, klayout_codes::kExitStatus,
                          "the deck exited with status " + std::to_string(tool.exit_code) + ":\n" + tail(tool.stderr_tail));
    }
    return import(report, tool);
  }

  ItemOutcome import(const platform::Path& report, const ToolOutcome& tool) {
    if (!item_.context.files.exists(report)) {
      return with_message(Result::fail, klayout_codes::kNoReport,
                          "the deck wrote no report " + report.filename().generic_string() + ":\n" + tail(tool.stderr_tail));
    }
    auto source = gds::open_source(item_.context.files, report);
    auto db = source.ok() ? read_lyrdb(*source.value()) : diag::Outcome<ReportDb>{source.error()};
    if (!db.ok()) {
      return with_message(Result::fail, db.error().code, db.error().text);
    }
    ItemResult item;
    apply_report(item, db.value(), item_.spec.deck->informational);
    ItemOutcome outcome;
    outcome.result = item.result;
    outcome.messages = std::move(item.messages);
    outcome.markers = std::move(item.markers);
    outcome.unlisted_markers = item.unlisted_markers;
    outcome.evidence.push_back((relative_ / report.filename()).generic_string());
    const Sidecar sidecar{item_.run.key.input_sha256, item_.run.input_size};
    if (auto s = write_sidecar(item_.context.files, sidecar_path(report), sidecar); !s.ok()) {
      outcome.messages.push_back(Message{s.error().code, s.error().text, std::nullopt});
    } else {
      outcome.evidence.push_back((relative_ / sidecar_path(report).filename()).generic_string());
    }
    return outcome;
  }

  void fingerprint(ItemOutcome& outcome, const DeckSpec& deck, const std::string& version) {
    outcome.fingerprint.set("deck", deck.deck_path);
    outcome.fingerprint.set("klayout", version);
    for (const auto& [name, value] : deck.variables) {
      outcome.fingerprint.set("rd:" + name, value);
    }
    auto bytes = item_.context.files.read(item_.request.pdk_root / item_.request.pdk.variant / deck.deck_path);
    if (bytes.ok()) {
      pdk::Sha256 hash;
      hash.update(bytes.value());
      outcome.fingerprint.set("file:deck", hash.finish_hex());
    }
  }

  ItemContext& item_;
  const KlayoutSettings& settings_;
  VersionCache& cache_;
  platform::Path working_;
  platform::Path relative_;
};

std::optional<std::uint64_t> original_size(platform::FileSystem& files, const ReportDb& db, const platform::Path& report) {
  if (db.original_file.empty()) {
    return std::nullopt;
  }
  const platform::Path beside = report.parent_path() / platform::Path{db.original_file}.filename();
  auto size = files.size(beside);
  return size.ok() ? std::optional<std::uint64_t>{size.value()} : std::nullopt;
}

std::optional<Sidecar> load_sidecar(platform::FileSystem& files, const platform::Path& report) {
  auto source = gds::open_source(files, sidecar_path(report));
  if (!source.ok()) {
    return std::nullopt;
  }
  auto sidecar = read_sidecar(*source.value());
  return sidecar.ok() ? std::optional<Sidecar>{sidecar.value()} : std::nullopt;
}

const ItemSpec* deck_spec(const ChecklistProfile& profile, std::string_view id) {
  const auto it = std::find_if(profile.checks.begin(), profile.checks.end(),
                               [id](const ItemSpec& s) { return s.id == id && s.deck; });
  return it == profile.checks.end() ? nullptr : &*it;
}

}  // namespace

void add_klayout_evaluator(RunContext& context, const KlayoutSettings& settings) {
  auto cache = std::make_shared<VersionCache>();
  context.evaluators["klayout"] = [settings, cache](ItemContext& item) {
    return DeckRun{item, settings, *cache}.evaluate();
  };
}

diag::Outcome<AttachDecision> attach_report(platform::FileSystem& files, RunResult& run, const ChecklistProfile& profile,
                                            std::string_view item_id, const platform::Path& report_path) {
  const ItemSpec* spec = deck_spec(profile, item_id);
  const auto item = std::find_if(run.items.begin(), run.items.end(), [item_id](const ItemResult& r) { return r.id == item_id; });
  if (spec == nullptr || item == run.items.end()) {
    return diag::make(klayout_codes::kAttachRefused, std::string{item_id} + " is not a KLayout deck item of run " + run.run_id);
  }
  auto source = gds::open_source(files, report_path);
  auto db = source.ok() ? read_lyrdb(*source.value()) : diag::Outcome<ReportDb>{source.error()};
  if (!db.ok()) {
    return db.error();
  }
  const AttachDecision decision = match_attached(db.value(), load_sidecar(files, report_path),
                                                 original_size(files, db.value(), report_path), run);
  if (decision.match == AttachMatch::refused) {
    return diag::make(klayout_codes::kAttachRefused, "report " + report_path.filename().generic_string() +
                                                         " refused: " + decision.reason);
  }
  item->messages.clear();
  apply_report(*item, db.value(), spec->deck->informational);
  item->messages.push_back(Message{std::string{klayout_codes::kAttached},
                                   "attached " + report_path.filename().generic_string() + ": " +
                                       std::string{to_string(decision.match)},
                                   std::nullopt});
  return decision;
}

}  // namespace hefesto::tapeout::signoff
