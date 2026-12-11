/* Original SCSIPrefs save/load/reboot tests. MIT license. */
#include <exec/errors.h>
#include <dos/dosextens.h>
#include <proto/exec.h>
#include <proto/dos.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "native_scsi_deadlines.h"
ULONG __stack=32768;
static struct IOStdReq *io,*peer;
static int failures;
static const char *device;static ULONG unit;
static const char *prefs="SYS:S/SCSI.prefs";
static void say(const char *s) { while(*s)RawPutChar(*s++);RawPutChar('\n'); }
static void check(int okay,const char *s) { const char *p=okay?"PASS ":"FAIL ";while(*p)RawPutChar(*p++);say(s);if(!okay)failures++; }
static int text(const char *path,const char *value) { BPTR f=Open(path,MODE_NEWFILE);LONG n=strlen(value);int okay=f&&Write(f,(APTR)value,n)==n;if(f&&!Close(f))okay=0;return okay; }
static int readtext(const char *path,char *data,ULONG size) { BPTR f=Open(path,MODE_OLDFILE);LONG n;if(!f)return 0;n=Read(f,data,size-1);Close(f);if(n<0)return 0;data[n]=0;return n; }
static LONG cli(const char *verb,const char *path,LONG target,ULONG a,ULONG b,ULONG c) {
    char command[512];
    if(!strcmp(verb,"load"))snprintf(command,sizeof(command),"C:SCSIPrefs load %s",path);
    else if(!strcmp(verb,"save"))snprintf(command,sizeof(command),"C:SCSIPrefs save %s %s %d",path,device,target);
    else if(!strcmp(verb,"set"))snprintf(command,sizeof(command),"C:SCSIPrefs set %s %d %u %u %u",device,target,a,b,c);
    else snprintf(command,sizeof(command),"C:SCSIPrefs show %s %d",device,target);
    return SystemTagList(command,NULL);
}
static int policy(struct IOStdReq *r,ULONG a,ULONG b,ULONG c) {
    struct NativeSCSIDeadlines cfg={1,0,0,0};r->io_Command=NSCMD_GETDEADLINES;r->io_Data=&cfg;r->io_Length=sizeof(cfg);
    return !DoIO((APTR)r)&&cfg.read_ms==a&&cfg.write_ms==b&&cfg.flush_ms==c;
}
static int unchanged(void) { return policy(io,3000,800,1000)&&policy(peer,6000,1100,1300); }
static int exists(const char *path) { BPTR lock=Lock(path,ACCESS_READ);if(lock)UnLock(lock);return lock!=0; }
static int flush(struct IOStdReq *r) { r->io_Command=CMD_UPDATE;r->io_Length=0;r->io_Data=NULL;return !DoIO((APTR)r); }
static int volume_flush(void) { struct MsgPort *handler=DeviceProc("SYS:");return handler&&DoPkt(handler,ACTION_FLUSH,0,0,0,0,0)!=DOSFALSE; }
int main(int argc,char **argv) {
    struct MsgPort *port=CreateMsgPort();char stage_text[8]={0},expected[256],original[512],after[512],bad[512],footer[64];int stage=0;ULONG hash=2166136261UL;const char *p;
    device=argc>1?argv[1]:"scsi_a3000.device";unit=argc>2?atoi(argv[2]):0;
    io=port?(APTR)CreateIORequest(port,sizeof(*io)):NULL;peer=port?(APTR)CreateIORequest(port,sizeof(*peer)):NULL;
    say("AMIGAROM_GUEST_TEST_BEGIN");
    check(io&&peer,"allocate persistence requests");if(!io||!peer)return 20;
    check(!OpenDevice(device,unit,(APTR)io,0),"open persistence primary");
    check(!OpenDevice(device,2,(APTR)peer,0),"open persistence peer");
    if(!io->io_Device||!peer->io_Device)return 20;
    readtext("SYS:S/persistence-stage",stage_text,sizeof(stage_text));stage=atoi(stage_text);
    check(stage>=0&&stage<=2,"persistent boot stage is valid");
    check(policy(io,2000,2000,2000)&&policy(peer,2000,2000,2000),"fresh driver defaults precede startup restoration");
    snprintf(expected,sizeof(expected),"AMIGAROM-SCSI 2\n%s %u 3000 800 1000\n%s 2 6000 1100 1300\n",device,unit,device);
    for(p=expected;*p;p++)hash=(hash^(UBYTE)*p)*16777619UL;
    snprintf(footer,sizeof(footer),"END 2 %08x\n",hash);strcat(expected,footer);
    if(!stage) {
        check(!cli("set",NULL,unit,4000,700,900)&&policy(io,4000,700,900),"utility changes primary runtime settings");
        check(!cli("set",NULL,2,6000,1100,1300)&&policy(peer,6000,1100,1300),"utility changes independent peer settings");
        check(!cli("save",prefs,unit,0,0,0),"save first unit to new versioned preference file");
        check(!cli("save",prefs,2,0,0,0),"save merges second unit without losing first");
        check(!cli("set",NULL,unit,3000,800,1000)&&!cli("save",prefs,unit,0,0,0),"replace saved unit entry without duplicating it");
        check(readtext(prefs,original,sizeof(original))&&!strcmp(original,expected),"saved text contains exact two-unit configuration");
        check(!exists("SYS:S/SCSI.prefs.tmp")&&!exists("SYS:S/SCSI.prefs.bak"),"successful replacement leaves no temporary recovery files");
        check(!cli("show",NULL,unit,0,0,0),"utility displays current settings");
        check(!cli("set",NULL,unit,0,0,0)&&!cli("set",NULL,2,0,0,0),"reset runtime policy before loading saved file");
        check(!cli("load",prefs,0,0,0,0)&&unchanged(),"load restores all saved units and verifies read-back");
        check(cli("load","SYS:S/missing.prefs",0,0,0,0)==20&&unchanged(),"missing preference file fails without changing runtime policy");
        check(text("SYS:S/bad.prefs","AMIGAROM-SCSI 9\n"),"create unsupported-version fixture");
        check(cli("load","SYS:S/bad.prefs",0,0,0,0)==20&&unchanged(),"reject unsupported file version without changes");
        snprintf(bad,sizeof(bad),"AMIGAROM-SCSI 1\n%s %u 1000 1000 1000\n%s %u 2000 2000 2000\n",device,unit,device,unit);
        text("SYS:S/bad.prefs",bad);
        check(cli("load","SYS:S/bad.prefs",0,0,0,0)==20&&unchanged(),"duplicate entries reject the whole file before application");
        snprintf(bad,sizeof(bad),"AMIGAROM-SCSI 1\n%s %u 1000 1000 1000\n%s 6 1000 1000 1000\n",device,unit,device);
        text("SYS:S/bad.prefs",bad);
        check(cli("load","SYS:S/bad.prefs",0,0,0,0)==20&&unchanged(),"unavailable later unit prevents earlier settings from changing");
        snprintf(bad,sizeof(bad),"AMIGAROM-SCSI 1\n%s %u 19 1000 1000\n",device,unit);text("SYS:S/bad.prefs",bad);
        check(cli("load","SYS:S/bad.prefs",0,0,0,0)==20&&unchanged(),"invalid saved deadline range changes no units");
        snprintf(bad,sizeof(bad),"AMIGAROM-SCSI 1\n%s %u 1000 1000 1000 trailing\n",device,unit);text("SYS:S/bad.prefs",bad);
        check(cli("load","SYS:S/bad.prefs",0,0,0,0)==20&&unchanged(),"trailing tokens are rejected");
        text("SYS:S/bad.prefs","AMIGAROM-SCSI 1\nunknown.device 0 2000 2000 2000\n");
        check(cli("load","SYS:S/bad.prefs",0,0,0,0)==20&&unchanged(),"unrecognized device names are rejected");
        text("SYS:S/bad.prefs","AMIGAROM-SCSI 1");
        check(cli("load","SYS:S/bad.prefs",0,0,0,0)==20&&unchanged(),"truncated preference file is rejected");
        check(cli("save","SYS:missing-directory/settings",unit,0,0,0)==20,"unwritable preference destination reports failure");
        text("SYS:S/SCSI.prefs.tmp","do not replace\n");
        check(!cli("save",prefs,unit,0,0,0)&&readtext(prefs,after,sizeof(after))&&!strcmp(after,original),"stale temporary file is recovered before saving identical valid preferences");
        DeleteFile("SYS:S/SCSI.prefs.tmp");
        check(cli("save","SYS:S/bad.prefs",unit,0,0,0)==20,"save refuses to overwrite malformed existing configuration");
        check(readtext(prefs,after,sizeof(after))&&!strcmp(after,original),"failed saves leave valid saved configuration intact");
        /* CRLF input is accepted; restore the canonical file afterwards. */
        snprintf(bad,sizeof(bad),"AMIGAROM-SCSI 1\r\n%s %u 3000 800 1000\r\n%s 2 6000 1100 1300\r\n",device,unit,device);
        text("SYS:S/bad.prefs",bad);
        check(!cli("load","SYS:S/bad.prefs",0,0,0,0)&&unchanged(),"CRLF preference file is accepted");
        DeleteFile("SYS:S/bad.prefs");
        check(text("SYS:S/persistence-stage","1\n")&&volume_flush()&&flush(io)&&flush(peer),"persist reboot stage and synchronize filesystem and native storage");
        if(failures)goto done;
        say("PERSIST_SEED_PASS");say("PERSIST_REBOOT_READY");Delay(50);ColdReboot();return 20;
    }
    check(readtext(prefs,original,sizeof(original))&&!strcmp(original,expected),"saved configuration survives boot boundary unchanged");
    check(!cli("load",prefs,0,0,0,0),"startup utility restores saved policy");
    check(unchanged(),"primary and peer policies match saved values after reboot");
    check(!exists("SYS:S/SCSI.prefs.tmp")&&!exists("SYS:S/SCSI.prefs.bak"),"reboot leaves no incomplete save transaction");
    check(!cli("show",NULL,unit,0,0,0),"display restored settings after reboot");
    if(stage==1) {
        check(text("SYS:S/persistence-stage","2\n")&&volume_flush()&&flush(io)&&flush(peer),"record successful guest reboot restoration");
        say("PERSIST_WARM_RESTORE_PASS");
    } else say("PERSIST_COLD_RESTORE_PASS");
done:
    CloseDevice((APTR)io);CloseDevice((APTR)peer);DeleteIORequest((APTR)io);DeleteIORequest((APTR)peer);DeleteMsgPort(port);
    say(failures?"AMIGAROM_GUEST_TEST_FAIL":"AMIGAROM_GUEST_TEST_PASS");return failures?20:0;
}
