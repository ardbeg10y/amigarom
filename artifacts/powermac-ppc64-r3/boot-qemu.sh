#!/usr/bin/env bash
# SPDX-License-Identifier: MIT
set -euo pipefail

image_dir=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)
firmware=${OPENBIOS_PPC:-"$HOME/.cache/macppc-pr49/openbios-ppc"}
disk=
write_disk=false
while (($#)); do
    case "$1" in
        --disk)
            if (($# < 2)); then
                printf '%s\n' '--disk needs a raw disk image path.' >&2
                exit 2
            fi
            disk=$2
            shift 2
            ;;
        --write) write_disk=true; shift ;;
        --help)
            printf '%s\n' 'Usage: bash boot-qemu.sh [--disk RAW_IMAGE [--write]]' \
                'A disk uses a temporary overlay by default. --write lets AROS change the source image.'
            exit 0
            ;;
        *) printf 'Unknown option %s\n' "$1" >&2; exit 2 ;;
    esac
done
if $write_disk && [[ -z "$disk" ]]; then
    printf '%s\n' '--write requires --disk RAW_IMAGE.' >&2
    exit 2
fi
if [[ ! -r "$firmware" || ! -r "$image_dir/kernel-qemu" ]]; then
    printf '%s\n' 'Keep this launcher beside kernel-qemu and set OPENBIOS_PPC to the tested firmware.' >&2
    exit 1
fi
options='econsole nofbcon nogfx netdebug=off'
sata=()
if [[ -n "$disk" ]]; then
    if [[ ! -f "$disk" || ! -r "$disk" ]] || { $write_disk && [[ ! -w "$disk" ]]; }; then
        printf 'Cannot use disk image %s\n' "$disk" >&2
        exit 1
    fi
    disk=$(realpath -- "$disk")
    drive="file=${disk//,/,,},format=raw,if=none,id=disk,cache=writeback"
    options+=' k2sata-test-sii3112'
    if $write_disk; then
        options+=' k2sata-write=on'
    else
        drive+=',snapshot=on'
    fi
    sata=(-device sii3112,id=sata -drive "$drive" -device ide-hd,drive=disk,bus=sata.0)
fi
exec qemu-system-ppc64 -M mac99,via=pmu -cpu 970fx -m 1024 \
    -bios "$firmware" -kernel "$image_dir/kernel-qemu" \
    "${sata[@]}" -append "$options" -display none \
    -monitor none -serial stdio -no-reboot -nic none
