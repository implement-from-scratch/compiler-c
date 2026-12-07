#!/bin/sh
# Integration tests: compile every program in tests/programs with cmini and
# with the system C compiler, and compare what the two binaries do; check
# that every program in tests/errors is rejected with the expected message.
# Usage: tests/integration.sh ./cmini [wrapper...]
set -eu
APP=$1
shift
case "$APP" in
    /*) ;;
    *) APP="$(pwd)/$APP" ;;
esac
HERE=$(cd "$(dirname "$0")" && pwd)
exec python3 "$HERE/integration.py" "$APP" "$@"
