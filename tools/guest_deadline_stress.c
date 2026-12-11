/* Original deadline and shared PORTS stress suite. MIT license. */
#include <aros/asmcall.h>
#include <exec/interrupts.h>
#include <exec/errors.h>
#include <devices/trackdisk.h>
#include <devices/scsidisk.h>
#include <hardware/intbits.h>
#include <proto/exec.h>
#include <proto/dos.h>
#include <stdlib.h>
#include <string.h>
#include "native_scsi_deadlines.h"
struct Probe { volatile ULONG ticks,high,low,countdown,calls;struct IORequest * volatile abort; };
static struct Probe probe;
static struct IOStdReq *io,*other,*peer;
static struct MsgPort *port;
static UBYTE data[512],otherdata[512],peerdata[512];
static int failures;
static void say(const char *s) { while(*s)RawPutChar(*s++);RawPutChar('\n'); }
static void check(int okay,const char *s) { const char *p=okay?"PASS ":"FAIL ";while(*p)RawPutChar(*p++);say(s);if(!okay)failures++; }
static void number(ULONG n) { if(n>=10)number(n/10);RawPutChar('0'+n%10); }
static void metric(const char *name,ULONG n) { while(*name)RawPutChar(*name++);number(n);RawPutChar('\n'); }
static int filled(UBYTE *p,UBYTE v) { ULONG i;for(i=0;i<512;i++)if(p[i]!=v)return 0;return 1; }
static void setup(struct IOStdReq *r,UWORD cmd,ULONG lba,APTR buffer) { r->io_Command=cmd;r->io_Offset=lba*512;r->io_Length=cmd==CMD_UPDATE?0:512;r->io_Data=buffer; }
static LONG xfer(struct IOStdReq *r,UWORD cmd,ULONG lba,UBYTE *buffer) { setup(r,cmd,lba,buffer);return DoIO((APTR)r); }
static LONG cfg(struct IOStdReq *r,UWORD cmd,struct NativeSCSIDeadlines *c) { r->io_Command=cmd;r->io_Data=c;r->io_Length=sizeof(*c);r->io_Offset=0;return DoIO((APTR)r); }
static LONG set(struct IOStdReq *r,ULONG read,ULONG write,ULONG flush) { struct NativeSCSIDeadlines c={1,read,write,flush};return cfg(r,NSCMD_SETDEADLINES,&c); }
static int get(struct IOStdReq *r,ULONG read,ULONG write,ULONG flush) { struct NativeSCSIDeadlines c={1,0,0,0};return !cfg(r,NSCMD_GETDEADLINES,&c)&&r->io_Actual==sizeof(c)&&c.read_ms==read&&c.write_ms==write&&c.flush_ms==flush; }
static AROS_INTH1(high_ports,struct Probe *,p) { AROS_INTFUNC_INIT p->high++;return FALSE;AROS_INTFUNC_EXIT }
static AROS_INTH1(low_ports,struct Probe *,p) { AROS_INTFUNC_INIT p->low++;return FALSE;AROS_INTFUNC_EXIT }
static AROS_INTH1(vblank,struct Probe *,p) {
    AROS_INTFUNC_INIT
    p->ticks++;
    if(p->countdown && !--p->countdown && p->abort) { AbortIO(p->abort);p->calls++; }
    return FALSE;
    AROS_INTFUNC_EXIT
}
static void arm(struct IOStdReq *r,ULONG n) { Disable();probe.abort=(APTR)r;probe.countdown=n;Enable(); }
static void disarm(void) { Disable();probe.abort=NULL;probe.countdown=0;Enable(); }
static void healthy(void) { memset(otherdata,0xcc,512);check(!xfer(other,CMD_READ,16,otherdata)&&filled(otherdata,0)&&other->io_Actual==512,"healthy peer request after deadline recovery"); }
int main(int argc,char **argv) {
    const char *device=argc>1?argv[1]:"scsi_a3000.device";ULONG unit=argc>2?atoi(argv[2]):0;
    struct Interrupt high={0},low={0},timer={0};
    struct NativeSCSIDeadlines c={1,0,0,0};
    ULONG before,irq_before,i;LONG error;
    port=CreateMsgPort();io=port?(APTR)CreateIORequest(port,sizeof(*io)):NULL;
    other=port?(APTR)CreateIORequest(port,sizeof(*other)):NULL;peer=port?(APTR)CreateIORequest(port,sizeof(*peer)):NULL;
    say("AMIGAROM_GUEST_TEST_BEGIN");check(io&&other&&peer,"allocate deadline stress requests");if(!io||!other||!peer)return 20;
    check(!OpenDevice(device,unit,(APTR)io,0),"open deadline primary");
    check(!OpenDevice(device,unit,(APTR)other,0),"open second handle to same unit");
    check(!OpenDevice(device,2,(APTR)peer,0),"open independent target");
    if(!io->io_Device||!other->io_Device||!peer->io_Device)return 20;
    if(argc>3) {
        check(get(io,2000,2000,2000),"query configurable deadline ABI");
        check(!set(io,4000,500,1000),"set per-command deadline classes");goto done;
    }
    high.is_Node.ln_Type=low.is_Node.ln_Type=timer.is_Node.ln_Type=NT_INTERRUPT;
    high.is_Node.ln_Name=low.is_Node.ln_Name=timer.is_Node.ln_Name="AMIGAROM shared stress observer";
    high.is_Node.ln_Pri=40;low.is_Node.ln_Pri=-40;timer.is_Node.ln_Pri=-20;
    high.is_Code=(APTR)high_ports;low.is_Code=(APTR)low_ports;timer.is_Code=(APTR)vblank;
    high.is_Data=low.is_Data=timer.is_Data=&probe;
    AddIntServer(INTB_PORTS,&high);AddIntServer(INTB_PORTS,&low);AddIntServer(INTB_VERTB,&timer);
    check(get(io,2000,2000,2000),"initial defaults are 2000 ms per command class");
    check(!set(io,150,700,900)&&io->io_Actual==sizeof(c),"set independent read write and flush deadlines");
    check(get(other,150,700,900),"same-unit second handle sees configured deadlines");
    check(get(peer,2000,2000,2000),"other target retains independent defaults");
    c.version=2;check(cfg(io,NSCMD_SETDEADLINES,&c)==IOERR_BADLENGTH&&!io->io_Actual,"reject unknown configuration version");
    c.version=1;c.read_ms=19;c.write_ms=700;c.flush_ms=900;
    check(cfg(io,NSCMD_SETDEADLINES,&c)==IOERR_BADLENGTH&&!io->io_Actual,"reject deadline below supported minimum");
    c.read_ms=500;c.write_ms=120001;
    check(cfg(io,NSCMD_SETDEADLINES,&c)==IOERR_BADLENGTH&&!io->io_Actual,"reject deadline above supported maximum");
    check(get(io,150,700,900),"invalid multi-field update leaves all settings unchanged");
    io->io_Command=NSCMD_GETDEADLINES;io->io_Data=NULL;io->io_Length=sizeof(c);
    check(DoIO((APTR)io)==IOERR_BADLENGTH&&!io->io_Actual,"reject null configuration buffer");
    io->io_Data=&c;io->io_Length=sizeof(c)-1;
    check(DoIO((APTR)io)==IOERR_BADLENGTH&&!io->io_Actual,"reject incorrect configuration length");
    check(!set(io,20,120000,20)&&get(other,20,120000,20),"accept inclusive minimum and maximum deadlines");
    check(!set(io,0,0,0)&&get(io,2000,2000,2000),"zero settings restore documented defaults");
    /* Eight PAL frames is 160 ms: 150 ms rounds up to eight ticks. Use a
     * longer 30-frame command for a deterministic short timeout. */
    check(!set(io,150,700,900),"configure short read deadline");
    before=probe.ticks;irq_before=probe.high;memset(data,0xcc,512);
    say("STRESS_STAGE short read timeout");error=xfer(io,CMD_READ,101,data);
    check(error==HFERR_SelTimeout&&!io->io_Actual&&probe.ticks-before>=7&&probe.ticks-before<=12,"short deadline expires at rounded PAL tick boundary");
    check(filled(data,0xcc),"timeout does not publish pending read data");
    check(probe.high-irq_before>100,"independent shared interrupt storm runs during timeout");
    Delay(35);check(!GetMsg(port)&&filled(data,0xcc),"late status after timeout cannot alter request or reply");healthy();
    check(!set(io,1000,700,900),"configure longer deadline for same slow command");
    before=probe.ticks;irq_before=probe.high;
    say("STRESS_STAGE successful slow read");error=xfer(io,CMD_READ,101,data);
    check(!error&&io->io_Actual==512&&filled(data,0)&&probe.ticks-before>=29&&probe.ticks-before<=38,"same slow read succeeds within longer configured deadline");
    check(probe.high-irq_before>1000&&probe.low>1000,"both sides of shared interrupt chain survive sustained storm");
    check(!set(io,0,0,0),"restore defaults before beyond-default slow test");
    before=probe.ticks;memset(data,0xcc,512);
    say("STRESS_STAGE beyond default timeout");error=xfer(io,CMD_READ,102,data);
    check(error==HFERR_SelTimeout&&!io->io_Actual&&probe.ticks-before>=98&&probe.ticks-before<=110,"default two-second limit rejects 120-frame command");
    Delay(25);healthy();
    check(!set(io,4000,700,900),"extend read deadline beyond old fixed two-second limit");
    before=probe.ticks;say("STRESS_STAGE extended slow success");error=xfer(io,CMD_READ,102,data);
    check(!error&&io->io_Actual==512&&filled(data,0)&&probe.ticks-before>=119&&probe.ticks-before<=132,"120-frame read succeeds with four-second deadline under storm");
    check(get(io,4000,700,900),"executing read never overwrites other deadline classes");
    check(!set(io,100,600,100),"configure unequal read write flush limits");
    memset(data,0x5a,512);before=probe.ticks;
    say("STRESS_STAGE slow write");error=xfer(io,CMD_WRITE,112,data);
    check(!error&&io->io_Actual==512&&probe.ticks-before>=11,"slow write uses write deadline instead of short read limit");
    check(!xfer(io,CMD_READ,112,data)&&filled(data,0x5a),"slow write payload persists correctly");
    memset(data,0,512);check(!xfer(io,CMD_WRITE,112,data),"restore slow write marker");
    memset(data,0x69,512);check(!xfer(io,CMD_WRITE,121,data),"prepare slow flush marker");
    before=probe.ticks;error=xfer(io,CMD_UPDATE,0,NULL);
    check(error==HFERR_SelTimeout&&!io->io_Actual&&probe.ticks-before>=4&&probe.ticks-before<=9,"flush uses separately configured short deadline");
    Delay(16);check(!xfer(io,CMD_READ,121,data)&&filled(data,0x69),"flush timeout preserves acknowledged data without rollback promise");
    check(!set(io,100,600,600),"extend flush deadline independently");
    check(!xfer(io,CMD_WRITE,121,data),"rearm slow flush completion");before=probe.ticks;
    check(!xfer(io,CMD_UPDATE,0,NULL)&&probe.ticks-before>=11,"same slow flush succeeds with longer flush deadline");
    memset(data,0,512);check(!xfer(io,CMD_WRITE,121,data)&&!xfer(io,CMD_UPDATE,0,NULL),"restore and synchronize flush marker");
    check(!set(io,1000,600,600),"configure deadline for storm cancellation sweep");
    {
        ULONG aborted=0,completed=0,calls=probe.calls;int okay=1;
        for(i=0;i<12;i++) {
            memset(data,0xcc,512);setup(io,CMD_READ,103,data);
            Forbid();SendIO((APTR)io);arm(io,i%3==0?1:i%3==1?12:16);Permit();
            error=WaitIO((APTR)io);disarm();
            if(error==IOERR_ABORTED) { aborted++;if(!((!io->io_Actual&&filled(data,0xcc))||(io->io_Actual==512&&filled(data,0))))okay=0; }
            else if(!error&&io->io_Actual==512&&filled(data,0))completed++;
            else okay=0;
            if(GetMsg(port))okay=0;
        }
        check(okay,"12 storm completion versus ISR cancellation races preserve counts and buffers");
        check(aborted&&completed&&probe.calls>calls,"storm sweep observes cancellation and successful completion");
        check(!GetMsg(port),"storm completion races reply exactly once");
    }
    healthy();
    /* Config changes queue behind an active slow command; cancellation of
     * the config request must not mutate unit settings. */
    setup(io,CMD_READ,105,data);c.version=1;c.read_ms=20;c.write_ms=20;c.flush_ms=20;
    other->io_Command=NSCMD_SETDEADLINES;other->io_Data=&c;other->io_Length=sizeof(c);
    setup(peer,CMD_READ,16,peerdata);
    Forbid();SendIO((APTR)io);SendIO((APTR)other);SendIO((APTR)peer);arm(other,1);Permit();
    check(WaitIO((APTR)other)==IOERR_ABORTED&&!other->io_Actual,"ISR cancellation removes queued configuration update");
    disarm();AbortIO((APTR)io);
    check(WaitIO((APTR)io)==IOERR_ABORTED&&!io->io_Actual,"active slow command wakes promptly when cancelled under storm");
    check(!WaitIO((APTR)peer)&&peer->io_Actual==512&&filled(peerdata,0),"different target completes behind storm cancellation");
    check(get(other,1000,600,600),"cancelled configuration never changes effective deadlines");
    Delay(35);check(!GetMsg(port),"storm continues after reset without stale replies");healthy();
    check(!set(io,100,600,600),"configure deadline versus cancellation race");
    setup(io,CMD_READ,104,data);memset(data,0xcc,512);
    Forbid();SendIO((APTR)io);arm(io,5);Permit();error=WaitIO((APTR)io);disarm();
    check(error==IOERR_ABORTED&&!io->io_Actual&&filled(data,0xcc),"ISR cancellation wins simultaneous configurable deadline expiration");
    Delay(18);healthy();
    /* Hold the priority-0 worker off the CPU while IRQs remain enabled:
     * expiry occurs at tick 5 and good status arrives at tick 12. A late
     * interrupt must not turn the already-expired command into success. */
    memset(data,0xcc,512);setup(io,CMD_READ,104,data);
    {
        LONG priority=SetTaskPri(FindTask(NULL),10);
        before=probe.ticks;SendIO((APTR)io);Delay(1);
        while(probe.ticks-before<17) { /* VBlank and shared IRQs keep running. */ }
        error=WaitIO((APTR)io);SetTaskPri(FindTask(NULL),priority);
        check(error==HFERR_SelTimeout&&!io->io_Actual&&filled(data,0xcc),"late good status cannot replace timeout while worker scheduling is delayed");
    }
    healthy();
    {
        int okay=1;LONG priority=SetTaskPri(FindTask(NULL),10);
        for(i=0;i<6;i++)if(xfer(io,CMD_READ,106,data)||!filled(data,0))okay=0;
        SetTaskPri(FindTask(NULL),priority);check(okay,"higher-priority caller completes repeated slow commands under storms");
        priority=SetTaskPri(FindTask(NULL),-5);okay=1;
        for(i=0;i<6;i++)if(xfer(io,CMD_READ,106,data)||!filled(data,0))okay=0;
        SetTaskPri(FindTask(NULL),priority);check(okay,"lower-priority caller completes repeated slow commands under storms");
    }
    check(probe.high>10000&&probe.low>10000,"both shared interrupt observers service over ten thousand interrupts");
    metric("STRESS_METRICS high=",probe.high);metric("STRESS_METRICS low=",probe.low);metric("STRESS_METRICS isr_aborts=",probe.calls);
    check(!set(io,0,0,0)&&get(other,2000,2000,2000),"restore default deadlines through shared unit handle");
    Delay(20);check(!GetMsg(port),"all delayed callbacks and storm races leave reply port empty");
    disarm();RemIntServer(INTB_VERTB,&timer);RemIntServer(INTB_PORTS,&low);RemIntServer(INTB_PORTS,&high);
done:
    CloseDevice((APTR)io);CloseDevice((APTR)other);CloseDevice((APTR)peer);
    DeleteIORequest((APTR)io);DeleteIORequest((APTR)other);DeleteIORequest((APTR)peer);DeleteMsgPort(port);
    say(failures?"AMIGAROM_GUEST_TEST_FAIL":"AMIGAROM_GUEST_TEST_PASS");return failures?20:0;
}
