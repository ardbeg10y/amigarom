/* Original native SCSI interrupt/watchdog/race tests. MIT license. */
#include <aros/asmcall.h>
#include <exec/interrupts.h>
#include <exec/errors.h>
#include <devices/trackdisk.h>
#include <devices/scsidisk.h>
#include <hardware/custom.h>
#include <hardware/intbits.h>
#include <proto/exec.h>
#include <proto/dos.h>
#include <stdlib.h>
#include <string.h>
static struct Custom * const custom=(APTR)0xdff000;
struct Probe {
    volatile ULONG ticks,countdown,release,calls;
    struct IORequest * volatile request;
};
static struct Probe probe;
static int failures;
static UBYTE data[512],queued_data[512],peer_data[512];
static struct IOStdReq *io,*queued,*peer;
static void say(const char *s) { while(*s)RawPutChar(*s++);RawPutChar('\n'); }
static void check(int okay,const char *s) { const char *p=okay?"PASS ":"FAIL ";while(*p)RawPutChar(*p++);say(s);if(!okay)failures++; }
static int filled(UBYTE *p,UBYTE v) { ULONG i;for(i=0;i<512;i++)if(p[i]!=v)return 0;return 1; }
static void setup(struct IOStdReq *r,UWORD cmd,ULONG lba,APTR buffer) {
    r->io_Command=cmd;r->io_Offset=lba*512;r->io_Length=cmd==CMD_UPDATE?0:512;r->io_Data=buffer;
}
static LONG read_sector(struct IOStdReq *r,ULONG lba,UBYTE *buffer) { setup(r,CMD_READ,lba,buffer);return DoIO((APTR)r); }
static AROS_INTH1(vblank_probe,struct Probe *,p)
{
    AROS_INTFUNC_INIT
    p->ticks++;
    if(p->release && !--p->release) custom->intena=INTF_SETCLR|INTF_PORTS;
    if(p->countdown && !--p->countdown && p->request) { AbortIO(p->request);p->calls++; }
    return FALSE;
    AROS_INTFUNC_EXIT
}
static void arm_abort(struct IOStdReq *request,ULONG ticks,ULONG release) {
    Disable();probe.request=(APTR)request;probe.countdown=ticks;probe.release=release;Enable();
}
static void disarm(void) { Disable();probe.request=NULL;probe.countdown=probe.release=0;Enable(); }
static void mask_ports(void) { custom->intena=INTF_PORTS; }
static void enable_ports(void) { custom->intena=INTF_SETCLR|INTF_PORTS; }
static void healthy(void) {
    memset(queued_data,0xcc,512);
    check(!read_sector(queued,16,queued_data)&&queued->io_Actual==512&&filled(queued_data,0),"healthy interrupt completion after recovery");
}
int main(int argc,char **argv) {
    const char *device=argc>1?argv[1]:"scsi_a3000.device";
    ULONG unit=argc>2?atoi(argv[2]):0;
    int control=argc>3;
    struct MsgPort *port=CreateMsgPort();
    struct Interrupt interrupt={0};
    ULONG before,i;
    io=port?(APTR)CreateIORequest(port,sizeof(*io)):NULL;
    queued=port?(APTR)CreateIORequest(port,sizeof(*queued)):NULL;
    peer=port?(APTR)CreateIORequest(port,sizeof(*peer)):NULL;
    say("AMIGAROM_GUEST_TEST_BEGIN");
    check(io&&queued&&peer,"allocate interrupt test requests");if(!io||!queued||!peer)return 20;
    check(!OpenDevice(device,unit,(APTR)io,0),"open interrupt test primary");
    check(!OpenDevice(device,unit,(APTR)queued,0),"open independent primary request");
    check(!OpenDevice(device,2,(APTR)peer,0),"open interrupt isolation peer");
    if(!io->io_Device||!queued->io_Device||!peer->io_Device)return 20;
    interrupt.is_Node.ln_Type=NT_INTERRUPT;interrupt.is_Node.ln_Name="AMIGAROM IRQ race probe";
    interrupt.is_Node.ln_Pri=-20;interrupt.is_Code=(APTR)vblank_probe;interrupt.is_Data=&probe;
    AddIntServer(INTB_VERTB,&interrupt);
    /* Mask the CPU's shared PORTS source, preserving VBlank watchdog service.
     * The target still completes with good status: polling would succeed. */
    memset(data,0xcc,512);before=probe.ticks;
    say("IRQ_STAGE masked completion");mask_ports();
    {
        LONG error=read_sector(io,88,data);
        enable_ports();
        check(error==HFERR_SelTimeout&&!io->io_Actual&&probe.ticks-before>=95&&probe.ticks-before<=150,
              "masked controller IRQ reaches watchdog instead of polling success");
    }
    if(control)goto finish;
    check(filled(data,0xcc),"lost-interrupt timeout never publishes completed bounce buffer");
    healthy();
    memset(data,0xcc,512);setup(io,CMD_READ,89,data);
    say("IRQ_STAGE delayed completion");SendIO((APTR)io);
    check(!WaitIO((APTR)io)&&io->io_Actual==512&&filled(data,0),"delayed controller interrupt completes successfully");
    check(!GetMsg(port),"delayed completion replies exactly once");
    {
        ULONG aborted=0,completed=0,called_before=probe.calls;int okay=1;
        for(i=0;i<24;i++) {
            LONG error;
            memset(data,0xcc,512);setup(io,CMD_READ,90,data);
            Forbid();SendIO((APTR)io);arm_abort(io,1+i%3,0);Permit();
            error=WaitIO((APTR)io);disarm();
            if(error==IOERR_ABORTED) {
                aborted++;
                if(!((!io->io_Actual&&filled(data,0xcc))||(io->io_Actual==512&&filled(data,0))))okay=0;
            } else if(!error&&io->io_Actual==512&&filled(data,0))completed++;
            else okay=0;
            if(GetMsg(port))okay=0;
        }
        check(okay,"24 interrupt-handler abort versus completion races preserve data and byte counts");
        check(aborted&&completed,"race sweep observes both cancellation and completed outcomes");
        check(probe.calls>called_before,"AbortIO executes from the VBlank interrupt handler");
        check(!GetMsg(port),"completion races leave no duplicate replies");
    }
    healthy();
    /* Queue removal from interrupt context while another command owns DMA. */
    memset(data,0xcc,512);memset(queued_data,0xcc,512);memset(peer_data,0xcc,512);
    setup(io,CMD_READ,88,data);setup(queued,CMD_READ,80,queued_data);setup(peer,CMD_READ,16,peer_data);
    before=probe.calls;
    say("IRQ_STAGE queued interrupt abort");mask_ports();
    Forbid();SendIO((APTR)io);SendIO((APTR)queued);SendIO((APTR)peer);arm_abort(queued,1,0);Permit();
    check(WaitIO((APTR)queued)==IOERR_ABORTED&&!queued->io_Actual,"interrupt handler removes queued request while primary is active");
    disarm();AbortIO((APTR)io);
    check(WaitIO((APTR)io)==IOERR_ABORTED&&!io->io_Actual,"active cancellation wakes sleeping interrupt worker");
    enable_ports();
    check(probe.calls==before+1&&filled(data,0xcc)&&filled(queued_data,0xcc),"interrupt queue removal preserves both caller buffers");
    check(!WaitIO((APTR)peer)&&peer->io_Actual==512&&filled(peer_data,0),"peer queued behind cancelled command completes normally");
    check(!GetMsg(port),"queued and active interrupt cancellations each reply once");
    healthy();
    /* A reset invalidates the pending controller callback. The test backend
     * later pulses shared PORTS without asserting this controller's status. */
    memset(data,0xcc,512);setup(io,CMD_READ,91,data);
    say("IRQ_STAGE stale interrupt after cancellation");mask_ports();
    Forbid();SendIO((APTR)io);arm_abort(io,1,0);Permit();
    check(WaitIO((APTR)io)==IOERR_ABORTED&&!io->io_Actual,"cancel command with delayed controller interrupt pending");
    disarm();enable_ports();Delay(8);
    check(!GetMsg(port)&&filled(data,0xcc),"stale callback and shared pulse cannot reply or modify cancelled request");
    healthy();
    check(!read_sector(io,92,data)&&filled(data,0),"normal completion before duplicate shared interrupt pulse");
    Delay(4);check(!GetMsg(port),"duplicate shared pulse produces no second reply");
    healthy();
    /* Watchdog and interrupt-context cancellation become ready on the same
     * VBlank. The worker's documented ordering gives cancellation priority. */
    memset(data,0xcc,512);setup(io,CMD_READ,93,data);
    say("IRQ_STAGE timeout cancellation race");mask_ports();
    Forbid();SendIO((APTR)io);arm_abort(io,100,0);Permit();
    check(WaitIO((APTR)io)==IOERR_ABORTED&&!io->io_Actual,"cancellation wins when watchdog expires on the same VBlank");
    disarm();enable_ports();Delay(3);
    check(!GetMsg(port)&&filled(data,0xcc),"timeout-cancellation race has one reply and no caller write");
    healthy();
    /* An acknowledged write can already be committed before its flush IRQ.
     * Cancellation never promises rollback of that physical command. */
    memset(data,0x5a,512);setup(io,CMD_WRITE,120,data);
    check(!DoIO((APTR)io)&&io->io_Actual==512,"write marker before active flush cancellation");
    setup(io,CMD_UPDATE,0,NULL);mask_ports();
    Forbid();SendIO((APTR)io);arm_abort(io,1,0);Permit();
    check(WaitIO((APTR)io)==IOERR_ABORTED&&!io->io_Actual,"interrupt handler cancels active flush wait");
    disarm();enable_ports();Delay(4);
    check(!read_sector(io,120,data)&&filled(data,0x5a),"flush cancellation does not corrupt acknowledged data");
    memset(data,0,512);setup(io,CMD_WRITE,120,data);
    check(!DoIO((APTR)io),"restore flush marker sector");
    setup(io,CMD_UPDATE,0,NULL);check(!DoIO((APTR)io),"explicit flush succeeds after cancellation");
    {
        LONG saved=SetTaskPri(FindTask(NULL),10);int okay=1;
        for(i=0;i<4;i++)if(read_sector(io,16,data)||io->io_Actual!=512||!filled(data,0))okay=0;
        SetTaskPri(FindTask(NULL),saved);
        check(okay,"higher-priority caller blocks without starving device worker");
        saved=SetTaskPri(FindTask(NULL),-5);okay=1;
        for(i=0;i<4;i++)if(read_sector(io,16,data)||io->io_Actual!=512||!filled(data,0))okay=0;
        SetTaskPri(FindTask(NULL),saved);
        check(okay,"lower-priority caller receives completed requests");
    }
    Delay(4);check(!GetMsg(port),"all watchdog and cancellation races leave reply port empty");
finish:
    disarm();enable_ports();RemIntServer(INTB_VERTB,&interrupt);
    CloseDevice((APTR)io);CloseDevice((APTR)queued);CloseDevice((APTR)peer);
    DeleteIORequest((APTR)io);DeleteIORequest((APTR)queued);DeleteIORequest((APTR)peer);DeleteMsgPort(port);
    say(failures?"AMIGAROM_GUEST_TEST_FAIL":"AMIGAROM_GUEST_TEST_PASS");return failures?20:0;
}
