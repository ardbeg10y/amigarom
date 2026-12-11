#!/usr/bin/env bash
# Compile an original 68000 guest test and create a minimal directory boot disk.
set -euo pipefail
project_root="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd)"
build_dir="${AROS_BUILD_DIR:-/home/jsopanen/.cache/amigarom/aros-build}"
tools_dir="$build_dir/bin/linux-x86_64/tools"
disk_dir="$project_root/artifacts/test-disk"
mkdir -p -- "$disk_dir/C" "$disk_dir/S" "$disk_dir/Devs" "$disk_dir/L" "$disk_dir/Libs" "$disk_dir/T"
# Precreate the append-only marker so OFS boot does not report a missing file.
: > "$disk_dir/boot-count.txt"
"$tools_dir/crosstools/m68k-aros-gcc" -Os -m68000 -msoft-float -static \
    "$project_root/tools/guest_smoke.c" -o "$disk_dir/guest-smoke.elf"
"$tools_dir/elf2hunk" "$disk_dir/guest-smoke.elf" "$disk_dir/C/GuestSmoke"
"$tools_dir/crosstools/m68k-aros-gcc" -Os -m68000 -msoft-float -static \
    "$project_root/tools/guest_reboot.c" -o "$disk_dir/guest-reboot.elf"
"$tools_dir/elf2hunk" "$disk_dir/guest-reboot.elf" "$disk_dir/C/GuestReboot"
"$tools_dir/crosstools/m68k-aros-gcc" -Os -m68000 -msoft-float -static \
    "$project_root/tools/guest_cpu_accel.c" -o "$disk_dir/guest-cpu-accel.elf"
"$tools_dir/elf2hunk" "$disk_dir/guest-cpu-accel.elf" "$disk_dir/C/GuestCpuAccel"
cat > "$disk_dir/S/Startup-Sequence" <<'EOF'
Echo "AMIGAROM_BOOT" >>SYS:boot-count.txt
Echo "AMIGAROM: running Exec/DOS/timer smoke checks"
Stack 32768
SYS:C/GuestSmoke
If WARN
  Echo "AMIGAROM: GUEST TEST FAILED"
Else
  Echo "AMIGAROM: GUEST TEST PASSED"
EndIf
SYS:C/GuestCpuAccel
If WARN
  Echo "AMIGAROM: CPU/ACCEL TEST FAILED"
Else
  Echo "AMIGAROM: CPU/ACCEL TEST PASSED"
EndIf
Echo "Review SYS:smoke-results.txt for individual checks."
EOF
sha256sum "$disk_dir/C/GuestSmoke"
