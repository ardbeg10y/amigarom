# TCP transport for AROS PPC64

`scr_tcp` provides an IPv4 TCP stream with nonblocking listen, accept, connect,
read and write. Switchyard uses it from **TCP Host** and **TCP Join** in the
startup menu. Run `scr-game-aros` without arguments to open the menu. The
same menu opens with an explicit disk path and no practice track number.
TCP racing needs AROSTCP and the window needs a true-colour public screen
with `cybergraphics.library` V40 or later. Switchyard needs no disk image.

The mode has its own window, course and protocol. Both machines run the same
application. The host supplies the address and port to bind, and the other
player connects to that address and port. Each update takes one input from
each player. The host sends the resulting state, the guest verifies it, and
both endpoints acknowledge the finish. The app closes the socket at race end
and shows the result in the window. Escape or Q returns to the startup menu
after a menu-launched race. F10 or the close gadget exits. The CLI shortcuts
`scr-game-aros TCP host` and `scr-game-aros TCP join` still take an IPv4
address and port. On the CLI, `CONSOLE` selects the text interface and `AUTO`
selects an automatic driver.

Switchyard opens a 3D driver's-eye view during the race when the AROS Mesa
runtime is available. The elevated deck banks through a canyon and carries
the existing three lanes and eight gates. Press **V** to change between 3D
and the overhead course map.
The camera looks ahead from low in the driver's seat. The 3D buggy has
rearward-raked cage posts, a slim roof crossbar, exposed suspension and
a dashboard with a working speedometer and course-completion meter.
Full-width checkered START and FINISH gantries mark the elevated course.
Switchyard draws its menu and race into a 720×567 RGB frame. The compact race
header leaves a 702×482 Mesa viewport. The next gate and target lane
appear along the dashboard base.
The header map traces the bends of the course. The red and blue diamonds
mark both cars, the mint line marks your next gate, and the checkered marker
marks the finish.
The window fits the public screen on smaller desktops.
Waiting and results use the map. The game also uses the map if OpenGL cannot
start. Each player can choose their own view during a race.

Regenerate the embedded native buggy mesh from the viewer model with
`python3 -B ports/stuntcarracer/design/export_aros_buggy.py` from the workspace
root. The emulator needs only the application binary and the matching AROS
runtime libraries.

Build with the MACPPC SDK that includes `GL/gla.h` and `libGL.a`. On AROS,
use a matching kernel and the kit's `gl.library`, Mesa and Gallium libraries
and softpipe driver. `ENV:SYS/GL.default` selects `mesa3dgl26-0` for Mesa 26.
The QEMU runner's optional `--mesa-system /path/to/kit/system` stages these
files and checks that both guests render with OpenGL, including a view switch
on the host. Add `--rematch` with `--menu` to race twice on the same port in
the same guests. Mesa softpipe is a software renderer.
[Elevated course validation](../../../analysis/rea/stuntcarracer-ppc64-tcp-mesa-canyon.json)
[720×567 validation](../../../analysis/rea/stuntcarracer-ppc64-tcp-mesa-720x567.json)
[Compact dashboard validation](../../../analysis/rea/stuntcarracer-ppc64-tcp-compact-dashboard.json)
[Cockpit validation](../../../analysis/rea/stuntcarracer-ppc64-tcp-cockpit.json)
[Open-wheel cockpit validation](../../../analysis/rea/stuntcarracer-ppc64-tcp-open-wheel.json)
[Driver's-eye view validation](../../../analysis/rea/stuntcarracer-ppc64-tcp-driver-pov.json)
[Needle dashboard validation](../../../analysis/rea/stuntcarracer-ppc64-tcp-needle-dashboard.json)
[Minimap validation](../../../analysis/rea/stuntcarracer-ppc64-tcp-minimap.json)
[Cockpit instrument-pod validation](../../../analysis/rea/stuntcarracer-ppc64-tcp-cockpit-pods.json)
[Full-width buggy cockpit validation](../../../analysis/rea/stuntcarracer-ppc64-tcp-buggy-cowl.json)

The menu pre-fills TCP port `17765` and the host bind address `0.0.0.0`. With
that bind address, the guest still needs to enter the host's LAN IPv4 address.
Use Tab or the arrow keys to move between fields, Backspace to remove the
last character and Delete to clear a field. Enter validates the address
and port and connects. Escape cancels a connection attempt and returns to
the setup screen with the fields intact.

Two native AROS PPC64 guests started the port without arguments, selected
Host and Join, entered an address and nondefault port with USB keyboard input,
and completed the full eight-gate course. The host cancelled and retried before
the race. Both guests returned to the menu after seeing the results. The CLI
console run also completed with automatic drivers. The runner compares result logs and
reconstructs every race frame from each guest's Ethernet capture, including
throttle, brake, lane commands and final acknowledgements. For a rerun, use
the same AROS environment as the TCP smoke test below. Pass the updated
`scr-game-aros` as `--probe`, use `--scr-game`, and supply `--keyboard` and
`--cybergraphics /path/to/cybergraphics.library` for window input. Add
`--menu` to launch without arguments and fill in the two menu forms.
[Full race runner](../../lanracer/tests/qemu_race.py) ·
[Menu launch validation](../../../analysis/rea/stuntcarracer-ppc64-tcp-menu.json)

Build the `scr-tcp` target with the MACPPC SDK. The adapter opens
`bsdsocket.library` from the calling AROS task. Use the same task for socket
operations and close each descriptor before closing the library context. Socket
addresses and ports are passed in host byte order. The caller owns framing,
partial transfers, deadlines and disconnect policy. Read reports end of stream
separately from a temporary lack of data.

Enable `BUILD_TESTING` for the `scr-tcp-test` executable. Running it without
arguments tests loopback, including nonblocking accept and read, connect
completion, binary transfer and peer close. This passes on Linux with ASan/UBSan
and inside each native PPC64 AROS guest.

The network smoke test builds two boot images with matching MACPPC AROS modules.
AROSTCP publishes `bsdsocket.library` at runtime. Its NETTRACE process needs
`rexxsyslib.library` and `commodities.library` before startup can finish. Include
both in the boot archive's `Libs/` directory along with the C runtime libraries.
The isolated guests use `gmac.device` with QEMU's `sungem` NIC and a private Unix
datagram link. The guests have distinct MAC addresses and static IPv4 addresses
192.168.77.1 and 192.168.77.2. [QEMU network backend reference](https://www.qemu.org/docs/master/system/invocation.html)

The probe can run directly in the two guests once the stack is online. Start
the listener in the first guest, then connect from the second.

```text
RAM:C/scr-tcp-test listen 192.168.77.1 17764
RAM:C/scr-tcp-test connect 192.168.77.1 17764
```

Both ends verify 8,193 bytes of distinct binary data in each direction. The
server confirms EOF after the client closes. The runner verifies the payload
again by TCP sequence number in both Ethernet captures, along with the source
and destination MAC/IP addresses and TCP SYN, ACK and FIN flags.

To rerun with the prepared Kaffeine source tree and PPC64 build under WSL, set
`AROS_SOURCE`, `AROS_BUILD`, `AROS_PPC64_SDK`, `FIRMWARE` and `PROBE` to the
matching source, build, extracted SDK, OpenBIOS firmware and compiled probe.
`KERNEL_INPUTS` is the existing PPC64 ROM link command in a JSON manifest
with the `link_command` field. The local manifest is at
`~/.cache/amigarom/scr-ppc64-qemu-20261118/kernel-inputs.json`.

```sh
make -C "$AROS_BUILD" -j8 kernel-econsole-kobj \
  workbench-network-stacks-arostcp-bsdsocket workbench-network-common-c-miami \
  workbench-libs-rexxsyslib workbench-libs-commodities
python3 ports/stuntcarracer/tests/tcp_ppc64_qemu.py \
  --source "$AROS_SOURCE" --build "$AROS_BUILD" --sdk "$AROS_PPC64_SDK" \
  --firmware "$FIRMWARE" --kernel-inputs "$KERNEL_INPUTS" --probe "$PROBE" \
  --output "$PWD/private/scr-ppc64-tcp-two-guests"
```

Choose a fresh output directory. Each run preserves both boot images, guest
configuration, serial transcripts and packet captures. This validates native
TCP over emulated Ethernet. Physical G5 networking and gameplay synchronization
remain outside this test. [Validation results](../../../analysis/rea/stuntcarracer-ppc64-tcp-two-guests.json)
