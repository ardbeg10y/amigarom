#!/usr/bin/env bash
# Create an 880 KiB OFS test disk and install the upstream AROS boot block.
set -euo pipefail
project_root="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd)"
source_dir="${AROS_SOURCE_DIR:-/home/jsopanen/.cache/amigarom/aros-source}"
build_dir="${AROS_BUILD_DIR:-/home/jsopanen/.cache/amigarom/aros-build}"
image="$project_root/artifacts/a500-test.adf"
[[ ! -e "$image" ]] || { echo 'Test ADF already exists; preserve it or choose a fresh artifact directory.' >&2; exit 1; }
gcc "$source_dir/arch/m68k-amiga/boot/floppy/install.c" -o "$build_dir/install-test-bootblock"
"$build_dir/bin/linux-x86_64/tools/copytoafs" "$image" --type OFS \
    --name AROS-ROM-Test --size 1760 "$project_root/artifacts/test-disk"
"$build_dir/install-test-bootblock" "$image"
sha256sum "$image"
