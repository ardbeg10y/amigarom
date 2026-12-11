/* Original native WD/NCR fault and flush tests. MIT license. */
#include <exec/memory.h>
#include <exec/errors.h>
#include <devices/trackdisk.h>
#include <devices/scsidisk.h>
#include <proto/exec.h>
#include <proto/dos.h>
#include <stdlib.h>
#include <string.h>
static int failures;
static struct IOStdReq *io,*peer;
static UBYTE data[1536];
static void say(const char *s) { while(*s) RawPutChar(*s++);RawPutChar('\n'); }
static void check(int ok,const char *s) { const char *p=ok?"PASS ":"FAIL ";while(*p)RawPutChar(*p++);say(s);if(!ok)failures++; }
static LONG transfer(struct IOStdReq *r,UWORD cmd,ULONG lba,ULONG bytes,void *buffer) {
    r->io_Command=cmd;r->io_Offset=lba*512;r->io_Length=bytes;r->io_Data=buffer;
    return DoIO((APTR)r);
}
static void pattern(unsigned seed,unsigned bytes) { unsigned i;for(i=0;i<bytes;i++)data[i]=(UBYTE)(i^seed); }
static int matches(unsigned seed,unsigned bytes) { unsigned i;for(i=0;i<bytes;i++)if(data[i]!=(UBYTE)(i^seed))return 0;return 1; }
static void healthy(const char *label) {
    memset(data,0xcc,512);
    check(!transfer(io,CMD_READ,16,512,data)&&io->io_Actual==512&&matches(0xa5,512),label);
}
int main(int argc,char **argv) {
    const char *device=argc>1?argv[1]:"scsi_a3000.device";
    ULONG unit=argc>2?atoi(argv[2]):0;
    int control=argc>3;
    struct MsgPort *port=CreateMsgPort();
    ULONG i;
    io=port?(APTR)CreateIORequest(port,sizeof(*io)):0;
    peer=port?(APTR)CreateIORequest(port,sizeof(*peer)):0;
    say("AMIGAROM_GUEST_TEST_BEGIN");
    check(io&&peer,"allocate recovery requests");
    if(!io||!peer)return 20;
    check(!OpenDevice(device,unit,(APTR)io,0),"open primary recovery unit");
    check(!OpenDevice(device,2,(APTR)peer,0),"open isolation peer");
    if(!io->io_Device||!peer->io_Device)return 20;
    pattern(0xa5,512);
    check(!transfer(io,CMD_WRITE,16,512,data)&&io->io_Actual==512,"acknowledge cached primary write");
    check(!transfer(peer,CMD_UPDATE,0,0,0),"peer flush completes independently");
    healthy("cached read sees acknowledged write");
    check(!transfer(io,CMD_UPDATE,0,0,0)&&!io->io_Actual,"flush primary cache synchronously");
    if(!control) {
        const ULONG transport_faults[]={32,36,37,38,39};
        const LONG transport_errors[]={HFERR_SelTimeout,HFERR_Phase,HFERR_Phase,HFERR_Phase,HFERR_SelTimeout};
        for(i=0;i<5;i++) {
            LONG error;
            say(i==0?"STORAGE_STAGE selection":i==1?"STORAGE_STAGE phase":i==2?"STORAGE_STAGE short":i==3?"STORAGE_STAGE reset":"STORAGE_STAGE timeout");
            memset(data,0xcc,512);
            error=transfer(io,CMD_READ,transport_faults[i],512,data);
            check(error==transport_errors[i]&&io->io_Actual==0,"transport fault returns correct error and zero completed bytes");
            {
                ULONG j;int okay=1;for(j=0;j<512;j++)if(data[j]!=0xcc)okay=0;
                check(okay,"failed sector never reaches caller buffer");
            }
            healthy("successful read after transport recovery");
        }
        check(!transfer(io,CMD_READ,32,512,data)&&io->io_Actual==512,"one-shot selection fault remains cleared");
        check(!transfer(io,CMD_READ,33,512,data)&&io->io_Actual==512,"retry unit attention after request sense");
        check(!transfer(io,CMD_READ,34,512,data)&&io->io_Actual==512,"retry becoming-ready sense");
        check(transfer(io,CMD_READ,42,512,data)==HFERR_BadStatus&&!io->io_Actual,"persistent unit attention exhausts bounded retries");
        healthy("successful read after unit-attention retry exhaustion");
        check(transfer(io,CMD_READ,43,512,data)==HFERR_BadStatus&&!io->io_Actual,"persistent becoming-ready exhausts bounded retries");
        healthy("successful read after not-ready retry exhaustion");
        check(transfer(io,CMD_READ,35,512,data)==HFERR_BadStatus&&io->io_Actual==0,"permanent medium error is reported");
        healthy("successful read after permanent sense error");
        pattern(0x69,512);
        check(!transfer(io,CMD_WRITE,40,512,data)&&io->io_Actual==512,"retry transient write without corrupting payload");
        check(!transfer(io,CMD_READ,40,512,data)&&matches(0x69,512),"request sense preserves complete write payload");
        for(i=0;i<2;i++) {
            ULONG j,lba=i?44:41;int okay=1;
            pattern(0x71,512);
            check(transfer(io,CMD_WRITE,lba,512,data)==(i?HFERR_SelTimeout:HFERR_Phase)&&!io->io_Actual,"uncertain transport write is not replayed");
            if(transfer(io,CMD_READ,lba,512,data))okay=0;
            for(j=0;j<512;j++)if(data[j])okay=0;
            check(okay,"failed transport write leaves media unchanged");
            healthy("successful read after failed transport write");
        }
        memset(data,0xcc,sizeof(data));
        check(transfer(io,CMD_READ,44,1536,data)!=0&&io->io_Actual==512,"partial read reports only completed prefix");
        {
            ULONG j;int okay=1;for(j=512;j<1536;j++)if(data[j]!=0xcc)okay=0;
            check(okay,"partial read leaves failed and later sectors untouched");
        }
        healthy("successful read after partial transfer failure");
        pattern(0x27,sizeof(data));
        check(transfer(io,CMD_WRITE,47,1536,data)!=0&&io->io_Actual==512,"partial write reports only completed prefix");
        check(!transfer(io,CMD_READ,47,512,data)&&matches(0x27,512),"partial write completed prefix remains readable");
        memset(data,0xcc,512);
        check(!transfer(io,CMD_READ,48,512,data),"failed write sector remains readable");
        {
            ULONG j;int okay=1;for(j=0;j<512;j++)if(data[j])okay=0;
            check(okay,"failed write does not alter backing sector");
        }
        check(!transfer(peer,CMD_READ,16,512,data),"peer remains accessible after primary faults");
        {
            ULONG j;int okay=1;for(j=0;j<512;j++)if(data[j])okay=0;
            check(okay,"faults and dirty data never alias peer");
        }
        pattern(0xc3,512);
        check(!transfer(io,CMD_WRITE,56,512,data),"write data before injected flush failure");
        check(transfer(io,CMD_UPDATE,0,0,0)==HFERR_BadStatus&&!io->io_Actual,"failed synchronize cache propagates to caller");
        check(!transfer(io,CMD_READ,56,512,data)&&matches(0xc3,512),"failed flush preserves acknowledged cached data");
        check(!transfer(io,CMD_UPDATE,0,0,0),"explicit retry flush succeeds after failure");
        check(!transfer(io,CMD_READ,56,512,data)&&matches(0xc3,512),"flushed data stays readable");
        memset(data,0,512);
        {
            int okay=1;
            for(i=17;i<63;i++) if(i!=48 && transfer(io,CMD_WRITE,i,512,data)) okay=0;
            check(okay,"restore all writable scratch sectors");
        }
        check(!transfer(io,CMD_UPDATE,0,0,0),"restore and flush reserved scratch sectors");
    }
    pattern(0xd7,512);
    check(!transfer(io,CMD_WRITE,63,512,data)&&io->io_Actual==512,"acknowledge final deliberately unflushed write");
    say(failures?"AMIGAROM_GUEST_TEST_FAIL":"AMIGAROM_GUEST_TEST_PASS");
    say("STORAGE_POWERCUT_READY");
    for(;;) Wait(0); /* host cuts power before process/DOS shutdown can flush */
}
