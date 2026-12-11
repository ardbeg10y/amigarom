/* FS-UAE guest helper for Deluxe Paint V's ARexx command interface. */

#include <dos/dos.h>
#include <exec/ports.h>
#include <proto/dos.h>
#include <proto/exec.h>
#include <proto/rexxsyslib.h>
#include <rexx/storage.h>
#include <strings.h>
#include <string.h>

static struct MsgPort *find_dpaint(void)
{
    struct MsgPort *port;

    ForeachNode(&SysBase->PortList, port)
    {
        const char *name = port->mp_Node.ln_Name;
        if (name && !strncasecmp(name, "DPAINT", 6))
            return port;
    }
    return NULL;
}

static BOOL wait_for_file(const char *path)
{
    unsigned attempt;

    for (attempt = 0; attempt < 90; attempt++)
    {
        BPTR lock = Lock(path, ACCESS_READ);
        if (lock)
        {
            UnLock(lock);
            return TRUE;
        }
        Delay(50);
    }
    return FALSE;
}

static LONG send_command(struct MsgPort *reply, const char *text)
{
    struct RexxMsg *msg = CreateRexxMsg(reply, NULL, NULL);
    struct MsgPort *target;
    LONG result = -1;

    if (!msg)
        return result;

    msg->rm_Action = RXCOMM;
    msg->rm_Args[0] = (IPTR)CreateArgstring((STRPTR)text, strlen(text));
    if (RXARG(msg, 0))
    {
        Forbid();
        target = find_dpaint();
        if (target)
            PutMsg(target, &msg->rm_Node);
        Permit();

        if (target)
        {
            WaitPort(reply);
            GetMsg(reply);
            result = msg->rm_Result1;
        }
        DeleteArgstring(RXARG(msg, 0));
    }
    DeleteRexxMsg(msg);
    return result;
}

int main(int argc, char **argv)
{
    static const struct {
        const char *trigger;
        const char *command;
    } steps[] = {
        {"SYS:Output/draw", "LINE 80 50 250 120"},
        {"SYS:Output/save", "SAVEPIC SYS:Output/roundtrip.iff FORCE"},
        {"SYS:Output/clear", "CLEAR CURRENT"},
        {"SYS:Output/reopen", "LOADPIC SYS:Output/roundtrip.iff KEEPFMT"},
    };
    BPTR log = Open("SYS:Output/roundtrip.log", MODE_NEWFILE);
    struct MsgPort *reply = CreateMsgPort();
    unsigned step = argc == 2 && !strcasecmp(argv[1], "MOUSE") ? 1 : 0;
    int status = RETURN_FAIL;

    if (log && reply)
    {
        FPuts(log, "READY\n");
        Flush(log);
        for (; step < sizeof(steps) / sizeof(steps[0]); step++)
        {
            BOOL ok = wait_for_file(steps[step].trigger) &&
                      send_command(reply, steps[step].command) == 0;

            FPuts(log, ok ? "PASS " : "FAIL ");
            FPuts(log, steps[step].command);
            FPuts(log, "\n");
            Flush(log);
            if (!ok)
                break;
        }
        if (step == sizeof(steps) / sizeof(steps[0]))
            status = RETURN_OK;
    }
    DeleteMsgPort(reply);
    if (log)
        Close(log);
    return status;
}
