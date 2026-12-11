/* SPDX-License-Identifier: MIT */
#include <aros/asmcall.h>
#include <devices/trackdisk.h>
#include <exec/interrupts.h>
#include <proto/dos.h>
#include <proto/exec.h>

#define SECTOR_SIZE 512
#define TEST_OFFSET (1759UL * SECTOR_SIZE)

static struct IOExtTD *disk;
static UBYTE data[SECTOR_SIZE] __attribute__((aligned(4)));
static volatile ULONG changes_seen;
static unsigned failures;

static void say(const char *text)
{
    while (*text)
        RawPutChar(*text++);
    RawPutChar('\n');
}

static void check(BOOL passed, const char *message)
{
    const char *prefix = passed ? "PASS " : "FAIL ";
    while (*prefix)
        RawPutChar(*prefix++);
    say(message);
    if (!passed)
        ++failures;
}

static AROS_INTH1(changed, APTR, unused)
{
    AROS_INTFUNC_INIT
    ++changes_seen;
    return FALSE;
    AROS_INTFUNC_EXIT
}

static LONG call(UWORD command, ULONG offset, ULONG length, APTR buffer)
{
    disk->iotd_Req.io_Command = command;
    disk->iotd_Req.io_Offset = offset;
    disk->iotd_Req.io_Length = length;
    disk->iotd_Req.io_Data = buffer;
    disk->iotd_Req.io_Actual = 0;
    return DoIO((struct IORequest *)disk);
}

static ULONG generation(void)
{
    call(TD_CHANGENUM, 0, 0, NULL);
    return disk->iotd_Req.io_Actual;
}

static BOOL wait_for_state(ULONG state)
{
    for (unsigned attempt = 0; attempt < 2400; ++attempt) {
        if (!call(TD_CHANGESTATE, 0, 0, NULL) && disk->iotd_Req.io_Actual == state)
            return TRUE;
        Delay(1);
    }
    return FALSE;
}

static BOOL read_sector(UWORD command, ULONG count, UBYTE marker)
{
    disk->iotd_Count = count;
    if (call(command, TEST_OFFSET, sizeof(data), data) ||
        disk->iotd_Req.io_Actual != sizeof(data))
        return FALSE;
    for (unsigned i = 0; i < sizeof(data); ++i)
        if (data[i] != marker)
            return FALSE;
    return TRUE;
}

int main(void)
{
    struct MsgPort *port = CreateMsgPort();
    struct IOExtTD *listener = NULL;
    struct Interrupt interrupt = {0};

    say("AMIGAROM_GUEST_TEST_BEGIN");
    if (!port)
        return 20;
    disk = (APTR)CreateIORequest(port, sizeof(*disk));
    listener = (APTR)CreateIORequest(port, sizeof(*listener));
    if (!disk || !listener || OpenDevice((CONST_STRPTR)"trackdisk.device", 0, (APTR)disk, 0)) {
        check(FALSE, "open trackdisk.device");
        goto cleanup;
    }

    listener->iotd_Req.io_Device = disk->iotd_Req.io_Device;
    listener->iotd_Req.io_Unit = disk->iotd_Req.io_Unit;
    interrupt.is_Node.ln_Type = NT_INTERRUPT;
    interrupt.is_Code = (APTR)changed;
    listener->iotd_Req.io_Command = TD_ADDCHANGEINT;
    listener->iotd_Req.io_Data = &interrupt;
    listener->iotd_Req.io_Length = sizeof(interrupt);
    SendIO((APTR)listener);

    ULONG original = generation();
    check(read_sector(CMD_READ, original, 'A'), "read and cache disk A");
    check(read_sector(ETD_READ, ~0UL, 'A'), "ETD_READ accepts maximum generation");
    say("MEDIA_STAGE wait_eject");

    check(wait_for_state(1), "drive reports removal");
    ULONG removed = generation();
    check(removed == original + 1, "immediate removal advances generation");
    Delay(1);
    check(changes_seen == 1, "removal interrupt delivered once");
    check(call(CMD_READ, TEST_OFFSET, sizeof(data), data) == TDERR_DiskChanged,
          "empty drive rejects cached read");
    say("MEDIA_STAGE wait_insert_B");

    check(wait_for_state(0), "drive reports insertion");
    ULONG inserted = generation();
    check(inserted == removed + 1, "insertion advances generation once");
    Delay(1);
    check(changes_seen == 2, "insertion interrupt delivered once");
    disk->iotd_Count = original;
    check(call(ETD_READ, TEST_OFFSET, sizeof(data), data) == TDERR_DiskChanged &&
          disk->iotd_Req.io_Actual == 0, "stale ETD_READ rejected before transfer");
    for (unsigned i = 0; i < sizeof(data); ++i)
        data[i] = 'X';
    check(call(ETD_WRITE, TEST_OFFSET, sizeof(data), data) == TDERR_DiskChanged &&
          disk->iotd_Req.io_Actual == 0, "stale ETD_WRITE rejected before transfer");
    check(!call(CMD_UPDATE, 0, 0, NULL), "flush after rejected write");
    check(read_sector(ETD_READ, inserted, 'B'), "current ETD_READ returns disk B");
    check(read_sector(CMD_READ, inserted, 'B'), "normal cached read returns disk B");

    listener->iotd_Req.io_Command = TD_REMCHANGEINT;
    check(!DoIO((APTR)listener), "change interrupt unregisters");
    say(failures ? "AMIGAROM_GUEST_TEST_FAIL" : "AMIGAROM_GUEST_TEST_PASS");
    CloseDevice((APTR)disk);

cleanup:
    if (listener)
        DeleteIORequest((APTR)listener);
    if (disk)
        DeleteIORequest((APTR)disk);
    DeleteMsgPort(port);
    return failures ? 20 : 0;
}
