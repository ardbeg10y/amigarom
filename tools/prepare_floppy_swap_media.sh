#!/usr/bin/env bash
# Produce two disposable OFS disks with different data in the test sector.
set -euo pipefail
repo="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd)"
cache="$HOME/.cache/amigarom"
source_dir="${AROS_SOURCE_DIR:-$cache/aros-source}"
build_dir="${AROS_BUILD_DIR:-$cache/aros-build}"
sdk="$build_dir/bin/linux-x86_64/tools"
out="${1:?Choose a new output directory}"
mkdir -- "$out"
mkdir -p -- "$out/A/C" "$out/A/S" "$out/B"

"$sdk/crosstools/m68k-aros-gcc" -Os -m68000 -msoft-float -static \
    "$repo/tools/guest_floppy_swap.c" -o "$out/guest.elf"
"$sdk/elf2hunk" "$out/guest.elf" "$out/A/C/GuestFloppySwap"
printf 'Stack 32768\nSYS:C/GuestFloppySwap\n' > "$out/A/S/Startup-Sequence"
for name in A B; do
    "$sdk/copytoafs" "$out/disk-$name.adf" --type OFS --name "SWAP_$name" --size 1760 "$out/$name"
done
gcc "$source_dir/arch/m68k-amiga/boot/floppy/install.c" -o "$out/install-bootblock"
"$out/install-bootblock" "$out/disk-A.adf"
python3 - "$out" <<'PY'
from pathlib import Path
import sys

out = Path(sys.argv[1])
for name in 'AB':
    with (out / f'disk-{name}.adf').open('r+b') as disk:
        disk.seek(1759 * 512)
        disk.write(name.encode() * 512)
PY
sha256sum "$out/disk-A.adf" "$out/disk-B.adf"
