/* SPDX-License-Identifier: MIT */
#include <aros/asmcall.h>
#include <devices/cd.h>
#include <dos/dosextens.h>
#include <exec/interrupts.h>
#include <proto/dos.h>
#include <proto/exec.h>

static struct IOStdReq *control;
static unsigned failures;
static volatile ULONG changes_seen;

static void say(const char *line)
{
    while (*line)
        RawPutChar(*line++);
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

static BOOL wait_media(ULONG state)
{
    for (unsigned attempt = 0; attempt < 300; ++attempt) {
        control->io_Command = CD_CHANGESTATE;
        if (!DoIO((APTR)control) && control->io_Actual == state)
            return TRUE;
        Delay(5);
    }
    return FALSE;
}

static BOOL read_disc_id(BPTR file, char expected)
{
    char value = 0;
    return file && Read(file, &value, 1) == 1 && value == expected;
}

static void trace_status(const char *label, ULONG value)
{
    static const char hex[] = "0123456789abcdef";
    while (*label)
        RawPutChar(*label++);
    for (int shift = 28; shift >= 0; shift -= 4)
        RawPutChar(hex[(value >> shift) & 15]);
    RawPutChar('\n');
}

int main(void)
{
    struct Process *process = (APTR)FindTask(NULL);
    APTR old_window = process->pr_WindowPtr;
    struct MsgPort *port = CreateMsgPort();
    struct IOStdReq *play = NULL, *listener = NULL;
    struct Interrupt interrupt = {0};
    BPTR old_file, new_file;
    char value = 0;

    say("AMIGAROM_GUEST_TEST_BEGIN");
    if (!port)
        return 20;
    control = (APTR)CreateIORequest(port, sizeof(*control));
    play = (APTR)CreateIORequest(port, sizeof(*play));
    listener = (APTR)CreateIORequest(port, sizeof(*listener));
    if (!control || !play || !listener || OpenDevice((CONST_STRPTR)"cd.device", 0, (APTR)control, 0)) {
        check(FALSE, "open cd.device");
        goto cleanup;
    }
    *play = *control;
    *listener = *control;
    process->pr_WindowPtr = (APTR)-1;

    old_file = Open((CONST_STRPTR)"CD0:disc-id.txt", MODE_OLDFILE);
    check(read_disc_id(old_file, 'A'), "read disk A before replacement");
    interrupt.is_Node.ln_Type = NT_INTERRUPT;
    interrupt.is_Code = (APTR)changed;
    listener->io_Command = CD_ADDCHANGEINT;
    listener->io_Data = &interrupt;
    listener->io_Length = sizeof(interrupt);
    SendIO((APTR)listener);

    /* Allow the native unit and CDFS to settle before the timed host eject. */
    Delay(900);
    play->io_Command = CD_PLAYTRACK;
    play->io_Offset = 2;
    play->io_Length = 1;
    SendIO((APTR)play);
    Delay(50);
    check(!CheckIO((APTR)play), "audio request active at eject checkpoint");
    say("MEDIA_STAGE wait_eject");
    check(wait_media(1), "drive reports no disc");
    Delay(1);
    check(changes_seen == 1, "one removal notification");
    for (unsigned attempt = 0; attempt < 30 && !CheckIO((APTR)play); ++attempt)
        Delay(5);
    BOOL completed = CheckIO((APTR)play) != NULL;
    if (!completed)
        AbortIO((APTR)play);
    LONG play_error = WaitIO((APTR)play);
    check(completed && play_error == CDERR_NoDisk, "eject completes active audio with NoDisk");
    check(old_file && Read(old_file, &value, 1) == -1 && IoErr() == ERROR_NO_DISK,
          "open file reports no disk during eject");

    say("MEDIA_STAGE wait_insert_B");
    check(wait_media(0), "replacement disc detected");
    Delay(1);
    check(changes_seen == 2, "one insertion notification");
    new_file = Open((CONST_STRPTR)"CD0:disc-id.txt", MODE_OLDFILE);
    check(read_disc_id(new_file, 'B'), "replacement file has new data");
    check(old_file && Read(old_file, &value, 1) == -1 && IoErr() == ERROR_INVALID_LOCK,
          "old file does not read replacement data");
    if (new_file)
        check(Close(new_file), "close replacement file");

    AbortIO((APTR)listener);
    check(WaitIO((APTR)listener) == CDERR_ABORTED, "cancel change listener");
    say("MEDIA_STAGE wait_eject_B");
    check(wait_media(1), "replacement disc removed");
    say("MEDIA_STAGE wait_reinsert_A");
    check(wait_media(0), "original disc reinserted");
    LONG old_position = old_file ? Seek(old_file, 0, OFFSET_BEGINNING) : -1;
    LONG seek_error = IoErr();
    BOOL resumed = old_position >= 0 && read_disc_id(old_file, 'A');
    LONG read_error = IoErr();
    if (!resumed) {
        trace_status("SEEK_RESULT ", old_position);
        trace_status("SEEK_ERROR ", seek_error);
        trace_status("READ_ERROR ", read_error);
        new_file = Open((CONST_STRPTR)"CD0:disc-id.txt", MODE_OLDFILE);
        trace_status("REOPEN_ERROR ", new_file ? 0 : IoErr());
        if (new_file) {
            check(read_disc_id(new_file, 'A'), "fresh file after reinsertion reads disc A");
            Close(new_file);
        }
    }
    check(resumed, "original file handle resumes on original disc");
    check(changes_seen == 2, "cancelled listener receives no further notifications");
    if (old_file)
        check(Close(old_file), "close original file");
    say(failures ? "AMIGAROM_GUEST_TEST_FAIL" : "AMIGAROM_GUEST_TEST_PASS");
    process->pr_WindowPtr = old_window;
    CloseDevice((APTR)control);

cleanup:
    if (listener)
        DeleteIORequest((APTR)listener);
    if (play)
        DeleteIORequest((APTR)play);
    if (control)
        DeleteIORequest((APTR)control);
    DeleteMsgPort(port);
    return failures ? 20 : 0;
}
