/* SPDX-License-Identifier: MIT */
/* Both benchmark binaries call the same internal entry points, with either
 * the frozen r3 code or the current PPC64 code linked into this translation unit. */
#define main prefs_command_main
#include PREFS_SOURCE
#undef main
#include <devices/timer.h>
#include <proto/timer.h>

struct Device *TimerBase;

static const char legacy[] = "AMIGAROM-SCSI 1\r\n  scsi_a3000.device\t0  20 120000 0\r\n"
                             "scsi_a4000t.device 6 6000 1100 1300\r\n";

static int expect_snapshot(const char *data, int expected)
{
    const char *path = "RAM:parser-corpus.prefs";
    struct Entry entries[PREFS_MAX];
    ULONG count;
    BPTR file = Open(path, MODE_NEWFILE);
    int length = strlen(data);
    if (!file) return 0;
    LONG written = Write(file, (APTR)data, length);
    if (!Close(file) || written != length) return 0;
    int result = read_prefs(path, entries, &count, 0);
    return expected ? result && count == (ULONG)expected : !result;
}

static int check_parser(void)
{
    static const struct { const char *text; int records; } fixtures[] = {
        {legacy, 2},
        {"AMIGAROM-SCSI 1\n\nscsi_a3000.device 76 0 20 120000\n", 1},
        {"AMIGAROM-SCSI 1\nscsi_a3000.device 0 0 0 0\nscsi_a3000.device 0 0 0 0\n", 0},
        {"AMIGAROM-SCSI 1\nscsi_a4000t.device 7 0 0 0\n", 0},
        {"AMIGAROM-SCSI 1\nscsi_a3000.device 17 0 0 0\n", 0},
        {"AMIGAROM-SCSI 1\nscsi_a3000.device 0 19 0 0\n", 0},
        {"AMIGAROM-SCSI 1\nscsi_a3000.device 0 120001 0 0\n", 0},
        {"AMIGAROM-SCSI 1\nscsi_a3000.device 0 -20 0 0\n", 0},
        {"AMIGAROM-SCSI 1\nscsi_a3000.device 0 0 0 0 extra\n", 0},
        {"AMIGAROM-SCSI 1\nscsi_a3000.device 0000000000000000 0 0 0\n", 0},
        {"AMIGAROM-SCSI 1\nscsi_a3000.device 0 0 0 0", 0},
        {"AMIGAROM-SCSI 2\nscsi_a3000.device 0 4000 900 1100\n"
         "scsi_a3000.device 2 6000 1100 1300\nEND 2 E679AAA8\n", 2},
        {"AMIGAROM-SCSI 2\nscsi_a3000.device 0 4000 900 1100\n"
         "scsi_a3000.device 2 6000 1100 1300\nEND 2 0xe679aaa8\n", 2},
        {"AMIGAROM-SCSI 2\nscsi_a3000.device 0 4000 900 1100\n"
         "scsi_a3000.device 2 6000 1100 1300\nEND 2 e679aaa9\n", 0},
        {"AMIGAROM-SCSI 2\nscsi_a3000.device 0 4000 900 1100\n"
         "scsi_a3000.device 2 6000 1100 1300\nEND 1 e679aaa8\n", 0},
        {"AMIGAROM-SCSI 2\nscsi_a3000.device 0 4000 900 1100\n"
         "scsi_a3000.device 2 6000 1100 1300\nEND 2 e679aaa8\n\n", 0},
        {"AMIGAROM-SCSI 2\nscsi_a3000.device 0 4000 900 1100\n"
         "scsi_a3000.device 2 6000 1100 1300\n", 0},
    };
    for (unsigned index = 0; index < sizeof(fixtures) / sizeof(fixtures[0]); ++index) {
        if (!expect_snapshot(fixtures[index].text, fixtures[index].records)) {
            char message[80];
            snprintf(message, sizeof(message), "FAIL snapshot corpus case %u\n", index);
            PutStr(message);
            return 0;
        }
    }
    PutStr("PREFS_CORPUS_PASS 17\n");
    return 1;
}

static int prepare_benchmark_file(const char *path)
{
    char snapshot[1024] = "AMIGAROM-SCSI 2\n";
    size_t size = strlen(snapshot);
    for (unsigned index = 0; index < 16; ++index) {
        unsigned unit = 10 * (index / 7) + index % 7;
        size += snprintf(snapshot + size, sizeof(snapshot) - size,
                         "scsi_a3000.device %u 120000 2000 900\n", unit);
    }
    size += snprintf(snapshot + size, sizeof(snapshot) - size, "END 16 %08x\n", (unsigned)checksum(snapshot, size));
    BPTR file = Open(path, MODE_NEWFILE);
    if (!file) return 0;
    LONG written = Write(file, snapshot, size);
    return Close(file) && written == (LONG)size;
}

static int check_or_recover(const char *path, int check)
{
    struct Entry entries[PREFS_MAX];
    ULONG count;
    if (check) return read_prefs(path, entries, &count, 0) && count == PREFS_MAX;
    return recover_prefs(path);
}

int main(int argc, char **argv)
{
    if (argc == 2 && !strcmp(argv[1], "corpus")) return check_parser() ? 0 : 20;
    if (argc != 3 || (strcmp(argv[1], "check") && strcmp(argv[1], "recover"))) return 20;
    const char *path = "RAM:ppc64-benchmark.prefs";
    unsigned loops = atoi(argv[2]);
    int check = !strcmp(argv[1], "check");
    if (!loops || loops > 10000 || !prepare_benchmark_file(path)) return 20;
    struct MsgPort *port = CreateMsgPort();
    struct timerequest *timer = port ? (APTR)CreateIORequest(port, sizeof(*timer)) : NULL;
    int okay = timer && !OpenDevice(TIMERNAME, UNIT_VBLANK, &timer->tr_node, 0);
    if (okay) {
        TimerBase = timer->tr_node.io_Device;
        for (unsigned index = 0; index < 50 && okay; ++index) okay = check_or_recover(path, check);
        struct EClockVal begin, end;
        ULONG hz = ReadEClock(&begin);
        for (unsigned index = 0; index < loops && okay; ++index) okay = check_or_recover(path, check);
        ReadEClock(&end);
        unsigned long long a = ((unsigned long long)begin.ev_hi << 32) | begin.ev_lo;
        unsigned long long b = ((unsigned long long)end.ev_hi << 32) | end.ev_lo;
        if (okay && hz && b > a) {
            char result[128];
            snprintf(result, sizeof(result), "PREFS_BENCH %s %s %u %u %llu\n",
                     BENCH_NAME, argv[1], loops, (unsigned)hz, b - a);
            PutStr(result);
        } else {
            PutStr("FAIL benchmark operation or EClock\n");
            okay = 0;
        }
        CloseDevice(&timer->tr_node);
    }
    if (timer) DeleteIORequest(&timer->tr_node);
    if (port) DeleteMsgPort(port);
    return okay ? 0 : 20;
}
