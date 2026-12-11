/* Original native A4000T SCSI tests. MIT license (workspace tooling). */
#include <exec/memory.h>
#include <exec/errors.h>
#include <devices/trackdisk.h>
#include <proto/exec.h>
#include <string.h>
static int failures;
static const UBYTE targets[]={0,2,5,6};
static const ULONG sectors[]={32768,49152,65536,81920};
static void say(const char *s) { while(*s) RawPutChar(*s++); RawPutChar('\n'); }
static void check(int ok,const char *s) { const char *p=ok?"PASS ":"FAIL ";while(*p) RawPutChar(*p++);say(s);if(!ok) failures++; }
int main(void) {
    struct MsgPort *port=CreateMsgPort();
    struct IOStdReq *io=port?(APTR)CreateIORequest(port,sizeof(*io)):0;
    UBYTE *buffer=AllocMem(1536,MEMF_PUBLIC),*saved=AllocMem(1536*4,MEMF_PUBLIC);
    ULONG i,j,phase;
    say("AMIGAROM_GUEST_TEST_BEGIN");
    check(io&&buffer&&saved,"allocate NCR test requests and buffers");
    if(!io||!buffer||!saved) return 20;
    for(i=0;i<4;i++) {
        struct DriveGeometry g={0};
        LONG error=OpenDevice("scsi_a4000t.device",targets[i],(APTR)io,0);
        RawPutChar('0'+targets[i]);say(" NCR target test");
        check(!error,"open native NCR target");if(error) continue;
        io->io_Command=TD_GETGEOMETRY;io->io_Length=sizeof(g);io->io_Data=&g;
        check(!DoIO((APTR)io)&&g.dg_TotalSectors==sectors[i],"target-specific NCR capacity");
        io->io_Command=CMD_READ;io->io_Offset=8*512;io->io_Length=512;io->io_Data=buffer;
        check(!DoIO((APTR)io)&&!memcmp(buffer,"AMIGAROM_NCR_",13)&&buffer[13]=='0'+targets[i],"target-specific NCR media marker");
        io->io_Offset=9*512;io->io_Length=1536;io->io_Data=saved+1536*i;
        check(!DoIO((APTR)io)&&io->io_Actual==1536,"save three-sector NCR scratch range");
        CloseDevice((APTR)io);
    }
    /* Write all targets before reading any: one backing disk cannot pass. */
    for(phase=0;phase<3;phase++) for(i=0;i<4;i++) {
        if(OpenDevice("scsi_a4000t.device",targets[i],(APTR)io,0)) { check(0,"reopen NCR target");continue; }
        io->io_Command=phase==1?CMD_READ:CMD_WRITE;
        io->io_Offset=9*512;io->io_Length=1536;io->io_Data=buffer;
        if(!phase) for(j=0;j<1536;j++) buffer[j]=(UBYTE)((j*17)^targets[i]^0xa5);
        if(phase==2) io->io_Data=saved+1536*i;
        {
            LONG error=DoIO((APTR)io);
            if(phase==1) for(j=0;j<1536;j++) if(buffer[j]!=(UBYTE)((j*17)^targets[i]^0xa5)) error=1;
            check(!error&&io->io_Actual==1536,phase==0?"write independent NCR target":phase==1?"three-sector cross-target read-back isolation":"restore NCR scratch range");
        }
        CloseDevice((APTR)io);
    }
    for(i=0;i<4;i++) {
        if(OpenDevice("scsi_a4000t.device",targets[i],(APTR)io,0)) { check(0,"reopen NCR boundary test");continue; }
        io->io_Command=CMD_READ;io->io_Offset=0;io->io_Length=511;io->io_Data=buffer;
        check(DoIO((APTR)io)==IOERR_BADLENGTH&&!io->io_Actual,"reject unaligned NCR length");
        io->io_Offset=1;io->io_Length=512;
        check(DoIO((APTR)io)==IOERR_BADLENGTH&&!io->io_Actual,"reject unaligned NCR offset");
        io->io_Offset=(sectors[i]-1)*512;io->io_Length=1024;
        check(DoIO((APTR)io)==IOERR_BADLENGTH&&!io->io_Actual,"reject NCR end-of-device overrun");
        io->io_Offset=sectors[i]*512;io->io_Length=512;
        check(DoIO((APTR)io)==IOERR_BADLENGTH&&!io->io_Actual,"reject NCR read past end");
        io->io_Offset=(sectors[i]-1)*512;
        check(!DoIO((APTR)io)&&io->io_Actual==512,"read final NCR sector");
        io->io_Offset=0;io->io_Length=0;
        check(!DoIO((APTR)io)&&!io->io_Actual,"zero-length NCR read");
        CloseDevice((APTR)io);
    }
    check(OpenDevice("scsi_a4000t.device",4,(APTR)io,0)!=0,"missing NCR target cannot alias target zero");
    check(OpenDevice("scsi_a4000t.device",7,(APTR)io,0)!=0,"NCR initiator ID rejected");
    check(OpenDevice("scsi_a4000t.device",10,(APTR)io,0)!=0,"unsupported NCR LUN rejected");
    check(OpenDevice("scsi_a4000t.device",8,(APTR)io,0)!=0,"out-of-range NCR unit rejected");
    say(failures?"AMIGAROM_GUEST_TEST_FAIL":"AMIGAROM_GUEST_TEST_PASS");
    FreeMem(buffer,1536);FreeMem(saved,6144);DeleteIORequest((APTR)io);DeleteMsgPort(port);
    return failures?20:0;
}
