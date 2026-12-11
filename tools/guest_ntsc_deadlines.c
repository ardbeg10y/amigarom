/* Original PAL/NTSC deadline timing tests. MIT license. */
#include <aros/asmcall.h>
#include <exec/execbase.h>
#include <exec/interrupts.h>
#include <exec/errors.h>
#include <devices/timer.h>
#include <devices/scsidisk.h>
#include <hardware/custom.h>
#include <hardware/intbits.h>
#include <proto/exec.h>
#include <proto/dos.h>
#include <proto/timer.h>
#include <stdlib.h>
#include <string.h>
#include "native_scsi_deadlines.h"
struct Device *TimerBase;
static volatile ULONG ticks;
static int failures;
static UBYTE data[512];
static void say(const char *s) { while(*s)RawPutChar(*s++);RawPutChar('\n'); }
static void number(ULONG n) { if(n>=10)number(n/10);RawPutChar('0'+n%10); }
static void check(int okay,const char *s) { const char *p=okay?"PASS ":"FAIL ";while(*p)RawPutChar(*p++);say(s);if(!okay)failures++; }
static AROS_INTH1(clock_tick,void *,unused) { AROS_INTFUNC_INIT ticks++;return FALSE;AROS_INTFUNC_EXIT }
static LONG policy(struct IOStdReq *io,ULONG ms) { struct NativeSCSIDeadlines c={1,ms,ms,ms};io->io_Command=NSCMD_SETDEADLINES;io->io_Data=&c;io->io_Length=sizeof(c);return DoIO((APTR)io); }
int main(int argc,char **argv) {
    struct MsgPort *port=CreateMsgPort();struct IOStdReq *io=port?(APTR)CreateIORequest(port,sizeof(*io)):NULL;
    struct timerequest *timer=port?(APTR)CreateIORequest(port,sizeof(*timer)):NULL;
    struct Interrupt irq={0};struct ExecBase *exec=*(APTR *)4;
    struct Custom *custom=(APTR)0xdff000;
    ULONG wanted=argc>3?atoi(argv[3]):60,hz=exec->VBlankFrequency,i,rate;
    const ULONG policies[]={20,21,100,150,151,2000};
    struct EClockVal start,end;
    say("AMIGAROM_GUEST_TEST_BEGIN");
    check(io&&timer,"allocate timing requests");if(!io||!timer)return 20;
    check(!OpenDevice(argc>1?argv[1]:"scsi_a3000.device",argc>2?atoi(argv[2]):0,(APTR)io,0),"open native timing unit");
    check(!OpenDevice("timer.device",UNIT_MICROHZ,(APTR)timer,0),"open independent EClock timer");
    if(!io->io_Device||!timer->tr_node.io_Device)return 20;
    TimerBase=timer->tr_node.io_Device;
    check(hz==wanted,"Exec VBlankFrequency matches selected PAL or NTSC mode");
    irq.is_Node.ln_Type=NT_INTERRUPT;irq.is_Node.ln_Name="AMIGAROM deadline clock";irq.is_Node.ln_Pri=-20;irq.is_Code=(APTR)clock_tick;
    AddIntServer(INTB_VERTB,&irq);
    rate=ReadEClock(&start);
    check(rate>700000&&rate<720000,"EClock frequency is independent of VBlank tick counter");
    for(i=0;i<sizeof(policies)/sizeof(*policies);i++) {
        ULONG ms=policies[i],before,elapsed,expected=(ms*wanted+999)/1000,delta;
        LONG error;
        check(!policy(io,ms),"configure measured deadline");
        /* The backend delays completion status beyond two seconds. Keep
         * PORTS enabled: CIA EClock overflow service shares that chain. */
        memset(data,0xcc,sizeof(data));io->io_Command=CMD_READ;io->io_Data=data;io->io_Length=512;io->io_Offset=102*512;
        before=ticks;ReadEClock(&start);error=DoIO((APTR)io);ReadEClock(&end);
        elapsed=ticks-before;delta=end.ev_lo-start.ev_lo;
        RawPutChar('T');RawPutChar('I');RawPutChar('M');RawPutChar('E');RawPutChar(' ');
        number(ms);RawPutChar(' ');number(hz);RawPutChar(' ');number(elapsed);RawPutChar(' ');number(delta);RawPutChar(' ');number(rate);RawPutChar('\n');
        check(error==HFERR_SelTimeout&&!io->io_Actual,"slow controller completion reaches configured timeout");
        check(elapsed>=expected&&elapsed<=expected+2,"deadline rounds upward at actual display frequency");
        {
            ULONG measured=delta*1000/rate,upper=(expected+3)*1000/wanted,lower=expected>1?(expected-1)*1000/wanted:0;
            check(measured>=lower&&measured<=upper,"independent EClock duration matches deadline tick budget");
        }
        { ULONG j;int okay=1;for(j=0;j<512;j++)if(data[j]!=0xcc)okay=0;check(okay,"timeout leaves caller buffer untouched"); }
        io->io_Command=CMD_READ;io->io_Data=data;io->io_Length=512;io->io_Offset=16*512;
        check(!DoIO((APTR)io)&&io->io_Actual==512,"native interrupt completion recovers after measured timeout");
    }
    check(!policy(io,0),"restore default policy after timing suite");
    RemIntServer(INTB_VERTB,&irq);CloseDevice((APTR)timer);CloseDevice((APTR)io);
    DeleteIORequest((APTR)timer);DeleteIORequest((APTR)io);DeleteMsgPort(port);
    say(failures?"AMIGAROM_GUEST_TEST_FAIL":"AMIGAROM_GUEST_TEST_PASS");return failures?20:0;
}
