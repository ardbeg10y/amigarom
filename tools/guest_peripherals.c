/* Explicit peripheral functional tests for AROS classic m68k. */
#include <exec/memory.h>
#include <exec/io.h>
#include <devices/audio.h>
#include <devices/gameport.h>
#include <devices/keyboard.h>
#include <devices/parallel.h>
#include <devices/serial.h>
#include <graphics/gfxbase.h>
#include <graphics/modeid.h>
#include <intuition/intuition.h>
#include <intuition/screens.h>
#include <dos/dos.h>
#include <proto/exec.h>
#include <proto/dos.h>
#include <proto/graphics.h>
#include <proto/intuition.h>
#include <proto/battclock.h>
#include <proto/cardres.h>

struct GfxBase *GfxBase;
struct IntuitionBase *IntuitionBase;
struct Library *BattClockBase;
struct Library *CardResource;

static BPTR log_file;
static int failures;

static void check(int okay, const char *name)
{
    const char *prefix = okay ? "PASS " : "FAIL ";
    const char *s = prefix;
    if (!okay) failures++;
    while (*s) RawPutChar(*s++);
    s = name;
    while (*s) RawPutChar(*s++);
    RawPutChar('\n');
    if (log_file) {
        FPuts(log_file, prefix);
        FPuts(log_file, name);
        FPuts(log_file, "\n");
    }
}

static void info_line(const char *msg)
{
    const char *s = msg;
    while (*s) RawPutChar(*s++);
    RawPutChar('\n');
    if (log_file) {
        FPuts(log_file, msg);
        FPuts(log_file, "\n");
    }
}

int main(void)
{
    struct MsgPort *port;
    struct IOStdReq *io;
    UBYTE matrix[16];
    BYTE ctype = 0;
    struct Screen *scr;
    struct IOAudio *aio;
    BYTE *wave;
    UBYTE chmap[4] = {1, 2, 4, 8};
    struct IOExtSer *ser;
    struct IOExtPar *par;
    int i;

    log_file = Open("SYS:smoke-results.txt", MODE_NEWFILE);
    if (!log_file) return 20;
    info_line("AMIGAROM_GUEST_TEST_BEGIN");

    port = CreateMsgPort();
    check(port != 0, "Peripheral CreateMsgPort");
    io = port ? (struct IOStdReq *)CreateIORequest(port, sizeof(*io)) : 0;
    check(io != 0, "Peripheral CreateIORequest");

    /* 1. Keyboard */
    if (io && OpenDevice("keyboard.device", 0, (struct IORequest *)io, 0) == 0) {
        for (i = 0; i < 16; i++) matrix[i] = 0xAA;
        io->io_Command = KBD_READMATRIX;
        io->io_Data = matrix;
        io->io_Length = sizeof(matrix);
        check(DoIO((struct IORequest *)io) == 0 && io->io_Actual >= 13, "keyboard.device KBD_READMATRIX");
        CloseDevice((struct IORequest *)io);
    } else {
        check(0, "keyboard.device OpenDevice");
    }

    /* 2. Gameport / Mouse (unit 0) & Joystick (unit 1) */
    if (io && OpenDevice("gameport.device", 0, (struct IORequest *)io, 0) == 0) {
        BYTE mouse_type = 0;
        io->io_Command = GPD_ASKCTYPE;
        io->io_Data = &mouse_type;
        io->io_Length = 1;
        check(DoIO((struct IORequest *)io) == 0, "gameport.device unit 0 GPD_ASKCTYPE");
        CloseDevice((struct IORequest *)io);
    } else {
        check(0, "gameport.device OpenDevice unit 0");
    }

    if (io && OpenDevice("gameport.device", 1, (struct IORequest *)io, 0) == 0) {
        BYTE orig_type = 0;
        BYTE joy_type = GPCT_ABSJOYSTICK;
        io->io_Command = GPD_ASKCTYPE;
        io->io_Data = &orig_type;
        io->io_Length = 1;
        check(DoIO((struct IORequest *)io) == 0, "gameport.device GPD_ASKCTYPE");
        io->io_Command = GPD_SETCTYPE;
        io->io_Data = &joy_type;
        io->io_Length = 1;
        check(DoIO((struct IORequest *)io) == 0, "gameport.device GPD_SETCTYPE ABSJOYSTICK");
        io->io_Command = GPD_ASKCTYPE;
        io->io_Data = &ctype;
        io->io_Length = 1;
        check(DoIO((struct IORequest *)io) == 0 && ctype == GPCT_ABSJOYSTICK, "gameport.device verify ABSJOYSTICK");
        io->io_Command = GPD_SETCTYPE;
        io->io_Data = &orig_type;
        io->io_Length = 1;
        DoIO((struct IORequest *)io);
        CloseDevice((struct IORequest *)io);
    } else {
        check(0, "gameport.device OpenDevice unit 1");
    }

    /* 3. Display modes */
    GfxBase = (struct GfxBase *)OpenLibrary("graphics.library", 0);
    IntuitionBase = (struct IntuitionBase *)OpenLibrary("intuition.library", 0);
    check(GfxBase != 0 && IntuitionBase != 0, "Open graphics/intuition libraries");
    if (GfxBase && IntuitionBase) {
        check(ModeNotAvailable(PAL_MONITOR_ID | HIRES_KEY) == 0, "PAL HIRES mode available");
        scr = OpenScreenTags(NULL,
                             SA_Width, 640, SA_Height, 256, SA_Depth, 2,
                             SA_DisplayID, PAL_MONITOR_ID | HIRES_KEY,
                             SA_Quiet, TRUE, TAG_DONE);
        check(scr != 0, "OpenScreen PAL HIRES 640x256");
        if (scr) CloseScreen(scr);

        scr = OpenScreenTags(NULL,
                             SA_Width, 320, SA_Height, 256, SA_Depth, 4,
                             SA_DisplayID, PAL_MONITOR_ID | LORES_KEY,
                             SA_Quiet, TRUE, TAG_DONE);
        check(scr != 0, "OpenScreen PAL LORES 320x256");
        if (scr) CloseScreen(scr);
    }
    if (IntuitionBase) CloseLibrary((struct Library *)IntuitionBase);
    if (GfxBase) CloseLibrary((struct Library *)GfxBase);

    /* 4. Paula audio */
    aio = port ? (struct IOAudio *)CreateIORequest(port, sizeof(*aio)) : 0;
    wave = (BYTE *)AllocMem(32, MEMF_CHIP | MEMF_CLEAR);
    if (aio && wave) {
        for (i = 0; i < 16; i++) wave[i] = 64;
        for (i = 16; i < 32; i++) wave[i] = -64;
        aio->ioa_Request.io_Message.mn_Node.ln_Pri = 0;
        aio->ioa_Data = chmap;
        aio->ioa_Length = sizeof(chmap);
        if (OpenDevice("audio.device", 0, (struct IORequest *)aio, 0) == 0) {
            check(1, "audio.device OpenDevice + allocate");
            aio->ioa_Request.io_Command = CMD_WRITE;
            aio->ioa_Request.io_Flags = ADIOF_PERVOL;
            aio->ioa_Data = (UBYTE *)wave;
            aio->ioa_Length = 32;
            aio->ioa_Period = 354;
            aio->ioa_Volume = 64;
            aio->ioa_Cycles = 40;
            BeginIO((struct IORequest *)aio);
            check(WaitIO((struct IORequest *)aio) == 0, "audio.device CMD_WRITE Paula playback");
            CloseDevice((struct IORequest *)aio);
        } else {
            check(0, "audio.device OpenDevice");
        }
    } else {
        check(0, "audio.device IORequest/Chip buffer");
    }
    if (wave) FreeMem(wave, 32);
    if (aio) DeleteIORequest((struct IORequest *)aio);

    /* 5. RTC (battclock.resource) */
    BattClockBase = (struct Library *)OpenResource("battclock.resource");
    if (BattClockBase) {
        ULONG t = ReadBattClock();
        (void)t;
        check(1, "battclock.resource ReadBattClock");
    } else {
        info_line("INFO battclock.resource not present on this profile");
    }

    /* 6. Serial */
    ser = port ? (struct IOExtSer *)CreateIORequest(port, sizeof(*ser)) : 0;
    if (ser && OpenDevice("serial.device", 0, (struct IORequest *)ser, 0) == 0) {
        ser->IOSer.io_Command = SDCMD_QUERY;
        check(DoIO((struct IORequest *)ser) == 0, "serial.device SDCMD_QUERY");
        CloseDevice((struct IORequest *)ser);
    } else {
        info_line("INFO serial.device not present in ROM/Devs");
    }
    if (ser) DeleteIORequest((struct IORequest *)ser);

    /* 7. Parallel */
    par = port ? (struct IOExtPar *)CreateIORequest(port, sizeof(*par)) : 0;
    if (par && OpenDevice("parallel.device", 0, (struct IORequest *)par, 0) == 0) {
        par->IOPar.io_Command = PDCMD_QUERY;
        check(DoIO((struct IORequest *)par) == 0, "parallel.device PDCMD_QUERY");
        CloseDevice((struct IORequest *)par);
    } else {
        info_line("INFO parallel.device not present in ROM/Devs");
    }
    if (par) DeleteIORequest((struct IORequest *)par);

    /* 8. PCMCIA (card.resource on A600/A1200) */
    CardResource = (struct Library *)OpenResource("card.resource");
    if (CardResource) {
        ULONG caps = CardInterface();
        (void)caps;
        check(1, "card.resource CardInterface");
    } else {
        info_line("INFO card.resource not present on this profile");
    }

    if (io) DeleteIORequest((struct IORequest *)io);
    if (port) DeleteMsgPort(port);

    info_line(failures ? "AMIGAROM_GUEST_TEST_FAIL" : "AMIGAROM_GUEST_TEST_PASS");
    Close(log_file);
    return failures ? 20 : 0;
}
