/* Concurrent multi-volume AmigaDOS read/write/verify test across mounted RDB disks. */
#include <dos/dos.h>
#include <proto/exec.h>
#include <proto/dos.h>

static int failures;

static void say(const char *s)
{
    while (*s) RawPutChar(*s++);
    RawPutChar('\n');
}

static void check(int ok, const char *name)
{
    const char *p = ok ? "PASS " : "FAIL ";
    while (*p) RawPutChar(*p++);
    say(name);
    if (!ok) failures++;
}

int main(void)
{
    static const char *const vols[4] = {"VOL0:", "VOL1:", "VOL2:", "VOL3:"};
    static const char *const files[4] = {"VOL0:multi.dat", "VOL1:multi.dat", "VOL2:multi.dat", "VOL3:multi.dat"};
    static const char *const markers[4] = {"VOL0:marker.txt", "VOL1:marker.txt", "VOL2:marker.txt", "VOL3:marker.txt"};
    UBYTE buf[512];
    BPTR fh[4];
    int i, j;

    say("AMIGAROM_GUEST_TEST_BEGIN");

    /* Verify each volume is mounted concurrently and has its own unique marker file. */
    for (i = 0; i < 4; i++) {
        BPTR lock = Lock((STRPTR)vols[i], ACCESS_READ);
        BPTR mf;
        LONG n = 0;
        check(lock != 0, "Lock mounted DOS volume");
        if (lock) UnLock(lock);
        mf = Open((STRPTR)markers[i], MODE_OLDFILE);
        if (mf) {
            n = Read(mf, buf, 16);
            Close(mf);
        }
        check(n >= 15 && buf[14] == (UBYTE)('0' + i), "Unique per-volume marker");
    }

    /* Open all 4 files concurrently, write distinct patterns, and close them. */
    for (i = 0; i < 4; i++) {
        fh[i] = Open((STRPTR)files[i], MODE_NEWFILE);
        check(fh[i] != 0, "Open concurrent DOS file for write");
    }
    for (i = 0; i < 4; i++) {
        if (!fh[i]) continue;
        for (j = 0; j < 512; j++)
            buf[j] = (UBYTE)((j * 13 + i * 37) ^ 0x5a);
        check(Write(fh[i], buf, 512) == 512, "Write 512 bytes to concurrent DOS volume");
    }
    for (i = 0; i < 4; i++) {
        if (fh[i]) Close(fh[i]);
    }

    /* Reopen all 4 files concurrently and verify cross-volume isolation. */
    for (i = 0; i < 4; i++) {
        fh[i] = Open((STRPTR)files[i], MODE_OLDFILE);
        check(fh[i] != 0, "Reopen concurrent DOS file for read");
    }
    for (i = 0; i < 4; i++) {
        int ok = 1;
        if (!fh[i]) continue;
        if (Read(fh[i], buf, 512) != 512) ok = 0;
        for (j = 0; j < 512; j++) {
            if (buf[j] != (UBYTE)((j * 13 + i * 37) ^ 0x5a)) {
                ok = 0;
                break;
            }
        }
        check(ok, "Verify concurrent DOS volume data isolation");
        Close(fh[i]);
        DeleteFile((STRPTR)files[i]);
    }

    say(failures ? "AMIGAROM_GUEST_TEST_FAIL" : "AMIGAROM_GUEST_TEST_PASS");
    return failures ? 20 : 0;
}
