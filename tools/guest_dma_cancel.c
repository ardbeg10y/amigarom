/* Original active DMA and request-cancellation tests. MIT license. */
#include <exec/memory.h>
#include <exec/errors.h>
#include <devices/trackdisk.h>
#include <devices/scsidisk.h>
#include <proto/exec.h>
#include <proto/dos.h>
#include <stdlib.h>
#include <string.h>
static int failures;
static struct IOStdReq *io,*queued,*peer;
static UBYTE data[1536],other[512],peerdata[512];
static void say(const char *s) { while(*s)RawPutChar(*s++);RawPutChar('\n'); }
static void check(int ok,const char *s) { const char *p=ok?"PASS ":"FAIL ";while(*p)RawPutChar(*p++);say(s);if(!ok)failures++; }
static void setup(struct IOStdReq *r,UWORD cmd,ULONG lba,ULONG bytes,void *buffer) {
    r->io_Command=cmd;r->io_Offset=lba*512;r->io_Length=bytes;r->io_Data=buffer;
}
static LONG transfer(struct IOStdReq *r,UWORD cmd,ULONG lba,ULONG bytes,void *buffer) {
    setup(r,cmd,lba,bytes,buffer);return DoIO((APTR)r);
}
static int filled(UBYTE *p,unsigned n,UBYTE value) { unsigned i;for(i=0;i<n;i++)if(p[i]!=value)return 0;return 1; }
static void pattern(unsigned n,unsigned seed) { unsigned i;for(i=0;i<n;i++)data[i]=(UBYTE)(i^seed); }
static int matches(unsigned n,unsigned seed) { unsigned i;for(i=0;i<n;i++)if(data[i]!=(UBYTE)(i^seed))return 0;return 1; }
static void healthy(void) {
    memset(other,0xcc,512);
    check(!transfer(queued,CMD_READ,16,512,other)&&queued->io_Actual==512&&filled(other,512,0),"healthy read after DMA recovery");
}
static void abort_active(ULONG lba,int writing,unsigned bytes,ULONG actual) {
    if(writing)pattern(bytes,0x96);else memset(data,0xcc,bytes);
    setup(io,writing?CMD_WRITE:CMD_READ,lba,bytes,data);
    SendIO((APTR)io);
    Delay(2);
    check(!CheckIO((APTR)io),"request remains active during stalled DMA");
    say("DMA_STAGE abort active");
    AbortIO((APTR)io);
    check(WaitIO((APTR)io)==IOERR_ABORTED&&io->io_Actual==actual,"active cancellation returns aborted and completed-prefix bytes");
}
int main(int argc,char **argv) {
    const char *device=argc>1?argv[1]:"scsi_a3000.device";
    ULONG unit=argc>2?atoi(argv[2]):0;
    int control=argc>3;
    struct MsgPort *port=CreateMsgPort();
    unsigned i;
    io=port?(APTR)CreateIORequest(port,sizeof(*io)):0;
    queued=port?(APTR)CreateIORequest(port,sizeof(*queued)):0;
    peer=port?(APTR)CreateIORequest(port,sizeof(*peer)):0;
    say("AMIGAROM_GUEST_TEST_BEGIN");
    check(io&&queued&&peer,"allocate cancellation requests");
    if(!io||!queued||!peer)return 20;
    check(!OpenDevice(device,unit,(APTR)io,0),"open active unit");
    check(!OpenDevice(device,unit,(APTR)queued,0),"open queued unit independently");
    check(!OpenDevice(device,2,(APTR)peer,0),"open independent target peer");
    if(!io->io_Device||!queued->io_Device||!peer->io_Device)return 20;
    if(control) {
        memset(data,0xcc,512);setup(io,CMD_READ,68,512,data);
        SendIO((APTR)io);
        check(!CheckIO((APTR)io),"SendIO returns while native transfer is pending");
        AbortIO((APTR)io);
        check(WaitIO((APTR)io)==IOERR_ABORTED,"AbortIO cancels the pending transfer");
        goto finish;
    }
    for(i=0;i<4;i++) {
        ULONG lba=64+i;int writing=i>=2;
        LONG error;
        if(writing)pattern(512,0x5a);else memset(data,0xcc,512);
        say("DMA_STAGE automatic recovery");
        error=transfer(io,writing?CMD_WRITE:CMD_READ,lba,512,data);
        check(error==(i&1?HFERR_SelTimeout:HFERR_Phase)&&!io->io_Actual,"post-DMA fault returns correct error and zero completed bytes");
        check(writing?matches(512,0x5a):filled(data,512,0xcc),"partial DMA never corrupts caller buffer");
        healthy();
        check(!transfer(io,CMD_READ,lba,512,data)&&io->io_Actual==512&&filled(data,512,0),"one-shot fault cleared and incomplete write not replayed");
    }
    memset(data,0xcc,sizeof(data));
    check(transfer(io,CMD_READ,71,1536,data)==HFERR_Phase&&io->io_Actual==512,"DMA failure reports completed read prefix");
    check(filled(data,512,0)&&filled(data+512,1024,0xcc),"failed DMA sector and later read suffix untouched");
    healthy();
    pattern(1536,0x37);
    check(transfer(io,CMD_WRITE,75,1536,data)==HFERR_Phase&&io->io_Actual==512,"DMA failure reports completed write prefix");
    check(!transfer(io,CMD_READ,75,512,data)&&matches(512,0x37),"completed write prefix persists");
    check(!transfer(io,CMD_READ,76,512,data)&&filled(data,512,0),"half-transferred failed write stays uncommitted");
    memset(data,0,512);check(!transfer(io,CMD_WRITE,75,512,data),"restore completed write scratch sector");
    /* Queued cancellation is deterministic: worker cannot start until Permit. */
    memset(data,0xcc,512);memset(other,0xcc,512);memset(peerdata,0xcc,512);
    setup(io,CMD_READ,68,512,data);setup(queued,CMD_READ,80,512,other);setup(peer,CMD_READ,16,512,peerdata);
    Forbid();
    SendIO((APTR)io);SendIO((APTR)queued);SendIO((APTR)peer);
    check(!CheckIO((APTR)io),"SendIO returns without waiting for controller");
    AbortIO((APTR)queued);
    check(CheckIO((APTR)queued)&&WaitIO((APTR)queued)==IOERR_ABORTED&&!queued->io_Actual,"queued AbortIO removes and replies request immediately");
    Permit();
    check(filled(other,512,0xcc),"cancelled queued request never accesses caller data");
    Delay(2);
    check(!CheckIO((APTR)io),"active read remains pending after real DMA prefix");
    say("DMA_STAGE abort active read");AbortIO((APTR)io);
    check(WaitIO((APTR)io)==IOERR_ABORTED&&!io->io_Actual,"abort active read stops DMA before reply");
    check(filled(data,512,0xcc),"aborted read never publishes partial sector");
    check(!WaitIO((APTR)peer)&&peer->io_Actual==512&&filled(peerdata,512,0),"queued peer completes after active cancellation");
    Delay(2);
    check(!GetMsg(port)&&filled(data,512,0xcc),"one reply per request and no late caller write");
    {
        BYTE error=io->io_Error;ULONG actual=io->io_Actual;
        AbortIO((APTR)io);
        check(io->io_Error==error&&io->io_Actual==actual&&!GetMsg(port),"AbortIO after completion leaves reply state unchanged");
    }
    healthy();
    abort_active(69,1,512,0);
    check(matches(512,0x96),"active write cancellation preserves caller payload");
    check(!transfer(io,CMD_READ,69,512,data)&&filled(data,512,0),"cancelled partial write is not committed or replayed");
    healthy();
    abort_active(77,0,1536,512);
    check(filled(data,512,0)&&filled(data+512,1024,0xcc),"cancelled multi-sector read preserves completed prefix only");
    healthy();
    abort_active(78,1,1536,512);
    check(!transfer(io,CMD_READ,78,512,data)&&matches(512,0x96),"cancelled multi-sector write retains completed prefix");
    check(!transfer(io,CMD_READ,79,1024,data)&&filled(data,1024,0),"cancelled write leaves partial and later sectors uncommitted");
    memset(data,0,512);check(!transfer(io,CMD_WRITE,78,512,data),"restore cancelled write prefix sector");
    {
        int okay=1;
        for(i=0;i<32;i++) {
            setup(io,CMD_READ,81,512,data);
            Forbid();SendIO((APTR)io);AbortIO((APTR)io);AbortIO((APTR)io);
            if(!CheckIO((APTR)io)||WaitIO((APTR)io)!=IOERR_ABORTED||io->io_Actual)okay=0;
            Permit();
            if(GetMsg(port))okay=0;
        }
        check(okay,"32 queued request reuse cycles have exactly one aborted reply");
    }
    healthy();
    {
        struct IOStdReq *unowned=(APTR)CreateIORequest(port,sizeof(*io));
        int okay=unowned!=0;
        if(unowned) {
            unowned->io_Device=io->io_Device;unowned->io_Unit=io->io_Unit;
            unowned->io_Error=19;unowned->io_Actual=123;
            AbortIO((APTR)unowned);
            okay=unowned->io_Error==19&&unowned->io_Actual==123&&!GetMsg(port);
            DeleteIORequest((APTR)unowned);
        }
        check(okay,"unowned request cancellation does not mutate or reply");
    }
    check(!transfer(io,CMD_UPDATE,0,0,0),"flush after recovery and cancellation");
    Delay(3);check(!GetMsg(port),"no duplicate or delayed replies remain");
finish:
    CloseDevice((APTR)io);CloseDevice((APTR)queued);CloseDevice((APTR)peer);
    DeleteIORequest((APTR)io);DeleteIORequest((APTR)queued);DeleteIORequest((APTR)peer);DeleteMsgPort(port);
    say(failures?"AMIGAROM_GUEST_TEST_FAIL":"AMIGAROM_GUEST_TEST_PASS");
    return failures?20:0;
}
