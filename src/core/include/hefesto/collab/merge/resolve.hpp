// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Resolving conflicts by hand (capability hefesto-collaboration-and-diff
// "Document sync", two-way resolution, and "Git-friendly workflow", the
// merge helper's conflicts; Q-COLLAB-10, -20; openspec/changes/
// m10-diff-collab design D7, D10, D11). Both kinds give a list of choices,
// each "mine" or "theirs", and a cell file once every choice is made:
//
//   resolve_versions()  two versions of a cell without a common base (a sync
//                       conflict): one choice per difference region of
//                       their diff, and one per changed label, port,
//                       property or element, which have no region. Regions
//                       that share a changed instance are one choice.
//   resolve_sidecar()   the merged file and its conflict sidecar: one choice
//                       per conflict; the file already holds mine (ours).
//
// Versions of different technologies, or of one that is not installed, are
// not mixed: they are one choice for the whole cell.
//
// Owner: SYNC.

#pragma once

#include <cstddef>
#include <cstdint>
#include <map>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "hefesto/collab/merge/merge.hpp"
#include "hefesto/collab/merge/sidecar.hpp"
#include "hefesto/collab/snapshot/snapshot.hpp"
#include "hefesto/diag/outcome.hpp"

namespace hefesto::tech {
class Technology;
}

namespace hefesto::collab {

enum class Take : std::uint8_t { undecided, mine, theirs };

/// One thing to decide.
struct Choice {
  /// `region`, or a conflict kind (Conflict::kind).
  std::string kind;
  std::string where;        // the plane or key; empty for a region
  std::optional<Box> box;   // on Resolution::scale()
  /// The difference regions decided together, numbered from 0 in reading
  /// order (`region` only).
  std::vector<std::size_t> regions;
  /// What differs: `metal1 only in mine`, `metal1 only in theirs`, `metal1
  /// differs`, `inv_0 moved`.
  std::vector<std::string> changes;
  /// Why theirs cannot be taken, when it cannot.
  std::optional<diag::Diagnostic> mine_only;
};

/// The choices and what each does to the cell.
class Resolution {
 public:
  [[nodiscard]] const std::vector<Choice>& choices() const noexcept { return choices_; }
  [[nodiscard]] const Grid& scale() const noexcept { return mine_.grid; }

  /// The cell file with `takes` (one per choice) applied. A result that is
  /// one of the versions whole is that version's text, byte for byte.
  /// COLLAB-MERGE-009 when a choice is open or cannot be taken;
  /// COLLAB-MERGE-003 when the result cannot be built.
  [[nodiscard]] diag::Outcome<std::string> result(std::span<const Take> takes) const;

 private:
  friend class ResolutionBuilder;

  /// Taking theirs in one type's paint: what goes and what comes.
  struct PaintEdit {
    std::vector<Box> erase;
    std::vector<Box> add;
    std::vector<Tri> erase_tris;
    std::vector<Tri> add_tris;
  };
  template <typename V>
  struct RecordEdit {
    std::optional<V> mine;
    std::optional<V> theirs;
  };
  template <typename V>
  using NamedEdit = std::pair<std::string, std::optional<V>>;
  struct Edit {
    std::map<std::string, PaintEdit> paint;
    std::vector<RecordEdit<UseRec>> uses;
    std::vector<RecordEdit<LabelRec>> labels;
    std::vector<NamedEdit<PropertyRec>> properties;
    std::vector<NamedEdit<ElementRec>> elements;
  };

  static void apply(const Edit& edit, Snapshot& cell);

  std::string mine_text_;
  std::optional<std::string> theirs_text_;  // taken when every choice is theirs
  Snapshot mine_;
  std::int64_t theirs_timestamp_ = 0;
  TypePaint theirs_check_;  // theirs' kCheckPaint, kept with any of theirs (Q-COLLAB-30)
  const tech::Technology* tech_ = nullptr;
  std::vector<Choice> choices_;
  std::vector<Edit> edits_;  // one per choice
};

/// The choices between two versions of one cell. `tech` must outlive the
/// result; nullptr when the technology is not installed. COLLAB-MERGE-004
/// when a version cannot be read completely; COLLAB-LIMIT-003 when they
/// differ in too many regions.
[[nodiscard]] diag::Outcome<Resolution> resolve_versions(std::string_view mine, std::string_view theirs,
                                                         const tech::Technology* tech, const MergeOptions& options);

/// The choices of a merge's sidecar over the merged file `merged`.
/// `theirs_file` is theirs' whole file when the host can still read it; a
/// `technology` or `no-technology` conflict needs it to take theirs.
[[nodiscard]] diag::Outcome<Resolution> resolve_sidecar(std::string_view merged, const Sidecar& sidecar,
                                                        std::optional<std::string> theirs_file,
                                                        const tech::Technology* tech, const MergeOptions& options);

}  // namespace hefesto::collab
