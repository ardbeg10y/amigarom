# Native PPC64 SCSIPrefs optimization

The r4 Power Mac G5 build uses a bounded parser for legacy and sealed SCSIPrefs
snapshots. It checks record counts, checksums, device and unit rules, duplicate
entries and deadline ranges without pulling in the standard C scanning engine.
Recovery validates the main file once and opens fallback files only when needed.
It validates and flushes the restored main file before removing staging copies,
and flushes staging changes when it deletes a file.

| Measurement | r3 | r4 | Improvement |
| --- | ---: | ---: | ---: |
| Validate a sealed snapshot | 240 µs | 165 µs | 1.45× |
| Recover with a valid main file and no staging copies | 755 µs | 300 µs | 2.52× |
| Native `SCSIPrefs` executable | 324,912 bytes | 304,352 bytes | 6.3% smaller |

Both variants ran in the same native big-endian PPC64 QEMU guest (`mac99`,
970FX) against a sealed 16-record snapshot on `RAM:`. The timings are medians of
five alternating-order pairs of 4,000 operations per variant, after 50 warm-up
operations in each batch. The test uses the guest's 50 Hz timer and calls the
utility's validation and recovery routines directly. These timings cover the
two operations on the RAM disk. [Benchmark log](../artifacts/powermac-ppc64-r4/evidence/benchmark-serial.log) ·
[Manifest and measurements](../artifacts/powermac-ppc64-r4/manifest.json).

Each variant passed the same 17 parser cases. The r4 functional suite passed
122 guest checks across 32 launches, covering the release boot, FAT disk-full
and short-write recovery, and nine deliberate interruptions. The recovered
FAT disks survived read-only restarts with identical image hashes and passed
`fsck.fat` audits. The classic 68k utility rebuilt byte for byte against r24.
Physical Power Mac G5 validation remains open. [FAT error log](../artifacts/powermac-ppc64-r4/evidence/fat-errors-serial.log) ·
[Interruption test method](POWERMAC-PPC64-INTERRUPTIONS.md).

To reproduce the build, benchmarks and functional checks from WSL with the
workspace's PPC64 SDK, use a fresh output directory.

```sh
python3 tools/build_ppc64_boot.py --accept-updated-inputs --output /tmp/amigarom-ppc64-verify
```

The build uses the frozen r3 source as its benchmark baseline. The optional
`--package` argument copies the tested release and evidence to a fresh
directory. [r4 boot guide](../artifacts/powermac-ppc64-r4/README.md).
