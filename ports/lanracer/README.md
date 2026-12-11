# LAN Racer for AROS PPC64

LAN Racer is a standalone two-player console race on an original course called
Switchyard. The cars race through eight gates over 9,500 distance units. Each
gate changes your speed based on your lane. The first car across the finish
wins, and both players can drive to the finish. Races end after 900 updates
if a car is still on the course. The executable needs no game data files.
The same race is also available in `scr-game-aros` with the `TCP` subcommand
and an AROS window. [Integrated mode](../stuntcarracer/docs/TCP.md)

## Play

Start AROSTCP so `bsdsocket.library` is available on each machine. On the host,
use its own LAN IPv4 address. On the joining machine, use the same host address
and port. For example, on the private QEMU link used in the test:

```text
lanracer host 192.168.77.1 17765
lanracer join 192.168.77.1 17765
```

The host drives Red and the guest drives Blue. Press W to accelerate, S to
brake or X to coast. That setting remains selected until the next command.
Use 1, 2 or 3 to select a lane, or A and D to move one lane at a time. The
console shows the two cars' distance and your next gate's preferred lane.
Press Q to leave. Add `AUTO` after the port on either command to use its
automatic driver without an interactive console.

The host advances the race once per pair of inputs and sends the resulting
state. The guest verifies every update locally and acknowledges the finish
before the host confirms it. Either side can end the session on a disconnect
or a stalled connection. This mode is intended for a private LAN.

## Build and test

Build under WSL with the MACPPC AROS PPC64 SDK:

```sh
export AROS_PPC64_SDK=/path/to/aros-ppc64-sdk
cmake -S ports/lanracer -B "$PWD/private/lanracer-ppc64" \
  -DCMAKE_BUILD_TYPE=Release \
  -DCMAKE_TOOLCHAIN_FILE="$PWD/ports/stuntcarracer/cmake/aros-ppc64.cmake"
cmake --build "$PWD/private/lanracer-ppc64"
```

The test runner uses the same Kaffeine source, built AROS modules, firmware
and kernel inputs as the [PPC64 TCP smoke test](../stuntcarracer/docs/TCP.md).
It embeds the native executable in each guest and connects their emulated
Ethernet interfaces on a private QEMU link.

```sh
python3 ports/lanracer/tests/qemu_race.py \
  --source "$AROS_SOURCE" --build "$AROS_BUILD" --sdk "$AROS_PPC64_SDK" \
  --firmware "$FIRMWARE" --kernel-inputs "$KERNEL_INPUTS" \
  --probe "$PWD/private/lanracer-ppc64/lanracer" \
  --output "$PWD/private/lanracer-qemu-keyboard" --keyboard
```

The output directory must be new. Omit `--keyboard` for the automatic-driver
test and use another output directory. The runner reconstructs the complete
TCP stream from both captures and verifies that it agrees with both guests'
finish reports. Physical G5 networking remains untested.
