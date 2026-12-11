#!/usr/bin/env bash
# FS-UAE test engine: pinned source plus separately recorded local patches.
set -euo pipefail
project_root="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd)"
source_dir="${FS_UAE_SOURCE_DIR:-/home/jsopanen/.cache/amigarom/fs-uae-deadline-source}"
revision=4ae7ddaec50b567ed80d71ffbff067cb58e945a3
if [[ ! -d "$source_dir" ]]; then
    git init "$source_dir"
    git -C "$source_dir" remote add origin https://github.com/FrodeSolheim/fs-uae.git
    git -C "$source_dir" fetch --depth=1 origin "$revision"
    git -C "$source_dir" checkout --detach FETCH_HEAD
fi
[[ "$(git -C "$source_dir" rev-parse HEAD)" == "$revision" ]] || { echo 'Unexpected FS-UAE revision; existing source preserved.' >&2; exit 1; }
patch_args=()
for patch in "$project_root"/emulator-patches/[0-9][0-9][0-9][0-9]-*.patch; do
    patch_args+=(--patch "$patch")
done
python3 "$project_root/tools/aros_patches.py" "$source_dir" --apply "${patch_args[@]}"
cd -- "$source_dir"
./bootstrap
./configure --disable-jit
make -j "${JOBS:-12}"
python3 "$project_root/tools/record_emulator_build.py"
