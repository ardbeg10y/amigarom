#!/usr/bin/env bash
# SPDX-License-Identifier: MIT
set -euo pipefail

image_dir=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)
firmware=${OPENBIOS_PPC:-"$HOME/.cache/macppc-pr49/openbios-ppc"}
if [[ ! -r "$firmware" || ! -r "$image_dir/kernel-qemu" ]]; then
    printf '%s\n' 'Keep this launcher beside kernel-qemu and set OPENBIOS_PPC to the tested firmware.' >&2
    exit 1
fi
exec qemu-system-ppc64 -M mac99,via=pmu -cpu 970fx -m 1024 \
    -bios "$firmware" -kernel "$image_dir/kernel-qemu" \
    -append 'econsole nofbcon nogfx netdebug=off' -display none \
    -monitor none -serial stdio -no-reboot -nic none
