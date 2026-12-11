/* Original native SCSI target/LUN regression workload. MIT license. */
#include <exec/memory.h>
#include <exec/errors.h>
#include <devices/trackdisk.h>
#include <proto/exec.h>
#include <string.h>
static int failures;
static void say(const char *s) { while (*s) RawPutChar(*s++); RawPutChar('\n'); }
static void check(int okay, const char *name) { const char *p = okay ? "PASS " : "FAIL "; while (*p) RawPutChar(*p++); say(name); if (!okay) failures++; }
int main(void) {
    const UBYTE targets[] = {0,2,5,6}; ULONG i,j;
    struct MsgPort *port = CreateMsgPort();
    struct IOStdReq *io = (APTR)CreateIORequest(port,sizeof(*io));
    UBYTE *buffer = AllocMem(512,MEMF_PUBLIC), *original = AllocMem(512,MEMF_PUBLIC);
    say("AMIGAROM_GUEST_TEST_BEGIN");
    if (!io || !buffer || !original) { check(0,"test allocations"); return 20; }
    for (i=0;i<sizeof(targets);i++) {
        UBYTE target = targets[i];
        LONG error = OpenDevice("scsi_a3000.device",target,(APTR)io,0);
        RawPutChar('0'+target); say(" SCSI target test");
        check(error==0,"open native SCSI target"); if (error) continue;
        io->io_Command=CMD_READ; io->io_Offset=8*512; io->io_Length=512; io->io_Data=buffer;
        check(!DoIO((APTR)io) && !memcmp(buffer,"AMIGAROM_SCSI_",14) && buffer[14]=='0'+target,"target-specific media marker");
        io->io_Offset=9*512; io->io_Data=original;
        check(!DoIO((APTR)io),"read reserved scratch sector");
        for(j=0;j<512;j++) buffer[j]=(UBYTE)(j ^ target ^ 0x5a);
        io->io_Command=CMD_WRITE; io->io_Data=buffer;
        check(!DoIO((APTR)io) && io->io_Actual==512,"write target scratch sector");
        memset(buffer,0,512); io->io_Command=CMD_READ;
        error=DoIO((APTR)io);
        for(j=0;j<512;j++) if(buffer[j]!=(UBYTE)(j ^ target ^ 0x5a)) error=1;
        check(!error && io->io_Actual==512,"read-back target isolation");
        io->io_Command=CMD_WRITE; io->io_Data=original;
        check(!DoIO((APTR)io),"restore scratch sector");
        io->io_Command=CMD_READ; io->io_Length=511;
        check(DoIO((APTR)io)==IOERR_BADLENGTH,"reject unaligned SCSI read");
        CloseDevice((APTR)io);
    }
    check(OpenDevice("scsi_a3000.device",4,(APTR)io,0)!=0,"absent target does not alias target zero");
    check(OpenDevice("scsi_a3000.device",10,(APTR)io,0)!=0,"unsupported LUN one does not alias LUN zero");
    check(OpenDevice("scsi_a3000.device",70,(APTR)io,0)!=0,"unsupported LUN seven does not alias LUN zero");
    check(OpenDevice("scsi_a3000.device",7,(APTR)io,0)!=0,"initiator ID rejected");
    check(OpenDevice("scsi_a3000.device",80,(APTR)io,0)!=0,"out-of-range LUN rejected");
    say(failures ? "AMIGAROM_GUEST_TEST_FAIL" : "AMIGAROM_GUEST_TEST_PASS");
    FreeMem(buffer,512); FreeMem(original,512); DeleteIORequest((APTR)io); DeleteMsgPort(port);
    return failures?20:0;
}
