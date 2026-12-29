#!/usr/bin/env bash
# Keep the Linux build entry point shared by SDK users and performance jobs.
set -euo pipefail
exec bash "$(dirname -- "$0")/../../platform/windows/builtin/build.sh" "$@"
