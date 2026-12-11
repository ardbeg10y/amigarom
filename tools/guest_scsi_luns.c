/* Original positive multi-LUN SCSI tests. MIT license (workspace tooling). */
#include <exec/memory.h>
#include <exec/errors.h>
#include <devices/trackdisk.h>
#include <proto/exec.h>
#include <string.h>
static int failures;
static void say(const char *s) { while(*s) RawPutChar(*s++); RawPutChar('\n'); }
static void check(int okay,const char *s) { const char *p=okay?"PASS ":"FAIL "; while(*p) RawPutChar(*p++); say(s); if(!okay) failures++; }
static const UBYTE units[]={0,10,32,76};
static const ULONG sectors[]={32768,49152,65536,81920};
int main(void) {
    struct MsgPort *port=CreateMsgPort();
    struct IOStdReq *io=(APTR)CreateIORequest(port,sizeof(*io));
    UBYTE *buffer=AllocMem(512,MEMF_PUBLIC),*saved=AllocMem(512*4,MEMF_PUBLIC);
    ULONG i,j,phase;
    say("AMIGAROM_GUEST_TEST_BEGIN");
    if(!io||!buffer||!saved) { check(0,"test allocations"); return 20; }
    for(i=0;i<4;i++) {
        struct DriveGeometry g={0};
        LONG error=OpenDevice("scsi_a3000.device",units[i],(APTR)io,0);
        RawPutChar('0'+units[i]%10); RawPutChar(':'); RawPutChar('0'+units[i]/10); say(" target:LUN");
        check(!error,"open distinct SCSI logical unit"); if(error) continue;
        io->io_Command=TD_GETGEOMETRY; io->io_Length=sizeof(g); io->io_Data=&g;
        check(!DoIO((APTR)io)&&g.dg_TotalSectors==sectors[i],"logical-unit capacity matches independent image");
        io->io_Command=CMD_READ; io->io_Offset=8*512; io->io_Length=512; io->io_Data=buffer;
        check(!DoIO((APTR)io)&&!memcmp(buffer,"AMIGAROM_LUN_",13)&&buffer[13]=='0'+units[i]%10&&buffer[14]=='0'+units[i]/10,"target/LUN-specific media marker");
        io->io_Offset=9*512; io->io_Data=saved+i*512;
        check(!DoIO((APTR)io),"save reserved scratch sector");
        CloseDevice((APTR)io);
    }
    /* Write every LUN before reading any back: aliasing cannot pass by
     * simply returning the immediately preceding write on one disk. */
    for(phase=0;phase<3;phase++) for(i=0;i<4;i++) {
        if(OpenDevice("scsi_a3000.device",units[i],(APTR)io,0)) { check(0,"reopen logical unit"); continue; }
        io->io_Offset=9*512; io->io_Length=512; io->io_Data=buffer;
        io->io_Command=phase==1?CMD_READ:CMD_WRITE;
        if(phase==0) for(j=0;j<512;j++) buffer[j]=(UBYTE)(j ^ units[i] ^ 0xa5);
        if(phase==2) io->io_Data=saved+i*512;
        {
            LONG error=DoIO((APTR)io);
            if(phase==1) for(j=0;j<512;j++) if(buffer[j]!=(UBYTE)(j ^ units[i] ^ 0xa5)) error=1;
            check(!error&&io->io_Actual==512,phase==0?"write independent logical unit":phase==1?"cross-LUN read-back isolation":"restore original logical-unit sector");
        }
        CloseDevice((APTR)io);
    }
    check(OpenDevice("scsi_a3000.device",20,(APTR)io,0)!=0,"missing LUN does not alias populated LUN");
    check(OpenDevice("scsi_a3000.device",80,(APTR)io,0)!=0,"out-of-range LUN rejected");
    say(failures?"AMIGAROM_GUEST_TEST_FAIL":"AMIGAROM_GUEST_TEST_PASS");
    FreeMem(buffer,512); FreeMem(saved,2048); DeleteIORequest((APTR)io); DeleteMsgPort(port);
    return failures?20:0;
}
