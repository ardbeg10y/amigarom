#!/usr/bin/env bash
# Run as WSL root. Mount a private /tmp only in this process namespace so
# Xvfb does not try to write to WSLg's shared read-only X11 socket directory.
set -euo pipefail
project_root="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd)"
if [[ "$(id -u)" != 0 ]]; then
    echo 'Run with wsl -d Ubuntu -u root -- bash tools/run_emulator_wsl.sh ...' >&2
    exit 1
fi
exec unshare --mount --propagation private bash -c '
    mount -t tmpfs -o mode=1777,nosuid,nodev tmpfs /tmp
    exec runuser -u jsopanen -- python3 "$@"
' amigarom "$project_root/tools/emulator_smoke.py" "$@"
