// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Internal interface of the `sim` command (sim/cmd/*.cpp): one Call per
// invocation, the option handlers by group, and the testbench helpers.
// Every failure raises a script error ("Return values and errors in
// scripts") and leaves the testbench unchanged.
//
// Owner: SIMCMD.

#pragma once

#include <functional>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "hefesto/cmd/command.hpp"
#include "hefesto/cmd/context.hpp"
#include "hefesto/diag/outcome.hpp"
#include "hefesto/sim/cmd/testbench_state.hpp"
#include "hefesto/sim/session.hpp"

namespace hefesto::editor {
struct EditorState;
}

namespace hefesto::sim::cmdimpl {

using Args = std::vector<std::string>;
using Result = cmd::CommandResult;

/// The pinned engine build's version (third_party/ngspice/pin.json, the
/// manifest's `<release>-hefesto<n>`): `sim engine` and job.json report it.
inline constexpr std::string_view kEngineVersion = "47-hefesto2";

/// The plot name of a job's vectors: the analysis named by its scale
/// (`tran1`, `ac1`, `noise1`, `op1`, `dc1`); job_store.cpp.
[[nodiscard]] std::string plot_name(std::span<const Vector> vectors);

/// Added in M9 R13 ("Final vector retrieval"): every plot of a job's
/// result (result_plots), oldest first, copied and named as a fresh ngspice
/// session names them: the plot's type (its engine plot name without the
/// trailing number; plot_name's for vectors that name no plot) numbered per
/// type from 1 (`op1`, `tran1`; `noise1`, `noise2`).
[[nodiscard]] std::vector<Plot> result_plot_list(const JobRecord& rec);
/// The names result_plot_list gives, without copying the vectors.
[[nodiscard]] std::vector<std::string> result_plot_names(const JobRecord& rec);

/// One `sim <option> <args...>` call.
class Call {
 public:
  Call(cmd::CommandContext& context, editor::EditorState& editor, std::string_view option, Args args);

  cmd::CommandContext& ctx;
  editor::EditorState& editor;
  Session& session;
  std::string option;  // the full option name
  Args args;           // the words after the option

  /// `Usage: sim <option> <syntax>` (SIM-CMD-001), raised.
  [[nodiscard]] Result usage() const;
  /// A raised failure with `code` and `text`.
  [[nodiscard]] static Result fail(std::string_view code, std::string text);
  [[nodiscard]] static Result fail(diag::Diagnostic error);
  /// The index of the keyword `word` selects in `names` (case-insensitive,
  /// exact name first, then a unique prefix).
  [[nodiscard]] static std::optional<std::size_t> keyword(std::string_view word,
                                                          const std::vector<std::string_view>& names);
  /// True in a session without a display (hefesto-cli, tests).
  [[nodiscard]] bool headless() const;

  /// The current testbench, or nullptr.
  [[nodiscard]] const Testbench* current() const;
  /// The current testbench, or SIM-CMD-005 `sim: no testbench; use "sim
  /// testbench new <name>"`.
  [[nodiscard]] diag::Outcome<const Testbench*> require_testbench() const;
  /// Applies `change` to a copy of the current testbench; on success the
  /// copy replaces it, `testbench.json` is saved and the change is one undo
  /// step. On failure nothing changes.
  [[nodiscard]] Result edit(const std::function<diag::Status(Testbench&, TestbenchExtras&)>& change);
  /// Replaces the whole testbench list (testbench new/select/delete) the same
  /// way; `saved` names the testbenches whose file is written, `removed` the
  /// one whose folder is deleted.
  [[nodiscard]] Result replace_all(std::vector<Testbench> next, const std::vector<std::string>& saved,
                                   const std::string& removed = {});

  /// The job manager, set up on first use over the session's worker host.
  JobManager& jobs();
  /// The result store, rooted at `sim/` on first use.
  ResultStore& results();
  /// Prepares the deck of `tb` (model lines from the PDK descriptor); `dut`
  /// is the layout DUT's post-processor (hook R2).
  [[nodiscard]] diag::Outcome<PreparedDeck> prepare_deck(const Testbench& tb, const DutPostProcessor& dut = {}) const;
  /// Appends `id` to the stored jobs.
  void remember_job(const JobId& id);
  /// Polls the jobs until every one of `ids` is final.
  void wait_for(const std::vector<JobId>& ids);
};

using Handler = Result (*)(Call&);

// Handlers, by file.
// testbench_cmds.cpp
Result testbench_cmd(Call& call);
Result dut_cmd(Call& call);
Result bind_cmd(Call& call);
Result source_cmd(Call& call);
Result extra_cmd(Call& call);
Result pdk_cmd(Call& call);
Result corner_cmd(Call& call);
Result analysis_cmd(Call& call);
Result save_cmd(Call& call);
Result option_cmd(Call& call);
Result deck_cmd(Call& call);
// job_cmds.cpp
Result run_cmd(Call& call);
Result status_cmd(Call& call);
Result job_control_cmd(Call& call);
Result jobs_cmd(Call& call);
Result plots_cmd(Call& call);
Result vectors_cmd(Call& call);
Result vector_cmd(Call& call);
Result measure_cmd(Call& call);
Result export_cmd(Call& call);
Result import_cmd(Call& call);
Result engine_cmd(Call& call);
/// Submits a prepared deck of `tb`; the job is remembered, and stored when
/// it ends.
[[nodiscard]] diag::Outcome<JobId> submit_deck(Call& call, const Testbench& tb, PreparedDeck deck);
/// `sim: job <id> <state>: <diagnostic>` for the first job of `ids`
/// (submission order) that did not complete; nullopt when all did.
[[nodiscard]] std::optional<Result> first_unfinished(Call& call, const std::vector<JobId>& ids);
// runset_cmds.cpp
/// `sim run -all`: a run set whose only dimension is the selected corner
/// set (simulation-corners "Corner dimension"); returns its point job ids.
Result run_corner_set(Call& call, const Testbench& tb, bool wait);
Result sweep_cmd(Call& call);
Result doe_cmd(Call& call);
Result runset_cmd(Call& call);
Result corners_cmd(Call& call);
Result mc_cmd(Call& call);
// meas_cmds.cpp (M9 R10, SIMMEAS task 15.4)
Result meas_cmd(Call& call);
Result spec_cmd(Call& call);
Result stats_cmd(Call& call);
/// A specification limit of `a` from word `i` (`min <lo>`, `max <hi>`,
/// `range <lo> <hi>`, `target <t> <tol>`); `next` is the word after it.
[[nodiscard]] diag::Outcome<Limit> read_limit(const Args& a, std::size_t i, std::size_t& next);
// stats_given.cpp (M9 R14, R14-SIM-2)
/// `sim stats given values|spec|yield|corr|stop ...`: the statistics of
/// "Measurement and statistics command options" on values given in the
/// call, without a run set (args[0] is `given`).
Result stats_given(Call& call);
/// `sim corners matrix <run set>`: the matrix rows with the testbench's
/// specifications (simulation-corners "Corner matrix").
Result corner_matrix_of(Call& call, const RunSet& rs);
/// M9 R10 (task 15.1, "Run set storage"): writes `simulations/<testbench>/
/// <run set id>/` (runset.json, base.spice, points.csv with the
/// measurements, and `p<index>/` with log.txt, deck.spice, job.json and,
/// as the run's `keep` allows, result.raw) once every point is final; a
/// stored run set is not written again. Returns false when a write failed
/// (the warning SIM-RUNSET-016 is emitted).
bool store_run_set_files(Call& call, RunSet& rs);
/// Added in M9 R13 (R10-PERF-3): the vectors of a run set's point that its
/// retention and its measurements still need once the point's job ended:
/// with `-keep none` or `measured`, the scale and the vectors its testbench's
/// measurements read (retained_vectors); nullopt (keep them all) for `all`
/// and `failing`, and for a point that always keeps its whole `result.raw`
/// (index 0 or a Monte Carlo nominal point under `none`).
[[nodiscard]] std::optional<std::vector<Vector>> point_vectors_to_keep(Call& call, const RunSet& rs, std::size_t index,
                                                                       const std::vector<Vector>& vectors);
/// The files of one run-set point in `folder` (job_store.cpp);
/// `raw_vectors` (nullptr: none) become result.raw.
bool store_point_files(platform::FileSystem& files, const platform::Path& folder, const JobRecord& rec,
                       const PreparedDeck& deck, const std::vector<Vector>* raw_vectors);
/// The corner levels of `rs` whose matrix verdict is fail or error.
[[nodiscard]] std::vector<std::size_t> failed_corner_levels(Call& call, const RunSet& rs);
// viewer_cmds.cpp
Result viewer_cmd(Call& call);
Result delegated_cmd(Call& call);

/// The syntax of `option` in "Subcommand table" (or the owning capability).
[[nodiscard]] std::string_view option_syntax(std::string_view option);

/// Values as script results: a list of strings, a real.
[[nodiscard]] cmd::Value list_value(const std::vector<std::string>& items);

/// Parses `-name value` options of `args` from `first`; `flags` take no
/// value. Unknown options and missing values are usage errors (nullopt).
struct Options {
  std::vector<std::pair<std::string, std::string>> values;  // option name -> value
  std::vector<std::string> flags;
  std::vector<std::string> positional;
  [[nodiscard]] const std::string* get(std::string_view name) const;
  [[nodiscard]] bool has(std::string_view name) const;
};
[[nodiscard]] std::optional<Options> parse_options(const Args& args, std::size_t first,
                                                   const std::vector<std::string_view>& with_value,
                                                   const std::vector<std::string_view>& flags);

/// A script list or comma list split into words (at most kMaxListItems,
/// else SIM-CMD-010).
[[nodiscard]] diag::Outcome<std::vector<std::string>> split_list(std::string_view word);

/// The testbench `prepare` gets (testbench_cmds.cpp): a raw source's deck
/// file read into Testbench::lines, otherwise the analysis cards there, and
/// the save mode as `.save` vectors and options.
[[nodiscard]] diag::Outcome<Testbench> compose_testbench(const Testbench& tb, platform::FileSystem& files);
/// The PDK corner table of `tb` with the user's corners merged, when its
/// PDK has a bundled table.
[[nodiscard]] std::optional<CornerTable> corner_table(const Testbench& tb);
/// The cards of the testbench's analyses, in order.
[[nodiscard]] diag::Outcome<std::vector<std::string>> analysis_cards(const Testbench& tb);

/// The model lines of the bundled descriptor of `pdk` at `corner` whose
/// files lie under one of `roots` (models.cpp); `store` receives that root.
[[nodiscard]] std::vector<std::string> descriptor_model_lines(platform::FileSystem& files, std::string_view pdk,
                                                              std::string_view corner,
                                                              const std::vector<std::string>& roots,
                                                              std::string& store);

/// Added in M9 R14 (R14-SIM-3): the optional variables' lines of the bundled
/// descriptor of `pdk` at `corner` in the PDK root `store` (models.cpp).
[[nodiscard]] std::vector<OptionalModelLine> descriptor_optional_lines(platform::FileSystem& files,
                                                                       std::string_view pdk, std::string_view corner,
                                                                       const std::string& store);

/// Persistence (persist.cpp): `simulations/<name>/testbench.json`.
[[nodiscard]] std::string testbench_json(const Testbench& tb);
[[nodiscard]] diag::Status save_testbench(platform::FileSystem& files, const Testbench& tb);
/// Records the undo step that swaps the testbench list `before` and `after`.
void record_testbench_undo(editor::EditorState& editor, platform::FileSystem& files, std::vector<Testbench> before,
                           std::vector<Testbench> after);
/// True when `name` can name a testbench folder (one safe path component).
[[nodiscard]] bool is_safe_testbench_name(std::string_view name);

}  // namespace hefesto::sim::cmdimpl
