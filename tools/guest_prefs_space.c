/* SCSIPrefs OFS exhaustion and short-write tests. MIT license. */
#include <exec/errors.h>
#include <dos/dosextens.h>
#include <proto/exec.h>
#include <proto/dos.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "native_scsi_deadlines.h"

ULONG __stack = 32768;
static const char *main_file = "SYS:S/SCSI.prefs";
static const char *temp_file = "SYS:S/SCSI.prefs.tmp";
static const char *backup_file = "SYS:S/SCSI.prefs.bak";
static const char *bad_file = "SYS:S/SCSI.prefs.bad";
static const char *filler = "SYS:S/filler";
static const char *reserve_file = "SYS:S/reserve";
static const char *stage_file = "SYS:S/space-stage";
static int failures;

static void serial(const char *line)
{
    while (*line) RawPutChar(*line++);
    RawPutChar('\n');
}

static int check(int okay, const char *label)
{
    const char *prefix = okay ? "PASS " : "FAIL ";
    while (*prefix) RawPutChar(*prefix++);
    serial(label);
    if (!okay) failures++;
    return okay;
}

static int exists(const char *path)
{
    BPTR lock = Lock(path, ACCESS_READ);
    if (lock) UnLock(lock);
    return lock != 0;
}

static int matches(const char *path, const char *expected)
{
    char data[1024];
    BPTR file = Open(path, MODE_OLDFILE);
    LONG length;
    if (!file) return 0;
    length = Read(file, data, sizeof(data));
    Close(file);
    return length == strlen(expected) && !memcmp(data, expected, length);
}

static int volume_flush(void)
{
    struct MsgPort *handler = DeviceProc("SYS:");
    return handler && DoPkt(handler, ACTION_FLUSH, 0, 0, 0, 0, 0) != DOSFALSE;
}

static LONG free_blocks(void)
{
    struct InfoData info;
    BPTR root = Lock("SYS:", ACCESS_READ);
    int okay = root && Info(root, &info);
    if (root) UnLock(root);
    return okay ? info.id_NumBlocks - info.id_NumBlocksUsed : -1;
}

static int fill_volume(LONG leave)
{
    static UBYTE data[488]; /* Bytes per OFS data block. */
    BPTR file = Open(filler, MODE_READWRITE);
    LONG available, written, error = 0;
    char marker[100];
    if (!file) return 0;
    if (Seek(file, 0, OFFSET_END) < 0) { Close(file); return 0; }
    for (unsigned i = 0; i < 4096; i++) {
        available = free_blocks();
        if (available < 0) break;
        SetIoErr(0);
        written = Write(file, data, sizeof(data));
        if (written != sizeof(data)) {
            error = IoErr();
            break;
        }
    }
    if (!Close(file) || !volume_flush()) return 0;
    /* An extension block can make the final whole-block write fail with one
     * block left. A separate empty file consumes that last directory block. */
    if (free_blocks() == 1) {
        file = Open("SYS:S/filler-tail", MODE_NEWFILE);
        if (!file || !Close(file)) return 0;
    }
    available = free_blocks();
    sprintf(marker, "PREFS_VOLUME_FULL %d %d", (int)available, (int)error);
    serial(marker);
    /* This AROS OFS handler maps data-block exhaustion to 103 on Write. */
    if (available != 0 || (error != ERROR_DISK_FULL && error != ERROR_NO_FREE_STORE)) return 0;
    if (leave && (!DeleteFile(reserve_file) || !volume_flush())) return 0;
    available = free_blocks();
    sprintf(marker, "PREFS_FREE_BLOCKS %d", (int)available);
    serial(marker);
    return available == leave;
}

static LONG utility(const char *device, const char *operation, const char *point)
{
    char command[256];
    if (point) {
        snprintf(command, sizeof(command), "C:SCSIPrefsTest fault-%s %s %s 0 %s short",
            operation, main_file, device, point);
    } else if (!strcmp(operation, "save")) {
        snprintf(command, sizeof(command), "C:SCSIPrefs save %s %s 0", main_file, device);
    } else {
        snprintf(command, sizeof(command), "C:SCSIPrefs %s %s", operation, main_file);
    }
    strcat(command, " >RAM:PrefsSpaceResult");
    return SystemTagList(command, NULL);
}

static void emit_diagnostic(void)
{
    BPTR file = Open("RAM:PrefsSpaceResult", MODE_OLDFILE);
    char text[512];
    LONG length;
    if (!file) return;
    length = Read(file, text, sizeof(text) - 1);
    Close(file);
    if (length > 0) {
        text[length] = 0;
        char *newline = strchr(text, '\n');
        if (newline) *newline = 0;
        serial(text);
    }
}

static int deadlines(struct IOStdReq *request, UWORD command, ULONG read, ULONG write, ULONG flush)
{
    struct NativeSCSIDeadlines config = {1, read, write, flush};
    request->io_Command = command;
    request->io_Data = &config;
    request->io_Length = sizeof(config);
    return !DoIO((APTR)request) && config.read_ms == read && config.write_ms == write && config.flush_ms == flush;
}

static void snapshot(char *out, const char *device, int newer, int peer)
{
    ULONG hash = 2166136261UL;
    char record[80];
    sprintf(out, "AMIGAROM-SCSI 2\n%s 0 %s\n", device, newer ? "4000 900 1100" : "3000 800 1000");
    if (peer) {
        sprintf(record, "%s 2 6000 1100 1300\n", device);
        strcat(out, record);
    }
    for (const char *p = out; *p; p++) hash = (hash ^ (UBYTE)*p) * 16777619UL;
    sprintf(out + strlen(out), "END %d %08x\n", peer ? 2 : 1, (unsigned)hash);
}

int main(int argc, char **argv)
{
    char old[256], final[256], first[256];
    struct MsgPort *port;
    struct IOStdReq *primary, *peer;
    int rc, is_full, is_first, is_recover, with_bad, from_temp, leave, legacy;
    const char *device, *scenario, *fault;
    if (argc != 4) return 20;
    device = argv[1]; scenario = argv[2]; fault = argv[3];
    is_full = fault[0] >= '0' && fault[0] <= '9';
    leave = atoi(fault);
    is_first = !strcmp(scenario, "first");
    is_recover = !strncmp(scenario, "recover", 7);
    with_bad = !strcmp(scenario, "recover-bad");
    from_temp = !strcmp(scenario, "recover-temp");
    legacy = !strcmp(scenario, "recover-legacy");
    snapshot(old, device, 0, 1);
    snapshot(final, device, 1, !is_first);
    snapshot(first, device, 1, 0);
    if (legacy) sprintf(old, "AMIGAROM-SCSI 1\n%s 0 3000 800 1000\n%s 2 6000 1100 1300\n", device, device);

    serial("AMIGAROM_GUEST_TEST_BEGIN");
    port = CreateMsgPort();
    primary = port ? (APTR)CreateIORequest(port, sizeof(*primary)) : NULL;
    peer = port ? (APTR)CreateIORequest(port, sizeof(*peer)) : NULL;
    if (!check(primary && peer && !OpenDevice(device, 0, (APTR)primary, 0) &&
        !OpenDevice(device, 2, (APTR)peer, 0), "open native SCSI primary and peer")) return 20;
    check(deadlines(primary, NSCMD_GETDEADLINES, 2000, 2000, 2000) &&
        deadlines(peer, NSCMD_GETDEADLINES, 2000, 2000, 2000), "fresh emulator starts with default policies");
    if (exists(stage_file)) {
        check(utility(device, "load", NULL) == 0, "fresh emulator loads production snapshot");
        goto verify;
    }

    check(deadlines(primary, NSCMD_SETDEADLINES, 4000, 900, 1100) &&
        deadlines(peer, NSCMD_SETDEADLINES, 5500, 1200, 1500), "set independent runtime policies before failure");
    if (is_full) {
        if (!check(fill_volume(leave), "actual OFS disk-full error and exact free-block budget")) goto done;
    }
    rc = utility(device, is_recover ? "recover" : "save", is_full ? NULL : fault);
    emit_diagnostic();
    check(rc == 20, "failed transaction returns error 20");
    check(deadlines(primary, NSCMD_GETDEADLINES, 4000, 900, 1100) &&
        deadlines(peer, NSCMD_GETDEADLINES, 5500, 1200, 1500), "failed transaction leaves both live policies untouched");
    if (is_recover) {
        check(matches(from_temp ? temp_file : backup_file, from_temp ? final : old), "recovery source remains byte-identical");
        check(!exists(main_file), "failed restore removes only its incomplete destination");
    } else if (!is_first) {
        check(matches(main_file, old) || matches(backup_file, old), "old snapshot remains byte-identical after failed save");
        if (!is_full && !strcmp(fault, "backup-copy")) check(!exists(backup_file), "incomplete backup is discarded");
    }
    if (with_bad) check(matches(bad_file, "damaged main\n"), "original quarantine survives the failed restore");
    if (is_full) check(DeleteFile(filler) && (!exists("SYS:S/filler-tail") || DeleteFile("SYS:S/filler-tail")) && volume_flush(), "release filler space and flush volume");

    if (!is_first || leave == 2 || !strcmp(fault, "main-copy")) {
        check(utility(device, "load", NULL) == 0, "production load recovers after the failed write");
        check(deadlines(primary, NSCMD_GETDEADLINES, (from_temp || is_first) ? 4000 : 3000,
            (from_temp || is_first) ? 900 : 800, (from_temp || is_first) ? 1100 : 1000) &&
            deadlines(peer, NSCMD_GETDEADLINES, is_first ? 5500 : 6000, is_first ? 1200 : 1100,
                is_first ? 1500 : 1300), "load applies the complete source and preserves unrelated settings");
    } else {
        check(!exists(main_file) && !exists(temp_file) && !exists(backup_file), "failed initial save leaves no partial snapshot");
    }
    check(deadlines(primary, NSCMD_SETDEADLINES, 4000, 900, 1100) &&
        deadlines(peer, NSCMD_SETDEADLINES, is_first ? 2000 : 6000, is_first ? 2000 : 1100,
            is_first ? 2000 : 1300) && utility(device, "save", NULL) == 0, "production retry saves after space or write recovery");
    {
        BPTR stage = Open(stage_file, MODE_NEWFILE);
        check(stage && Close(stage) && volume_flush(), "commit first-run completion for fresh boot");
    }
verify:
    check(matches(main_file, is_first ? first : final) && !exists(backup_file) && !exists(temp_file), "exact sealed snapshot with no staging entries");
    check(deadlines(primary, NSCMD_GETDEADLINES, 4000, 900, 1100) &&
        deadlines(peer, NSCMD_GETDEADLINES, is_first ? 2000 : 6000, is_first ? 2000 : 1100,
            is_first ? 2000 : 1300), "primary and peer values match the final configuration");
done:
    CloseDevice((APTR)primary); CloseDevice((APTR)peer);
    DeleteIORequest((APTR)primary); DeleteIORequest((APTR)peer); DeleteMsgPort(port);
    serial(failures ? "AMIGAROM_GUEST_TEST_FAIL" : "AMIGAROM_GUEST_TEST_PASS");
    return failures ? 20 : 0;
}
