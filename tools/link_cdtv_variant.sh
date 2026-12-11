#!/usr/bin/env bash
# Same compiled AROS components, with the extension bank linked at CDTV's F0.
# These mirror the final link/objcopy/romcheck rules in upstream mmakefile.src.
set -euo pipefail
project_root="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd)"
source_dir="${AROS_SOURCE_DIR:-/home/jsopanen/.cache/amigarom/aros-source}"
build_dir="${AROS_BUILD_DIR:-/home/jsopanen/.cache/amigarom/aros-build}"
tool_dir="$build_dir/bin/linux-x86_64/tools"
boot_dir="$build_dir/bin/amiga-m68k/gen/boot"
out="$build_dir/cdtv-variant"
mkdir -p -- "$out"
"$tool_dir/crosstools/m68k-aros-ld" -o "$out/aros-cdtv.elf" \
    -Map "$out/aros-cdtv.map" -T "$source_dir/arch/m68k-amiga/boot/aros-rom-final.ld" \
    --section-start .rom=0xf80000 --section-start .ext=0xf00000 \
    --section-start .ss=0x3f800 "$boot_dir/aros-amiga-m68k-reloc.elf"
for bank in rom ext; do
    "$tool_dir/crosstools/m68k-aros-objcopy" --output-target binary \
        --only-section=".$bank" --gap-fill 0xff "$out/aros-cdtv.elf" "$out/aros-cdtv-$bank.bin"
    "$build_dir/bin/linux-x86_64/gen/host/tools/romcheck" "$out/aros-cdtv-$bank.bin"
done
artifact_dir="${AROS_CDTV_OUTPUT_DIR:-$project_root/artifacts/cdtv}"
mkdir -p -- "$artifact_dir"
cp -- "$out/aros-cdtv-rom.bin" "$out/aros-cdtv-ext.bin" "$out/aros-cdtv.elf" "$out/aros-cdtv.map" "$artifact_dir/"
sha256sum "$out/aros-cdtv-rom.bin" "$out/aros-cdtv-ext.bin"
