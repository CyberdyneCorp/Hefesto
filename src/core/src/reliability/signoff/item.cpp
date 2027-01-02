// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// The sign-off item (signoff/signoff.hpp).
//
// Owner: SIGNOFF.

#include "hefesto/reliability/signoff/signoff.hpp"

#include <memory>
#include <optional>
#include <string_view>
#include <vector>

#include "hefesto/cell/search_path.hpp"
#include "hefesto/db/cell.hpp"
#include "hefesto/diag/sink.hpp"
#include "hefesto/editor/editor_state.hpp"
#include "hefesto/reliability/cmd/commands.hpp"
#include "hefesto/reliability/codes.hpp"
#include "hefesto/reliability/store/store.hpp"
#include "hefesto/tapeout/signoff/drc/magic_drc.hpp"
#include "hefesto/tapeout/signoff/run/run.hpp"
#include "hefesto/tapeout/signoff/session/session.hpp"

namespace hefesto::reliability {

namespace so = tapeout::signoff;

namespace {

using json = nlohmann::json;

/// A stored run and why it is stale now (empty: it is not).
struct Checked {
  StoredRun run;
  std::string stale;
};

struct Newest {
  std::optional<Checked> newest;
  std::optional<Checked> fresh;  // the newest non-stale one
};

void add_message(so::ItemOutcome& out, std::string_view code, std::string text) {
  out.messages.push_back(so::Message{std::string{code}, std::move(text), std::nullopt});
}

/// `<run id> (approximate, estimated)`.
std::string named(const StoredRun& run) {
  std::string qualifiers = run.approximate ? "approximate" : "";
  if (run.estimated) {
    qualifiers += qualifiers.empty() ? "estimated" : ", estimated";
  }
  return run.id + (qualifiers.empty() ? "" : " (" + qualifiers + ")");
}

/// The sum of `member` over an array of objects.
std::uint64_t total(const json& list, const char* member) {
  std::uint64_t sum = 0;
  for (const json& entry : list.is_array() ? list : json::array()) {
    const auto it = entry.is_object() ? entry.find(member) : entry.end();
    sum += it != entry.end() && it->is_number_unsigned() ? it->get<std::uint64_t>() : 0;
  }
  return sum;
}

/// EM items that fail.
std::uint64_t failures(const StoredRun& run) {
  json counts = json::array();
  for (const json& net : run.run.value("nets", json::array())) {
    counts.push_back(net.is_object() ? net.value("counts", json::object()) : json::object());
  }
  return total(counts, "fail");
}

/// Devices over budget of an IR run.
std::uint64_t violations(const StoredRun& run) {
  return total(run.run.value("supplies", json::array()), "violations");
}

/// The message of a run that does not count, or nothing.
bool usable(const std::optional<Checked>& run, std::string_view what, const std::string& top, so::ItemOutcome& out) {
  if (!run) {
    add_message(out, codes::kVisNoRun, "not run: no " + std::string{what} + " run of " + top + " is stored");
    return false;
  }
  if (!run->stale.empty()) {
    add_message(out, codes::kVisStale,
                "not run: the " + std::string{what} + " run " + named(run->run) + " is stale: " + run->stale);
    return false;
  }
  return true;
}

void set_fingerprint(so::Fingerprint& fingerprint, const char* name, const std::optional<Checked>& run) {
  fingerprint.set(name, run ? run->run.id + (run->stale.empty() ? "" : " stale") : "none");
}

class Evaluation {
 public:
  Evaluation(const DesignSnapshot& design, platform::FileSystem& files, const platform::Path& project,
             const platform::Path& app_storage, const std::string& top)
      : design_(design), files_(files), project_(project), roots_{project / "reliability", app_storage / "reliability"},
        top_(top) {}

  /// The newest run and the newest non-stale one of a kind. A run folder
  /// that cannot be read counts as no run.
  [[nodiscard]] Newest newest(RunKind kind) const {
    Newest out;
    for (const platform::Path& root : roots_) {
      for (const std::string& id : list_runs(files_, root, top_, kind)) {
        add(root / id, out);
        if (out.fresh) {
          return out;
        }
      }
    }
    return out;
  }

  [[nodiscard]] bool has_rules() const {
    diag::NullSink quiet;
    if (design_.technology == nullptr) {
      return true;  // not known to have none
    }
    const auto rules = effective_rules(files_, project_, design_.technology->name(), *design_.technology, quiet);
    return !rules.ok() || !rules.value().text.empty();  // a broken rule file is not "no rules"
  }

 private:
  void add(const platform::Path& folder, Newest& out) const {
    auto stored = read_run(files_, folder);
    if (!stored.ok()) {
      return;
    }
    std::string why = stale_reason(stored.value(), design_, files_, project_);
    const Checked checked{std::move(stored).value(), std::move(why)};
    if (checked.stale.empty()) {
      out.fresh = checked;
    }
    if (!out.newest) {
      out.newest = checked;
    }
  }

  const DesignSnapshot& design_;
  platform::FileSystem& files_;
  const platform::Path& project_;
  std::vector<platform::Path> roots_;
  const std::string& top_;
};

DesignSnapshot unavailable(std::string why) {
  DesignSnapshot out;
  out.unavailable = std::move(why);
  return out;
}

DesignSnapshot not_open(std::shared_ptr<const tech::Technology> technology, const std::string& top) {
  DesignSnapshot out = unavailable("cell " + top + " is not open in the session, so the run cannot be compared");
  out.technology = std::move(technology);
  return out;
}

RegisterProviders register_design(ReliabilityItemProvider::DesignSource design, platform::Path project) {
  return [design = std::move(design), project = std::move(project)](so::ProviderRegistry& registry) {
    registry.set_reliability(std::make_shared<ReliabilityItemProvider>(design, project));
  };
}

/// The design of the saved layout of `top`, with the checklist's technology
/// in a session of its own. Nobody edits there: what loading marks as
/// modified is not an unsaved edit.
DesignSnapshot saved_design(const so::ProviderInput& input, const editor::EditorState& editor,
                            platform::PlatformServices services, bool magic_compat, platform::FileSystem& files,
                            const std::string& top) {
  auto opened = so::SignoffSession::open_technology(input.request, services, so::SessionOptions{magic_compat});
  if (!opened.ok()) {
    return unavailable("the saved layout cannot be compared: " + opened.error().text);
  }
  so::SignoffSession& session = *opened.value();
  session.editor().search_paths = editor.search_paths;
  session.editor().path_variables = editor.path_variables;
  DesignSnapshot none = unavailable("no saved layout of " + top + " was found, so the run cannot be compared");
  none.technology = session.editor().technology;
  diag::NullSink quiet;
  cell::LookupContext lookup{files, editor.search_paths, editor.path_variables, quiet};
  if (!cell::find_cell_file(lookup, top, "", false)) {
    return none;
  }
  const auto loaded = session.load_saved(top);
  if (!loaded.ok()) {
    none.unavailable = loaded.error().text;
    return none;
  }
  DesignSnapshot out = snapshot_design(session.editor(), files, loaded.value());
  for (auto& [name, cell] : out.cells) {
    cell.modified = false;
  }
  return out;
}

/// Adds the failures of the two runs; whether there is one.
bool add_failures(const Newest& em, const Newest& ir, so::ItemOutcome& out) {
  bool failed = false;
  if (const std::uint64_t n = em.fresh ? failures(em.fresh->run) : 0; n > 0) {
    add_message(out, codes::kEmWireViolation,
                std::to_string(n) + " electromigration violations in run " + named(em.fresh->run));
    failed = true;
  }
  if (const std::uint64_t n = ir.newest ? violations(ir.newest->run) : 0; n > 0) {
    add_message(out, codes::kIrBudget,
                std::to_string(n) + " devices over the drop budget in run " + named(ir.newest->run) +
                    (ir.newest->stale.empty() ? "" : ", which is stale: " + ir.newest->stale));
    failed = true;
  }
  return failed;
}

}  // namespace

ReliabilityItemProvider::ReliabilityItemProvider(const editor::EditorState& editor, platform::Path project,
                                                 platform::Path app_storage)
    : ReliabilityItemProvider(
          [&editor](const so::ProviderInput*, platform::FileSystem& files, const std::string& top) {
            const db::CellDef* def = editor.cells.find(top);
            return def != nullptr ? snapshot_design(editor, files, def) : not_open(editor.technology, top);
          },
          std::move(project), std::move(app_storage)) {}

so::ProviderOutcome ReliabilityItemProvider::evaluate(platform::FileSystem& files, const std::string& top,
                                                      const so::ItemSpec& spec, const so::ProviderInput* input) const {
  const DesignSnapshot design = design_(input, files, top);
  const Evaluation runs(design, files, project_, app_storage_, top);
  const Newest em = runs.newest(RunKind::em);
  const Newest ir = runs.newest(RunKind::irdrop);
  so::ItemOutcome out;
  set_fingerprint(out.fingerprint, "em-ir:em-run", em.newest);
  set_fingerprint(out.fingerprint, "em-ir:ir-run", ir.newest);
  if (add_failures(em, ir, out)) {
    out.result = so::failure_result(spec);
    return out;
  }
  if (!ir.newest && !em.newest && !runs.has_rules()) {
    add_message(out, codes::kRuleNone, "not-applicable: the PDK has no electromigration rules and no IR run was made");
    out.result = so::Result::not_applicable;
    return out;
  }
  const bool em_usable = usable(em.newest, "EM", top, out);
  const bool ir_usable = usable(ir.newest, "IR", top, out);
  if (!em_usable || !ir_usable) {
    out.result = so::Result::not_run;
    return out;
  }
  add_message(out, codes::kIrSummary, "EM run " + named(em.newest->run) + " and IR run " + named(ir.newest->run) +
                                          " have no failures");
  out.result = so::Result::pass;
  return out;
}

so::ProviderOutcome ReliabilityItemProvider::run(const so::ProviderInput& input) {
  if (input.files == nullptr || input.top.empty()) {
    so::ItemOutcome out;
    add_message(out, codes::kVisNoRun, "not run: the checklist found no top cell to look up runs for");
    return out;
  }
  return evaluate(*input.files, input.top, input.spec != nullptr ? *input.spec : so::ItemSpec{}, &input);
}

void register_signoff_item(so::ProviderRegistry& registry, editor::EditorState& editor, platform::Path project) {
  registry.set_reliability(std::make_shared<ReliabilityItemProvider>(editor, std::move(project)));
}

RegisterProviders snapshot_signoff_item(const editor::EditorState& editor, platform::FileSystem& files,
                                        platform::Path project) {
  auto design = std::make_shared<const DesignSnapshot>(snapshot_design(editor, files));
  return register_design(
      [design](const so::ProviderInput*, platform::FileSystem&, const std::string& top) {
        return design->cells.contains(top) ? *design : not_open(design->technology, top);
      },
      std::move(project));
}

RegisterProviders saved_signoff_item(const editor::EditorState& editor, platform::PlatformServices services,
                                     bool magic_compat, platform::Path project) {
  return register_design(
      [&editor, services, magic_compat](const so::ProviderInput* input, platform::FileSystem& files,
                                        const std::string& top) {
        return input != nullptr ? saved_design(*input, editor, services, magic_compat, files, top)
                                : unavailable("there is no checklist run");
      },
      std::move(project));
}

}  // namespace hefesto::reliability
