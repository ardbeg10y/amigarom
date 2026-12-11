/* SPDX-License-Identifier: MIT */
#include <dos/dos.h>
#include <dos/dosextens.h>
#include <proto/dos.h>
#include <stdio.h>
#include <string.h>

_Static_assert(sizeof(APTR) == 8 && sizeof(ULONG) == 4, "PPC64 AROS ABI required");

static const char legacy[] = "AMIGAROM-SCSI 1\nscsi_a3000.device 0 3000 800 1000\n"
                             "scsi_a3000.device 2 6000 1100 1300\n";
static const char broken[] = "damaged main\n";
static const char sealed[] = "AMIGAROM-SCSI 2\nscsi_a3000.device 0 4000 900 1100\n"
                             "scsi_a3000.device 2 6000 1100 1300\nEND 2 e679aaa8\n";
static int failures;

static void check(int passed, const char *message)
{
    PutStr(passed ? "PASS " : "FAIL ");
    PutStr(message);
    PutStr("\n");
    if (!passed) failures++;
}

static int write_text(const char *path, const char *text)
{
    BPTR file = Open(path, MODE_NEWFILE);
    if (!file) return 0;
    LONG size = Write(file, (APTR)text, strlen(text));
    return Close(file) && size == (LONG)strlen(text);
}

static int same_text(const char *path, const char *text)
{
    char bytes[256];
    BPTR file = Open(path, MODE_OLDFILE);
    if (!file) return 0;
    LONG size = Read(file, bytes, sizeof(bytes));
    return Close(file) && size == (LONG)strlen(text) && !memcmp(bytes, text, size);
}

static int missing(const char *path)
{
    BPTR lock = Lock(path, ACCESS_READ);
    if (lock) UnLock(lock);
    return !lock && IoErr() == ERROR_OBJECT_NOT_FOUND;
}

static LONG prefs(const char *operation, const char *path)
{
    char command[192];
    snprintf(command, sizeof(command), "RAM:C/SCSIPrefs %s %s", operation, path);
    return SystemTagList(command, NULL);
}

static int flush_disk(void)
{
    struct MsgPort *handler = DeviceProc("AROSFAT:");
    return handler && DoPkt(handler, ACTION_FLUSH, 0, 0, 0, 0, 0) != DOSFALSE;
}

static LONG free_sectors(void)
{
    struct InfoData info;
    BPTR lock = Lock("AROSFAT:", ACCESS_READ);
    int okay = lock && Info(lock, &info);
    if (lock) UnLock(lock);
    if (!okay || info.id_BytesPerBlock != 512) return -1;
    return info.id_NumBlocks - info.id_NumBlocksUsed;
}

static int fill_disk(void)
{
    static UBYTE zeros[32768];
    BPTR file = Open("AROSFAT:filler.bin", MODE_NEWFILE);
    if (!file) return 0;
    LONG remaining = free_sectors();
    while (remaining > 0) {
        LONG bytes = remaining > sizeof(zeros) / 512 ? sizeof(zeros) : remaining * 512;
        if (Write(file, zeros, bytes) != bytes) {
            Close(file);
            return 0;
        }
        remaining -= bytes / 512;
    }
    if (remaining < 0) {
        Close(file);
        return 0;
    }
    SetIoErr(0);
    LONG written = Write(file, zeros, 512);
    LONG error = IoErr();
    if (!Close(file) || !flush_disk() || free_sectors() != 0) return 0;
    if (written <= 0 && error == ERROR_DISK_FULL) {
        PutStr("PPC64_FAT_FULL free=0 error=221\n");
        return 1;
    }
    return 0;
}

static void test_disk_failures(void)
{
    const char *short_file = "AROSFAT:short.prefs";
    const char *full_file = "AROSFAT:full.prefs";
    check(write_text("AROSFAT:short.prefs.bak", legacy) && write_text(short_file, broken),
          "seed SATA short-copy test");
    check(SystemTagList("RAM:C/SCSIPrefsTest short-recover AROSFAT:short.prefs", NULL) == 20 &&
          missing(short_file) && same_text("AROSFAT:short.prefs.bak", legacy) && same_text("AROSFAT:short.prefs.bad", broken),
          "short FAT write removes partial main and preserves backup and quarantine");
    check(prefs("recover", short_file) == 0 && same_text(short_file, legacy) && missing("AROSFAT:short.prefs.bak"),
          "production utility retries short FAT write and restores both records");
    check(write_text("AROSFAT:full.prefs.tmp", sealed) && write_text(full_file, broken),
          "seed disk-full test with only a sealed temporary source");
    if (!fill_disk()) {
        check(0, "fill SATA FAT volume to zero free sectors and observe DOS error 221");
        return;
    }
    check(1, "fill SATA FAT volume to zero free sectors and observe DOS error 221");
    check(prefs("recover", full_file) == 20 && missing(full_file) && free_sectors() == 0,
          "full FAT volume returns failure and removes incomplete destination");
    check(same_text("AROSFAT:full.prefs.tmp", sealed) && same_text("AROSFAT:full.prefs.bad", broken),
          "disk-full recovery keeps exact sealed source and original quarantine");
    check(DeleteFile("AROSFAT:filler.bin") && flush_disk() && free_sectors() > 0,
          "release filler allocation and flush FAT volume");
    check(prefs("recover", full_file) == 0 && prefs("check", full_file) == 0 && same_text(full_file, sealed),
          "production utility restores sealed snapshot after freeing FAT space");
    check(missing("AROSFAT:full.prefs.tmp") && same_text("AROSFAT:full.prefs.bad", broken),
          "disk-full retry removes staging file and retains quarantine");
}

static void crash_recovery(const char *mode, const char *checkpoint)
{
    char command[192];
    if (!write_text("AROSFAT:crash.prefs", broken) ||
        !write_text("AROSFAT:crash.prefs.tmp", sealed) ||
        (!strcmp(mode, "cut-backup") && !write_text("AROSFAT:crash.prefs.bak", legacy)) ||
        !flush_disk()) {
        check(0, "seed and flush interruption fixture");
        return;
    }
    check(1, "seed and flush interruption fixture");
    snprintf(command, sizeof(command), "RAM:C/SCSIPrefsTest crash-recover AROSFAT:crash.prefs %s", checkpoint);
    SystemTagList(command, NULL);
    check(0, "interrupted recovery command returned before QEMU was killed");
}

static void verify_crash_recovery(int use_backup, int retry)
{
    const char *path = "AROSFAT:crash.prefs";
    const char *expected = use_backup ? legacy : sealed;
    if (retry) {
        check(prefs("recover", path) == 0 && prefs("check", path) == 0, "production utility resumes interrupted recovery");
    } else {
        check(prefs("check", path) == 0, "fresh read-only boot validates recovered snapshot");
    }
    check(same_text(path, expected), "restore exact expected snapshot bytes");
    check(same_text("AROSFAT:crash.prefs.bad", broken), "preserve original quarantine bytes");
    check(missing("AROSFAT:crash.prefs.tmp") && missing("AROSFAT:crash.prefs.bak"), "remove staging files after successful retry");
    if (retry) check(prefs("recover", path) == 0 && same_text(path, expected), "repeat recovery on restored snapshot");
}

int main(int argc, char **argv)
{
    if (argc == 3 && (!strcmp(argv[1], "cut-backup") || !strcmp(argv[1], "cut-temp"))) {
        crash_recovery(argv[1], argv[2]);
    } else if (argc != 2) {
        return 20;
    } else if (!strcmp(argv[1], "resume-backup") || !strcmp(argv[1], "resume-temp")) {
        verify_crash_recovery(!strcmp(argv[1], "resume-backup"), 1);
    } else if (!strcmp(argv[1], "verify-backup") || !strcmp(argv[1], "verify-temp")) {
        verify_crash_recovery(!strcmp(argv[1], "verify-backup"), 0);
    } else if (!strcmp(argv[1], "ram")) {
        const char *path = "RAM:amigarom.prefs";
        check(write_text("RAM:amigarom.prefs.tmp", legacy), "create legacy temporary snapshot");
        check(prefs("recover", path) == 20 && missing(path) && same_text("RAM:amigarom.prefs.tmp", legacy),
              "legacy temporary file is preserved and rejected");
        check(write_text("RAM:amigarom.prefs.bak", legacy) && write_text(path, broken), "seed legacy backup and damaged main");
        check(prefs("check", path) == 20 && same_text(path, broken), "check rejects damaged main without modifying files");
        check(prefs("recover", path) == 0 && prefs("check", path) == 0 && same_text(path, legacy), "restore both records from legacy backup");
        check(same_text("RAM:amigarom.prefs.bad", broken), "quarantine preserves original damaged bytes");
        check(missing("RAM:amigarom.prefs.tmp") && missing("RAM:amigarom.prefs.bak"), "validated restore removes staging files");
        check(prefs("recover", path) == 0 && same_text(path, legacy), "repeat recovery leaves exact bytes");
        check(prefs("load", path) == 20 && same_text(path, legacy), "reject classic live control on PPC64");
        check(write_text("RAM:sealed.prefs.tmp", sealed) && prefs("recover", "RAM:sealed.prefs") == 0 &&
              prefs("check", "RAM:sealed.prefs") == 0 && same_text("RAM:sealed.prefs", sealed) && missing("RAM:sealed.prefs.tmp"),
              "recover sealed version-2 temporary snapshot and verify checksum");
        const char *short_file = "RAM:short.prefs";
        check(write_text("RAM:short.prefs.bak", legacy) && write_text(short_file, broken), "seed short recovery from legacy backup");
        check(SystemTagList("RAM:C/SCSIPrefsTest short-recover RAM:short.prefs", NULL) == 20 &&
              missing(short_file) && same_text("RAM:short.prefs.bak", legacy) && same_text("RAM:short.prefs.bad", broken),
              "short recovery discards valid-looking legacy prefix and keeps complete source");
        check(prefs("recover", short_file) == 0 && same_text(short_file, legacy) && missing("RAM:short.prefs.bak"),
              "production utility can retry recovery after a short write");
    } else if (!strcmp(argv[1], "disk")) {
        const char *path = "AROSFAT:amigarom.prefs";
        check(write_text("AROSFAT:amigarom.prefs.bak", legacy) && write_text(path, broken), "seed native SATA FAT partition");
        check(prefs("recover", path) == 0 && same_text(path, legacy), "restore exact snapshot on native SATA FAT");
        check(same_text("AROSFAT:amigarom.prefs.bad", broken), "retain quarantine on native SATA FAT");
        check(missing("AROSFAT:amigarom.prefs.tmp") && missing("AROSFAT:amigarom.prefs.bak"), "SATA recovery removes staging files");
    } else if (!strcmp(argv[1], "fat-errors")) {
        test_disk_failures();
    } else if (!strcmp(argv[1], "restart")) {
        const char *path = "AROSFAT:amigarom.prefs";
        check(prefs("check", path) == 0 && same_text(path, legacy), "fresh PPC64 boot reads exact recovered FAT snapshot");
        check(same_text("AROSFAT:amigarom.prefs.bad", broken), "fresh PPC64 boot reads quarantine");
        check(missing("AROSFAT:amigarom.prefs.tmp") && missing("AROSFAT:amigarom.prefs.bak"), "FAT staging cleanup survives a fresh boot");
        check(same_text("AROSFAT:short.prefs", legacy) && same_text("AROSFAT:short.prefs.bad", broken) &&
              missing("AROSFAT:short.prefs.bak"), "short-write recovery and cleanup survive a fresh boot");
        check(same_text("AROSFAT:full.prefs", sealed) && same_text("AROSFAT:full.prefs.bad", broken) &&
              missing("AROSFAT:full.prefs.tmp") && missing("AROSFAT:filler.bin"), "disk-full recovery and cleanup survive a fresh boot");
    } else {
        return 20;
    }
    PutStr(failures ? "PPC64_PREFS_FAIL\n" : "PPC64_PREFS_PASS\n");
    return failures ? 20 : 0;
}
