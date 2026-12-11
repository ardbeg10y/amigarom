/* Original guest-side Exec/DOS/timer smoke tests for AROS classic m68k. */
#include <exec/memory.h>
#include <exec/ports.h>
#include <devices/timer.h>
#include <dos/dos.h>
#include <proto/exec.h>
#include <proto/dos.h>

static BPTR log_file;
static int failures;

static void check(int okay, const char *name)
{
    if (!okay) failures++;
    FPuts(log_file, okay ? "PASS " : "FAIL ");
    FPuts(log_file, name);
    FPuts(log_file, "\n");
}

int main(void)
{
    UBYTE *mem;
    struct MsgPort *port;
    struct Message message = {0};
    struct Library *library;
    struct timerequest *timer;
    BPTR file;
    UBYTE input[256], output[256];
    const char *names[] = {"dos.library", "utility.library", "graphics.library", "intuition.library", "layers.library", 0};
    int i, okay;
    log_file = Open("RAM:smoke-results.txt", MODE_NEWFILE);
    if (!log_file) return 20;
    FPuts(log_file, "AMIGAROM_GUEST_TEST_BEGIN\n");
    mem = AllocMem(4096, MEMF_PUBLIC | MEMF_CLEAR);
    check(mem != 0, "Exec AllocMem 4096 bytes");
    if (mem) {
        okay = 1;
        for (i = 0; i < 4096; i++) if (mem[i] != 0) okay = 0;
        check(okay, "Exec MEMF_CLEAR");
        for (i = 0; i < 4096; i++) mem[i] = (UBYTE)(i ^ 0xa5);
        okay = 1;
        for (i = 0; i < 4096; i++) if (mem[i] != (UBYTE)(i ^ 0xa5)) okay = 0;
        check(okay, "Exec allocated-memory read/write");
        FreeMem(mem, 4096);
    }
    for (i = 0; names[i]; i++) {
        library = OpenLibrary(names[i], 0);
        check(library != 0, names[i]);
        if (library) CloseLibrary(library);
    }
    port = CreateMsgPort();
    check(port != 0, "Exec CreateMsgPort");
    if (port) {
        message.mn_Length = sizeof(message);
        PutMsg(port, &message);
        check(WaitPort(port) == &message, "Exec WaitPort");
        check(GetMsg(port) == &message, "Exec PutMsg/GetMsg");
        timer = (struct timerequest *)CreateIORequest(port, sizeof(*timer));
        check(timer != 0, "Exec CreateIORequest");
        if (timer) {
            okay = OpenDevice("timer.device", UNIT_MICROHZ, &timer->tr_node, 0) == 0;
            check(okay, "timer.device OpenDevice");
            if (okay) {
                timer->tr_node.io_Command = TR_ADDREQUEST;
                timer->tr_time.tv_secs = 0;
                timer->tr_time.tv_micro = 10000;
                check(DoIO(&timer->tr_node) == 0, "timer.device 10ms DoIO");
                CloseDevice(&timer->tr_node);
            }
            DeleteIORequest(&timer->tr_node);
        }
        DeleteMsgPort(port);
    }
    for (i = 0; i < 256; i++) {
        output[i] = (UBYTE)(i ^ 0x5a);
        input[i] = 0;
    }
    file = Open("RAM:guest-io.tmp", MODE_NEWFILE);
    check(file != 0, "DOS create file");
    if (file) {
        check(Write(file, output, sizeof(output)) == sizeof(output), "DOS Write 256 bytes");
        Close(file);
        file = Open("RAM:guest-io.tmp", MODE_OLDFILE);
        check(file != 0, "DOS reopen file");
        if (file) {
            check(Read(file, input, sizeof(input)) == sizeof(input), "DOS Read 256 bytes");
            okay = 1;
            for (i = 0; i < 256; i++) if (input[i] != output[i]) okay = 0;
            check(okay, "DOS persisted-data comparison");
            check(Seek(file, 128, OFFSET_BEGINNING) != -1, "DOS Seek");
            check(Read(file, input, 1) == 1 && input[0] == output[128], "DOS seek/read data");
            Close(file);
        }
        check(DeleteFile("RAM:guest-io.tmp"), "DOS DeleteFile");
    }
    file = Open("SYS:payload.bin", MODE_OLDFILE);
    okay = file != 0;
    if (file) {
        int block;
        for (block = 0; block < 256; block++) {
            if (Read(file, input, 256) != 256) { okay = 0; break; }
            for (i = 0; i < 256; i++) if (input[i] != (UBYTE)(i ^ 0x5a)) okay = 0;
        }
        Close(file);
    }
    check(okay, "native optical 64KiB payload read/compare");
    FPuts(log_file, failures ? "AMIGAROM_GUEST_TEST_FAIL\n" : "AMIGAROM_GUEST_TEST_PASS\n");
    Close(log_file);
    file = Open("RAM:smoke-results.txt", MODE_OLDFILE);
    if (file) {
        LONG ch;
        while ((ch = FGetC(file)) != -1) RawPutChar((UBYTE)ch);
        Close(file);
    }
    return failures ? 20 : 0;
}
