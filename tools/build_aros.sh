#!/usr/bin/env bash
# Build recipe for a Linux/WSL host with AROS build prerequisites installed.
# This script builds upstream AROS. It does not combine reference ROM binaries.
set -euo pipefail
project_root="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd)"
source_dir="${AROS_SOURCE_DIR:-$project_root/private/aros-source}"
build_dir="${AROS_BUILD_DIR:-$project_root/private/aros-build}"
revision=656d2825b63dce8e3acca5e139197864169dc209
export SOURCE_DATE_EPOCH="${SOURCE_DATE_EPOCH:-1700000000}"
export ZERO_AR_DATE=1
export TZ=UTC
for program in git make gcc g++ autoconf python3; do
    command -v "$program" >/dev/null || { echo "Missing build prerequisite: $program" >&2; exit 1; }
done
if [[ -d "$source_dir" ]]; then
    actual_revision="$(git -C "$source_dir" rev-parse HEAD)"
    [[ "$actual_revision" == "$revision" ]] || { echo "Existing source is not the pinned revision; choose an empty AROS_SOURCE_DIR." >&2; exit 1; }
else
    mkdir -p -- "$source_dir"
    git -C "$source_dir" init
    git -C "$source_dir" remote add origin https://github.com/aros-development-team/AROS.git
    git -C "$source_dir" fetch --depth=1 origin "$revision"
    git -C "$source_dir" checkout --detach FETCH_HEAD
fi
# Catalogs and some filesystem sources are pinned git submodules. A shallow
# parent checkout alone leaves them empty and can cause missing MSG_* constants.
git -C "$source_dir" submodule update --init --recursive --depth=1 --jobs=8
python3 "$project_root/tools/aros_patches.py" "$source_dir" --apply
mkdir -p -- "$build_dir"
cd -- "$build_dir"
"$source_dir/configure" --target=amiga-m68k "$@"
make -j "${JOBS:-2}" kernel-link-amiga-m68k
echo "Built from $revision. Validate both ROM banks before any boot/flash use."
find "$build_dir" -type f \( -name aros-amiga-m68k-rom.bin -o -name aros-amiga-m68k-ext.bin \) -print -exec sha256sum {} \;
