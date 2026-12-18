#!/usr/bin/env bash
# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 The Hefesto Authors
#
# `librelane` in the pinned LibreLane image, for the live cases of the librelane-fixtures job
# (openspec/changes/m10-digital-flow task 6.5; live.py). hefesto-cli registers this script as a native
# installation (`flow install add live native <this script> -env LIBRELANE_IMAGE=<image@digest>`), so
# `hefesto-cli --flow-run` launches LibreLane exactly as it launches a local one: same arguments, working
# directory and PDK_ROOT. The working directory, PDK_ROOT and the folders of LIBRELANE_MOUNTS (space-separated)
# are mounted at their own paths; the container has no network and runs as the calling user, so the run
# directory stays writable for hefesto-cli's records. CI only: never run on a developer machine.
set -euo pipefail

image="${LIBRELANE_IMAGE:?LIBRELANE_IMAGE must name the pinned image}"
mounts=(-v "$PWD:$PWD")
if [ -n "${PDK_ROOT:-}" ]; then
  mounts+=(-v "$PDK_ROOT:$PDK_ROOT:ro")
fi
for dir in ${LIBRELANE_MOUNTS:-}; do
  mounts+=(-v "$dir:$dir")
done
exec docker run --rm --network=none --user "$(id -u):$(id -g)" -e HOME=/tmp -e USER=librelane -e TZ=UTC \
  -e LC_ALL=C.UTF-8 --tmpfs /tmp:exec,mode=1777 "${mounts[@]}" -w "$PWD" "$image" librelane "$@"
