#!/bin/sh
# Repository-configured fsmonitor: writes a marker when run (COLLAB-GIT-03).
: > "${HEFESTO_FSMONITOR_MARKER:?}"
exit 1
