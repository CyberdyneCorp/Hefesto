// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The Hefesto Authors
//
// Diagnostic codes COLLAB-GIT-* of the collab area, included by
// src/core/src/collab/codes.cpp (rows are sorted there). One line per code:
//   HEFESTO_COLLAB_CODE("COLLAB-TOPIC-NNN", error|warning|info|debug, "One-line summary.")
// Never renumber or reuse a code once released; regenerate the table of
// docs/diagnostics/codes/collab.md with `hefesto-cli --diagnostic-codes=collab`.
//
// Owner: GIT (openspec/changes/m10-diff-collab/design.md D3, D15).

HEFESTO_COLLAB_CODE("COLLAB-GIT-001", error, "The git found is older than 2.25; the git integration is disabled.")
HEFESTO_COLLAB_CODE("COLLAB-GIT-004", error, "A git revision cannot be read: the path is not in a repository, or no git service is available (hefesto-cli, iPadOS).")
HEFESTO_COLLAB_CODE("COLLAB-GIT-005", error, "git did not find the revision or the file in it, or answered something Hefesto cannot read.")
HEFESTO_COLLAB_CODE("COLLAB-GIT-006", error, "A revision is not passed to git: it is empty, too long, or not a plain commit, tag or branch name.")
