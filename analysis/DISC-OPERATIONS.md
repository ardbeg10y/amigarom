# Disc operations in AROS Universal Kickstart r3

Tested on 24 November 2026 in FS-UAE 3.2.35. The same floppy and optical
media ran against r2 and r3. The runners verified the loaded ROM images,
recorded the actual eject and insert actions, and saved the guest's serial
results. [r3 ROM files](../artifacts/universal-kickstart-r3/README.md) ·
[Machine-readable evidence](emulator/disc-operations-20261124/evidence.json).

## Native floppy swaps

The r2 driver could detect removal through `TD_CHANGESTATE` without
advancing the change count or notifying listeners. That path also left
decoded tracks from disk A in the cache. The extended command check used
the reverse comparison and accepted stale `ETD_READ` and `ETD_WRITE`
requests. The controlled stale write changed a sector on disposable disk B.

r3 uses the same media transition for status queries, data operations and
periodic polling. Removal drops both cache layers for the affected unit.
The driver checks the current change count before extended commands touch
the disk. Change listeners can query the count without acquiring the disk
resource. The Amiga device interface defines `iotd_Count` as the maximum
acceptable change count. [Source patch](../patches/0023-amiga-floppy-media-generation.patch) ·
[Amiga trackdisk interface](https://amigadev.elowar.com/read/ADCD_2.1/Devices_Manual_guide/node00DE.html).

On a stock A500, r2 passed seven checks and failed eight. r3 passed all 15,
including a read of disk B after rejecting a stale write request and calling
`CMD_UPDATE`. The r3 replacement image matched the input byte for byte.
The 15 checks also passed on A500+ and A1200.
[r2 control](emulator/disc-operations-20261124/floppy-r2-swap/run.json) ·
[r3 result](emulator/disc-operations-20261124/floppy-r3-swap/run.json) ·
[A500+ result](emulator/disc-operations-20261124/a500plus-stock-r3-swap/run.json) ·
[A1200 result](emulator/disc-operations-20261124/a1200-r3-swap/run.json) ·
[r3 serial output](emulator/disc-operations-20261124/floppy-r3-swap/guest-serial.log).

## CD eject during audio

The CD32 could lose its disc while waiting for an audio completion packet.
r3 completes the outstanding audio request with `CDERR_NoDisk` when the
controller reports removal. It also ignores late playback-state reports
while empty and avoids sending a stop command for an already completed
request. [Source patch](../patches/0024-cd32-eject-playback-completion.patch).

The original CD32 r2 control failed the active-audio eject check. r3 passed
it, and CDTV passed on both releases. Both r3 models reported no disc for
an open file during eject, rejected its use on disk B, and read disk B's
own file. [CD32 r2 control](emulator/disc-operations-20261124/cd32-r2-swap-control/guest-serial.log) ·
[CD32 r3](emulator/disc-operations-20261124/cd32-r3-swap/guest-serial.log) ·
[CDTV r3](emulator/disc-operations-20261124/cdtv-stock-r3-swap/guest-serial.log).

## Repeated CD swaps and original file handles

The A → B → A test passed all 17 checks on r3. It verified that the old
file handle resumed on disc A, replacement data was isolated, and a
cancelled change listener received no further notifications. The CD32
run used the workspace's patched FS-UAE. The CDTV run used stock FS-UAE.
[CD32 r3](emulator/disc-operations-20261124/cd32-r3-repeat-patched-fsuae/guest-serial.log) ·
[CDTV r3](emulator/disc-operations-20261124/cdtv-r3-repeat-stock-fsuae/guest-serial.log).

Stock FS-UAE 3.2.35 returned disc B's cached volume label after disc A
was reinserted on CD32. CDFS correctly rejected the old handle based on
that label. The existing Akiko emulator patch clears the host sector
cache on media changes. On the same patched emulator, r2 passed
reinsertion and still failed active-audio eject. Run repeated CD32 swaps
with the workspace emulator.
[Volume trace](emulator/disc-operations-20261124/cd32-volume-trace/guest-serial.log) ·
[r2 patched-emulator control](emulator/disc-operations-20261124/cd32-r2-repeat-patched-fsuae/guest-serial.log) ·
[Akiko cache patch](../emulator-patches/0001-akiko-media-cache.patch) ·
[FS-UAE build recipe](../tools/build_fs_uae.sh).

## Regression coverage

The full r3 classic matrix passed 746 checks across 31 FS-UAE runs. The
original Alien Breed 3D disc still reached its manual-code prompt on CD32.
[Classic matrix results](emulator/universal-kickstart-r3/compatibility.json) ·
[Game boot screenshot](emulator/disc-operations-20261124/alienbreed3d-r3/062.0-screen.png).

## Hardwired

The separate A500+ test ejected disk 1, ran with DF0 empty, then inserted
disk 2. FS-UAE confirmed both actions. The demo never reached a later scene
on either AROS r2 or original Kickstart 1.3. The debugger caught the demo
running its own controller code at the disk prompt. A later trace identified
the right mouse button wait, and the corrected input sequence plays from
native floppies on r3. [Hardwired follow-up](HARD-DEMOS.md) ·
[Earlier AROS run](emulator/disc-operations-20261124/hardwired-eject-r2/run.json) ·
[Kickstart 1.3 control](emulator/disc-operations-20261124/hardwired-eject-ks13/run.json) ·
[Game and demo results](GAMES-AND-DEMOS.md) ·
[Hardwired WHDLoad install](https://www.whdload.de/demos/CrionicsSilents_Hardwired.html).

## Reproduction

From the workspace in Ubuntu WSL, build fresh fixtures as the regular user.
The smoke runner uses isolated emulator sessions.

~~~sh
fixtures="$HOME/.cache/amigarom/disc-swap-retest"
mkdir "$fixtures"
bash tools/prepare_floppy_swap_media.sh "$fixtures/floppy"
python3 tools/prepare_audio_media.py --swap-stress --output "$fixtures/optical"

sudo bash tools/run_emulator_wsl.sh a500-stock \
  --rom artifacts/universal-kickstart-r3/aros-universal-kickstart.rom \
  --floppy "$fixtures/floppy/disk-A.adf" --floppy-swap "$fixtures/floppy/disk-B.adf" \
  --serial-results --output analysis/emulator/floppy-swap-retest --seconds 56

sudo bash tools/run_emulator_wsl.sh cd32 \
  --rom artifacts/universal-kickstart-r3/aros-universal-kickstart.rom \
  --cd "$fixtures/optical/disc-A.cue" --cd-swap "$fixtures/optical/disc-B.cue" \
  --emulator "$HOME/.cache/amigarom/fs-uae-deadline-source/fs-uae" \
  --capture-audio --output analysis/emulator/cd32-swap-retest --seconds 67
~~~

For CDTV use the `cdtv-stock` profile and `aros-cdtv-kickstart.rom`. Stock
FS-UAE can run the CDTV test.
