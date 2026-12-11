/* Original CD audio/media regression workload. MIT license (workspace tooling). */
#include <exec/memory.h>
#include <devices/cd.h>
#include <dos/dos.h>
#include <proto/exec.h>
#include <proto/dos.h>
#include <string.h>

static int failures;
static struct IOStdReq *control, *play;
static void say(const char *s) { while (*s) RawPutChar(*s++); RawPutChar('\n'); }
static void number(ULONG value) { const char hex[]="0123456789abcdef"; int i; for(i=28;i>=0;i-=4) RawPutChar(hex[(value>>i)&15]); RawPutChar('\n'); }
static void check(int okay, const char *s) {
    const char *p = okay ? "PASS " : "FAIL ";
    while (*p) RawPutChar(*p++);
    say(s); if (!okay) failures++;
}
static LONG call(UWORD command, ULONG offset, ULONG length, APTR data) {
    control->io_Command = command; control->io_Offset = offset;
    control->io_Length = length; control->io_Data = data; control->io_Actual = 0;
    return DoIO((struct IORequest *)control);
}
static BOOL info(ULONG flags) {
    struct CDInfo i = {0};
    return !call(CD_INFO, 0, sizeof(i), &i) && (i.Status & flags) == flags;
}
static ULONG changes(void) { call(CD_CHANGENUM, 0, 0, 0); return control->io_Actual; }
static BOOL volume(char suffix) {
    UBYTE *p = AllocMem(2048, MEMF_PUBLIC); BOOL okay = FALSE;
    if (p) {
        LONG error = call(CD_READ, 16 * 2048, 2048, p);
        if (error) { const char digits[] = "0123456789abcdef"; say("VOLUME_READ_ERROR hex:"); RawPutChar(digits[(error >> 4) & 15]); RawPutChar(digits[error & 15]); RawPutChar('\n'); }
        else if (p[51] != suffix) { say("VOLUME_ACTUAL:"); RawPutChar(p[51]); RawPutChar('\n'); }
        okay = !error &&
            control->io_Actual == 2048 && !memcmp(p + 40, "AROS_AUDIO_", 11) && p[51] == suffix;
        FreeMem(p, 2048);
    }
    return okay;
}
static BOOL dos_volume(char expected) {
    BPTR file = Open("CD0:disc-id.txt", MODE_OLDFILE);
    char value = 0;
    if (!file) { say("DOS_OPEN_ERROR:"); number(IoErr()); return FALSE; }
    if (Read(file, &value, 1)!=1) { say("DOS_READ_ERROR:"); number(IoErr()); }
    if (value!=expected) { say("DOS_ACTUAL_BYTE:"); number((UBYTE)value); }
    Close(file);
    return value == expected;
}
static void start(UWORD command, ULONG offset, ULONG length) {
    play->io_Command = command; play->io_Offset = offset; play->io_Length = length;
    play->io_Data = 0; play->io_Actual = 0; SendIO((struct IORequest *)play);
}
static BOOL finish(void) {
    int n;
    for (n = 0; n < 80 && !CheckIO((struct IORequest *)play); n++) Delay(5);
    if (!CheckIO((struct IORequest *)play)) { AbortIO((struct IORequest *)play); WaitIO((struct IORequest *)play); return FALSE; }
    return WaitIO((struct IORequest *)play) == 0;
}
static BOOL wait_media(ULONG state) {
    int n;
    for (n = 0; n < 300; n++) {
        if (!call(CD_CHANGESTATE, 0, 0, 0) && control->io_Actual == state) return TRUE;
        Delay(10);
    }
    return FALSE;
}
int main(void) {
    struct MsgPort *port = CreateMsgPort();
    union CDTOC toc[3] = {0}; ULONG initial, removed; UBYTE *p;
    say("AMIGAROM_GUEST_TEST_BEGIN");
    control = (APTR)CreateIORequest(port, sizeof(*control));
    play = (APTR)CreateIORequest(port, sizeof(*play));
    if (!control || !play || OpenDevice("cd.device", 0, (APTR)control, 0)) { check(0,"open cd.device"); return 20; }
    check(!OpenDevice("cd.device", 0, (APTR)play, 0), "second cd.device request");
    check(!call(CD_TOCLSN, 0, 3, toc) && control->io_Actual == 3 && toc[0].Summary.FirstTrack == 1 && toc[0].Summary.LastTrack == 2, "mixed data/audio TOC");
    check(toc[1].Entry.CtlAdr == 0x41 && toc[2].Entry.CtlAdr == 0x01, "data and audio track types");
    check(volume('A'), "disc A raw volume identifier");
    check(dos_volume('A'), "disc A DOS filesystem identifier");
    initial = changes();
    say("AUDIO_STAGE play_A"); start(CD_PLAYTRACK, 2, 1); Delay(100);
    check(!CheckIO((APTR)play), "play request remains asynchronous");
    check(info(CDSTSF_PLAYING), "audio playing state");
    say("AUDIO_STAGE pause"); check(!call(CD_PAUSE, 0, 1, 0), "pause command"); Delay(100);
    check(info(CDSTSF_PLAYING | CDSTSF_PAUSED), "paused state");
    check(!CheckIO((APTR)play), "pause keeps play request pending");
    say("AUDIO_STAGE resume"); check(!call(CD_PAUSE, 0, 0, 0), "resume command"); Delay(100);
    check(info(CDSTSF_PLAYING), "resumed playing state");
    AbortIO((APTR)play); check(WaitIO((APTR)play) == CDERR_ABORTED, "abort play returns aborted");
    say("AUDIO_STAGE short_A"); start(CD_PLAYLSN, toc[2].Entry.Position.LSN, 75);
    check(finish(), "natural audio completion");
    say("MEDIA_STAGE wait_eject"); check(wait_media(1), "disc removal observed");
    removed = changes(); check(removed != initial, "change counter increments on removal");
    p = AllocMem(2048, MEMF_PUBLIC);
    check(call(CD_READ, 16 * 2048, 2048, p) == CDERR_NoDisk, "empty drive read returns NoDisk");
    FreeMem(p, 2048);
    say("MEDIA_STAGE wait_insert_B"); check(wait_media(0), "replacement disc insertion observed");
    check(changes() != removed, "change counter increments on insertion");
    check(volume('B'), "replacement disc B raw volume identifier");
    check(dos_volume('B'), "replacement disc B DOS filesystem identifier");
    memset(toc, 0, sizeof(toc));
    check(!call(CD_TOCLSN, 0, 3, toc) && toc[0].Summary.LastTrack == 2, "replacement TOC refreshed");
    say("AUDIO_STAGE play_B"); start(CD_PLAYLSN, toc[2].Entry.Position.LSN, 150);
    check(finish(), "replacement disc audio completion");
    say(failures ? "AMIGAROM_GUEST_TEST_FAIL" : "AMIGAROM_GUEST_TEST_PASS");
    CloseDevice((APTR)play); CloseDevice((APTR)control);
    DeleteIORequest((APTR)play); DeleteIORequest((APTR)control); DeleteMsgPort(port);
    return failures ? 20 : 0;
}
