#!/usr/bin/env bash
# API/header check only. This does not build or validate the PPC64 target.
set -euo pipefail
port_root="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd)"
compiler="${1:?Pass the absolute existing m68k-aros-gcc path}"
output="${2:?Pass a private output directory}"
mkdir -p -- "$output"
count=0
for module in scr_data scr_physics scr_input scr_audio scr_render scr_track scr_contact scr_dynamics scr_simulation scr_controls scr_scene scr_bridge scr_flow scr_hud scr_race scr_overlay scr_damage scr_mountains scr_visibility scr_segmentview scr_farview scr_trackdraw scr_opponentdraw scr_background scr_sourceframe scr_loop scr_target scr_aros scr_aros_audio aros_practice_main; do
    "$compiler" -std=gnu11 -Os -m68000 -msoft-float \
        -Wall -Wextra -Wpedantic -Wconversion -Werror -Wno-volatile-register-var \
        -I "$port_root/src" -c "$port_root/src/$module.c" \
        -o "$output/$module-m68k-api-check.o"
    count=$((count+1))
done
echo "PASS: $count translation units compile with existing AROS m68k SDK; API check only, not PPC64 validation"
