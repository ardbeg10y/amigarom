/* Sparse target and multiple-LUN-per-target WD SCSI tests. MIT license. */
#include <exec/memory.h>
#include <exec/errors.h>
#include <devices/trackdisk.h>
#include <proto/exec.h>
#include <string.h>

static int failures;
static void say(const char *s) { while (*s) RawPutChar(*s++); RawPutChar('\n'); }
static void check(int okay, const char *s)
{
    const char *p = okay ? "PASS " : "FAIL ";
    while (*p) RawPutChar(*p++);
    say(s);
    if (!okay) failures++;
}

/* (target, lun) -> unit = target + 10 * lun: 1:0=1, 1:2=21, 3:4=43, 5:6=65 */
static const UBYTE units[] = {1, 21, 43, 65};
static const ULONG sectors[] = {32768, 40960, 49152, 57344};

int main(void)
{
    struct MsgPort *port = CreateMsgPort();
    struct IOStdReq *io = (APTR)CreateIORequest(port, sizeof(*io));
    UBYTE *buffer = AllocMem(512, MEMF_PUBLIC);
    UBYTE *saved = AllocMem(512 * 4, MEMF_PUBLIC);
    ULONG i, j, phase;

    say("AMIGAROM_GUEST_TEST_BEGIN");
    if (!io || !buffer || !saved) {
        check(0, "test allocations");
        return 20;
    }

    for (i = 0; i < 4; i++) {
        struct DriveGeometry g = {0};
        LONG error = OpenDevice("scsi_a3000.device", units[i], (APTR)io, 0);
        check(!error, "open sparse SCSI target:LUN");
        if (error) continue;
        io->io_Command = TD_GETGEOMETRY;
        io->io_Length = sizeof(g);
        io->io_Data = &g;
        check(!DoIO((APTR)io) && g.dg_TotalSectors == sectors[i],
              "sparse target:LUN capacity matches image");
        io->io_Command = CMD_READ;
        io->io_Offset = 8 * 512;
        io->io_Length = 512;
        io->io_Data = buffer;
        check(!DoIO((APTR)io) && !memcmp(buffer, "AMIGAROM_LUN_", 13) &&
              buffer[13] == '0' + units[i] % 10 && buffer[14] == '0' + units[i] / 10,
              "sparse target:LUN media marker");
        io->io_Offset = 9 * 512;
        io->io_Data = saved + i * 512;
        check(!DoIO((APTR)io), "save reserved scratch sector");
        CloseDevice((APTR)io);
    }

    for (phase = 0; phase < 3; phase++) {
        for (i = 0; i < 4; i++) {
            if (OpenDevice("scsi_a3000.device", units[i], (APTR)io, 0)) {
                check(0, "reopen sparse target:LUN");
                continue;
            }
            io->io_Offset = 9 * 512;
            io->io_Length = 512;
            io->io_Data = buffer;
            io->io_Command = phase == 1 ? CMD_READ : CMD_WRITE;
            if (phase == 0) {
                for (j = 0; j < 512; j++) buffer[j] = (UBYTE)(j ^ units[i] ^ 0x5a);
            }
            if (phase == 2) io->io_Data = saved + i * 512;
            {
                LONG error = DoIO((APTR)io);
                if (phase == 1) {
                    for (j = 0; j < 512; j++) {
                        if (buffer[j] != (UBYTE)(j ^ units[i] ^ 0x5a)) error = 1;
                    }
                }
                check(!error && io->io_Actual == 512,
                      phase == 0 ? "write sparse target:LUN" :
                      phase == 1 ? "cross-LUN read-back isolation" :
                                   "restore original sparse sector");
            }
            CloseDevice((APTR)io);
        }
    }

    check(OpenDevice("scsi_a3000.device", 0, (APTR)io, 0) != 0,
          "empty target 0:0 rejected");
    check(OpenDevice("scsi_a3000.device", 11, (APTR)io, 0) != 0,
          "missing intermediate LUN 1:1 rejected");

    say(failures ? "AMIGAROM_GUEST_TEST_FAIL" : "AMIGAROM_GUEST_TEST_PASS");
    FreeMem(buffer, 512);
    FreeMem(saved, 2048);
    DeleteIORequest((APTR)io);
    DeleteMsgPort(port);
    return failures ? 20 : 0;
}
