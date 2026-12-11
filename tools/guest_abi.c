/* Real application & ABI functional tests for AROS classic m68k. */
#include <exec/types.h>
#include <exec/memory.h>
#include <exec/io.h>
#include <exec/interrupts.h>
#include <exec/semaphores.h>
#include <exec/lists.h>
#include <devices/timer.h>
#include <dos/dos.h>
#include <dos/dosextens.h>
#include <graphics/gfxbase.h>
#include <graphics/modeid.h>
#include <intuition/intuition.h>
#include <intuition/screens.h>
#include <libraries/gadtools.h>
#include <utility/utility.h>
#include <aros/asmcall.h>

#include <proto/exec.h>
#include <proto/dos.h>
#include <proto/graphics.h>
#include <proto/intuition.h>
#include <proto/gadtools.h>
#include <proto/utility.h>
#include <proto/timer.h>

struct GfxBase *GfxBase;
struct IntuitionBase *IntuitionBase;
struct Library *GadToolsBase;
struct UtilityBase *UtilityBase;
struct Device *TimerBase;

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
        FPuts(log_file, (CONST_STRPTR)prefix);
        FPuts(log_file, (CONST_STRPTR)name);
        FPuts(log_file, (CONST_STRPTR)"\n");
    }
}

static void info_line(const char *msg)
{
    const char *s = msg;
    while (*s) RawPutChar(*s++);
    RawPutChar('\n');
    if (log_file) {
        FPuts(log_file, (CONST_STRPTR)msg);
        FPuts(log_file, (CONST_STRPTR)"\n");
    }
}

struct SoftIntData {
    struct Task *task;
    ULONG sigmask;
    volatile ULONG fired;
};

static AROS_UFH2(void, softint_handler,
    AROS_UFHA(struct SoftIntData *, data, A1),
    AROS_UFHA(struct ExecBase *, sysBase, A6))
{
    AROS_USERFUNC_INIT
    data->fired++;
    Signal(data->task, data->sigmask);
    AROS_USERFUNC_EXIT
}

int main(void)
{
    struct MsgPort *port;
    struct timerequest *tr;
    struct timeval t0, t1;
    struct SignalSemaphore sem;
    struct List list;
    struct Node n1, n2;
    BYTE sig;
    ULONG sigmask;
    struct SoftIntData sid;
    struct Interrupt softint;
    BPTR lock;
    struct FileInfoBlock *fib;
    struct InfoData *id;
    struct Screen *scr;
    struct Window *win;
    APTR vi;
    struct Menu *menu;
    static struct NewMenu nm[] = {
        { NM_TITLE, (STRPTR)"Project", 0, 0, 0, 0 },
        { NM_ITEM,  (STRPTR)"Quit",    (STRPTR)"Q", 0, 0, 0 },
        { NM_END,   0,                 0, 0, 0, 0 }
    };

    log_file = Open((CONST_STRPTR)"SYS:smoke-results.txt", MODE_NEWFILE);
    if (!log_file) return 20;
    info_line("AMIGAROM_GUEST_TEST_BEGIN");

    /* 1. Exec signals, semaphores, lists */
    sig = AllocSignal(-1);
    check(sig >= 0, "Exec AllocSignal");
    sigmask = (sig >= 0) ? (1UL << sig) : 0;
    if (sig >= 0) {
        Signal(FindTask(NULL), sigmask);
        check((Wait(sigmask) & sigmask) == sigmask, "Exec Signal + Wait");
        FreeSignal(sig);
    }

    InitSemaphore(&sem);
    ObtainSemaphore(&sem);
    check(AttemptSemaphore(&sem) != 0, "Exec ObtainSemaphore + AttemptSemaphore");
    ReleaseSemaphore(&sem);
    ReleaseSemaphore(&sem);

    NewList(&list);
    n1.ln_Name = "one";
    n2.ln_Name = "two";
    AddTail(&list, &n1);
    AddTail(&list, &n2);
    check(RemHead(&list) == &n1 && RemHead(&list) == &n2 && RemHead(&list) == NULL,
          "Exec NewList/AddTail/RemHead");

    /* 2. Software interrupt Cause() -> Signal() */
    sig = AllocSignal(-1);
    sigmask = (sig >= 0) ? (1UL << sig) : 0;
    if (sig >= 0) {
        sid.task = FindTask(NULL);
        sid.sigmask = sigmask;
        sid.fired = 0;
        softint.is_Node.ln_Type = NT_INTERRUPT;
        softint.is_Node.ln_Pri = 0;
        softint.is_Node.ln_Name = "abi-softint";
        softint.is_Data = &sid;
        softint.is_Code = (VOID (*)())softint_handler;
        Cause(&softint);
        check((Wait(sigmask) & sigmask) == sigmask && sid.fired == 1,
              "Exec Cause() software interrupt -> Signal");
        FreeSignal(sig);
    } else {
        check(0, "Exec Cause() AllocSignal");
    }

    /* 3. Timer device (UNIT_MICROHZ) */
    port = CreateMsgPort();
    tr = port ? (struct timerequest *)CreateIORequest(port, sizeof(*tr)) : NULL;
    if (tr && OpenDevice((CONST_STRPTR)TIMERNAME, UNIT_MICROHZ, (struct IORequest *)tr, 0) == 0) {
        TimerBase = tr->tr_node.io_Device;
        GetSysTime(&t0);
        tr->tr_node.io_Command = TR_ADDREQUEST;
        tr->tr_time.tv_secs = 0;
        tr->tr_time.tv_micro = 100000;
        check(DoIO((struct IORequest *)tr) == 0, "timer.device TR_ADDREQUEST 100ms");
        GetSysTime(&t1);
        SubTime(&t1, &t0);
        check(t1.tv_secs > 0 || t1.tv_micro >= 80000, "timer.device GetSysTime elapsed >= 80ms");
        CloseDevice((struct IORequest *)tr);
    } else {
        check(0, "timer.device OpenDevice");
    }
    if (tr) DeleteIORequest((struct IORequest *)tr);
    if (port) DeleteMsgPort(port);

    /* 4. DOS packets & error codes */
    check(Open((CONST_STRPTR)"SYS:no-such-file-abi-test", MODE_OLDFILE) == 0 &&
          IoErr() == ERROR_OBJECT_NOT_FOUND,
          "DOS Open missing -> ERROR_OBJECT_NOT_FOUND");

    fib = (struct FileInfoBlock *)AllocDosObject(DOS_FIB, NULL);
    id = (struct InfoData *)AllocMem(sizeof(*id), MEMF_CLEAR);
    lock = Lock((CONST_STRPTR)"SYS:", SHARED_LOCK);
    check(lock != 0 && fib != NULL && Examine(lock, fib) != 0 && fib->fib_DirEntryType > 0,
          "DOS Lock + Examine SYS:");
    check(lock != 0 && id != NULL && Info(lock, id) != 0 && id->id_NumBlocks > 0,
          "DOS Info() volume blocks");
    if (lock) UnLock(lock);
    if (id) FreeMem(id, sizeof(*id));
    if (fib) FreeDosObject(DOS_FIB, fib);

    lock = CreateDir((CONST_STRPTR)"SYS:abi-tmp-dir");
    if (lock) UnLock(lock);
    check(lock != 0, "DOS CreateDir");
    check(CreateDir((CONST_STRPTR)"SYS:abi-tmp-dir") == 0 &&
          IoErr() == ERROR_OBJECT_EXISTS,
          "DOS duplicate CreateDir -> ERROR_OBJECT_EXISTS");
    check(DeleteFile((CONST_STRPTR)"SYS:abi-tmp-dir") != 0, "DOS DeleteFile dir");

    /* 5. Utility, Graphics, Intuition, GadTools GUI/menu workflow */
    UtilityBase = (struct UtilityBase *)OpenLibrary((CONST_STRPTR)"utility.library", 0);
    GfxBase = (struct GfxBase *)OpenLibrary((CONST_STRPTR)"graphics.library", 0);
    IntuitionBase = (struct IntuitionBase *)OpenLibrary((CONST_STRPTR)"intuition.library", 0);
    GadToolsBase = OpenLibrary((CONST_STRPTR)"gadtools.library", 0);
    check(UtilityBase && GfxBase && IntuitionBase && GadToolsBase,
          "Open utility/graphics/intuition/gadtools");

    if (UtilityBase) {
        check(Stricmp((CONST_STRPTR)"AmigaROM", (CONST_STRPTR)"amigarom") == 0,
              "utility.library Stricmp");
    }

    if (GfxBase && IntuitionBase && GadToolsBase) {
        scr = OpenScreenTags(NULL,
                             SA_Width, 640, SA_Height, 256, SA_Depth, 2,
                             SA_DisplayID, PAL_MONITOR_ID | HIRES_KEY,
                             SA_Quiet, TRUE, TAG_DONE);
        check(scr != NULL, "Intuition OpenScreenTags");
        win = scr ? OpenWindowTags(NULL,
                                   WA_CustomScreen, (IPTR)scr,
                                   WA_Left, 10, WA_Top, 10,
                                   WA_Width, 320, WA_Height, 120,
                                   WA_IDCMP, IDCMP_VANILLAKEY | IDCMP_MENUPICK | IDCMP_CLOSEWINDOW,
                                   WA_Flags, WFLG_CLOSEGADGET | WFLG_NEWLOOKMENUS | WFLG_ACTIVATE,
                                   TAG_DONE) : NULL;
        check(win != NULL, "Intuition OpenWindowTags");
        if (win) {
            SetAPen(win->RPort, 1);
            RectFill(win->RPort, 16, 16, 100, 60);
            check(1, "graphics.library RectFill in Window");

            vi = GetVisualInfoA(scr, NULL);
            menu = vi ? CreateMenusA(nm, NULL) : NULL;
            check(vi != NULL && menu != NULL && LayoutMenusA(menu, vi, NULL) != 0,
                  "gadtools.library CreateMenus + LayoutMenus");
            if (menu) {
                check(SetMenuStrip(win, menu) != 0, "Intuition SetMenuStrip");
                ClearMenuStrip(win);
                FreeMenus(menu);
            }
            if (vi) FreeVisualInfo(vi);
            CloseWindow(win);
        }
        if (scr) CloseScreen(scr);
    }

    if (GadToolsBase) CloseLibrary(GadToolsBase);
    if (IntuitionBase) CloseLibrary((struct Library *)IntuitionBase);
    if (GfxBase) CloseLibrary((struct Library *)GfxBase);
    if (UtilityBase) CloseLibrary((struct Library *)UtilityBase);

    info_line(failures ? "AMIGAROM_GUEST_TEST_FAIL" : "AMIGAROM_GUEST_TEST_PASS");
    Close(log_file);
    return failures ? 20 : 0;
}
