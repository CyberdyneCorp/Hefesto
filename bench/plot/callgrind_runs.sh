#!/usr/bin/env bash
# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 The Hefesto Authors
#
# Runs the base and op scripts of one tool under callgrind, for the plot-bench and route-bench jobs of
# .github/workflows/perf.yml (m10-plot-route design D21, tasks 14.1 and 14.2).
#
#   callgrind_runs.sh TOOL PROFILE OUT LIST [JOBS]
#
# TOOL     hefesto (the executable in $HEFESTO_CLI) or magic (on the PATH: inside the reference image).
# PROFILE  the directory bench/plot/plot_bench.py or bench/route/route_bench.py --emit wrote.
# OUT      where callgrind.<tool>.<workload>.<base|op> and the logs go (the gates read them).
# LIST     lines "<directory> <workload> <tool>" (the --emit output); lines of other tools are skipped.
# JOBS     parallel runs (default 4); instruction counts do not depend on it.
# $VALGRIND  the valgrind executable (default: valgrind on the PATH).
#
# Each run gets its own copy of the workload's directory, because scripts write files (plots, saved
# cells), and its own empty Hefesto state folder (HEFESTO_STATE_DIR, outside that copy): at start-up
# hefesto-cli lists the crash-report folder of its state folder (m13-operations design D6), and a
# shared folder holds the crash records of the other runs alive at that moment, so the start-up cost
# of a run, and op minus base, would depend on which runs overlap (LEG-MZ-07 on PR #190: +22,784).
# magic is a wrapper script: callgrind traces into the Tcl interpreter it starts and the largest
# profile is kept (as the extract-bench job does). Exit status: non-zero when a run failed.
set -euo pipefail

tool=$1
profile=$(cd "$2" && pwd)
mkdir -p "$3"
out=$(cd "$3" && pwd)
list=$4
jobs=${5:-4}
valgrind=${VALGRIND:-valgrind}
export tool profile out valgrind

one() {
  local dir=$1 workload=$2 kind=$3
  local run script log
  run=$(mktemp -d)
  cp -r "$profile/$dir/." "$run/"
  mkdir "$run.state"
  script="$workload-$tool-$kind.tcl"
  log="$out/$tool.$workload.$kind.log"
  if [ "$tool" = hefesto ]; then
    (cd "$run" && HEFESTO_STATE_DIR="$run.state" \
      "$valgrind" --tool=callgrind --callgrind-out-file="$out/callgrind.hefesto.$workload.$kind" \
      "$HEFESTO_CLI" --no-log --magic -dnull -noconsole -norc "$script") > "$log" 2>&1
  else
    mkdir -p "$run.cg"
    (cd "$run" && "$valgrind" --tool=callgrind --trace-children=yes --callgrind-out-file="$run.cg/out.%p" \
      magic -dnull -noconsole -norc "$script") > "$log" 2>&1
    cp "$(ls -S "$run.cg"/out.* | head -1)" "$out/callgrind.magic.$workload.$kind"
    rm -rf "$run.cg"
  fi
  rm -rf "$run" "$run.state"
}
export -f one

awk -v t="$tool" '$3 == t { print $1, $2, "base"; print $1, $2, "op" }' "$list" \
  | xargs -P "$jobs" -L 1 bash -c 'set -euo pipefail; one "$@"' _
