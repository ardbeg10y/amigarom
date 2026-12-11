# Emulator test-engine patches

`0001-akiko-media-cache.patch` applies to FS-UAE v3.2.35, commit
`4ae7ddaec50b567ed80d71ffbff067cb58e945a3`. It invalidates the host Akiko
sector cache when media changes. Without this fix, replacing a disc can return
sectors from the previous disc at the same LBA.

`0002-wd-multi-lun.patch` adds independent hardfile backing for WD targets/LUNs,
configured as `scsiTARGET@LUN`. The stock backend only accepts LUN 0.

`0003-storage-fault-cache-tests.patch` adds an opt-in Linux/WSL fixture and fixes
NCR ABRT request cleanup. `0004-storage-retry-exhaustion.patch` adds persistent
transient errors, write faults and recovery tracing. Set `AMIGAROM_STORAGE_TEST`
only with the dedicated scratch images: reserved sectors 16–63 are volatile,
and selected LBAs trigger deterministic errors. SYNCHRONIZE CACHE commits that
overlay and calls host fsync. Normal regression runs explicitly disable it.
The fixture does not model physical disk firmware or failures during ongoing DMA.

`0005-active-dma-faults.patch` adds a separate `AMIGAROM_DMA_TEST` fixture.
Reserved LBAs 64–81 exercise phase errors and silent stalls after 256 actual
DMA bytes, for reads and writes. The controller keeps 256 bytes pending until
driver recovery/cancellation; traces verify outstanding NCR request cleanup.

`0006-storage-interrupt-wire-tests.patch` independently enables
`AMIGAROM_IRQ_TEST`: suppress/delay controller interrupt delivery while target
status/data complete normally, discard reset-invalidated callbacks, and pulse
shared PORTS after cancelled/completed commands. The guest uses reserved
LBAs 88–93 and a restored flush marker at 120. Other shared interrupt sources
can service pending storage status before a delayed wire callback fires.

`0007-slow-status-interrupt-stress.patch` adds `AMIGAROM_STRESS_TEST`, postponing
final controller status publication while independent shared PORTS pulse trains
run every four scanlines. Generation checks discard reset-invalidated status
callbacks. Test LBAs 101–106, 112 and 121 are below the filesystem partition.
Data/backend work occurs before delayed status; this does not model slow byte
delivery or roll back acknowledged writes. Both high/low chain observers count
actual interrupt service; scheduled pulses can coalesce.

These are FS-UAE GPL v2 source patches, separate from the AROS ROM and its APL
series. Modified LSI53C710 source retains its LGPL notice. The installed emulator
and earlier two-patch binary are preserved. Build the current test engine with
`tools/build_fs_uae.sh`; source, patch and executable hashes are recorded in
`analysis/emulator/emulator-deadline-build.json`. Earlier manifests retain their
original binary identities. See `analysis/STORAGE-RECOVERY.md` for accepted tests.
The preserved r18 DMA/cancellation results are in `analysis/DMA-CANCELLATION.md`.
The preserved r19 IRQ/watchdog/race results are in `analysis/STORAGE-INTERRUPTS.md`.
The latest deadline/storm results are in `analysis/SCSI-DEADLINES.md`.
