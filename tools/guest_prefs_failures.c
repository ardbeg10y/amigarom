/* Original SCSIPrefs first-save and flush-error tests. MIT license. */
#include <exec/errors.h>
#include <dos/dosextens.h>
#include <proto/exec.h>
#include <proto/dos.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "native_scsi_deadlines.h"
ULONG __stack=32768;
static const char *dev,*path="SYS:S/SCSI.prefs";
static struct IOStdReq *io,*peer;
static int failures;
static void say(const char *s) { while(*s)RawPutChar(*s++);RawPutChar('\n'); }
static void check(int okay,const char *s) { const char *p=okay?"PASS ":"FAIL ";while(*p)RawPutChar(*p++);say(s);if(!okay)failures++; }
static int exists(const char *p) { BPTR lock=Lock(p,ACCESS_READ);if(lock)UnLock(lock);return lock!=0; }
static int put(const char *p,const char *s) { BPTR f=Open(p,MODE_NEWFILE);LONG n=strlen(s);int ok=f&&Write(f,(APTR)s,n)==n;if(f&&!Close(f))ok=0;return ok; }
static int get(const char *p,char *s,ULONG size) { BPTR f=Open(p,MODE_OLDFILE);LONG n;if(!f)return -1;n=Read(f,s,size-1);Close(f);if(n<0)return -1;s[n]=0;return n; }
static int samefile(const char *p,const char *expected) { char s[1024];return get(p,s,sizeof(s))>=0&&!strcmp(s,expected); }
static int volume_flush(void) { struct MsgPort *p=DeviceProc("SYS:");return p&&DoPkt(p,ACTION_FLUSH,0,0,0,0,0)!=DOSFALSE; }
static LONG cli(const char *tool,const char *verb,const char *point,const char *kind) {
    char s[512];
    if(!strcmp(verb,"save")||!strcmp(verb,"crash-save")||!strncmp(verb,"fault-",6))
        snprintf(s,sizeof(s),"C:%s %s %s %s 0 %s %s",tool,verb,path,dev,point?point:"",kind?kind:"");
    else snprintf(s,sizeof(s),"C:%s %s %s",tool,verb,path);
    if(kind&&strcmp(kind,"drive"))strcat(s," >SYS:S/utility-output");
    return SystemTagList(s,NULL);
}
static int set(struct IOStdReq *r,ULONG a,ULONG b,ULONG c) { struct NativeSCSIDeadlines v={1,a,b,c};r->io_Command=NSCMD_SETDEADLINES;r->io_Data=&v;r->io_Length=sizeof(v);return !DoIO((APTR)r); }
static int policy(struct IOStdReq *r,ULONG a,ULONG b,ULONG c) { struct NativeSCSIDeadlines v={1,0,0,0};r->io_Command=NSCMD_GETDEADLINES;r->io_Data=&v;r->io_Length=sizeof(v);return !DoIO((APTR)r)&&v.read_ms==a&&v.write_ms==b&&v.flush_ms==c; }
static int old(void) { return policy(io,3000,800,1000)&&policy(peer,6000,1100,1300); }
static int newer(void) { return policy(io,4000,900,1100)&&policy(peer,6000,1100,1300); }
static ULONG hash(const char *s) { ULONG h=2166136261UL;while(*s)h=(h^(UBYTE)*s++)*16777619UL;return h; }
static void snapshot(char *s,int isnew,int count) {
    char tail[128];sprintf(s,"AMIGAROM-SCSI 2\n%s 0 %d %d %d\n",dev,isnew?4000:3000,isnew?900:800,isnew?1100:1000);
    if(count==2) { sprintf(tail,"%s 2 6000 1100 1300\n",dev);strcat(s,tail); }
    sprintf(tail,"END %d %08x\n",count,hash(s));strcat(s,tail);
}
static int nostaging(void) { return !exists("SYS:S/SCSI.prefs.tmp")&&!exists("SYS:S/SCSI.prefs.bak"); }
static int transfer(UWORD command,UBYTE *data) { io->io_Command=command;io->io_Data=data;io->io_Length=command==CMD_UPDATE?0:512;io->io_Offset=command==CMD_UPDATE?0:56*512;return !DoIO((APTR)io); }
int main(int argc,char **argv) {
    struct MsgPort *port=CreateMsgPort();char stage[16]={0},before[1024]={0},temp[1024]={0},wanted[1024],saved[1024];UBYTE data[512];
    const char *mode=argc>2?argv[2]:"first",*point=argc>3?argv[3]:"before-temp",*kind=argc>4?argv[4]:"before";
    int rc,main_before,temp_before,stage_number=0;
    dev=argc>1?argv[1]:"scsi_a3000.device";
    say("AMIGAROM_GUEST_TEST_BEGIN");io=port?(APTR)CreateIORequest(port,sizeof(*io)):NULL;peer=port?(APTR)CreateIORequest(port,sizeof(*peer)):NULL;
    check(io&&peer,"allocate first-save and flush-error requests");if(!io||!peer)return 20;
    check(!OpenDevice(dev,0,(APTR)io,0),"open primary storage");check(!OpenDevice(dev,2,(APTR)peer,0),"open independent peer");
    if(!io->io_Device||!peer->io_Device)return 20;
    check(policy(io,2000,2000,2000)&&policy(peer,2000,2000,2000),"fresh process starts with default policy on both units");
    if(get("SYS:S/failure-stage",stage,sizeof(stage))>=0)stage_number=atoi(stage);
    if(stage_number==2) {
        snapshot(wanted,1,!strcmp(mode,"first")?1:2);
        check(!cli("SCSIPrefs","load",NULL,NULL),"fresh restart loads final production snapshot");
        check(policy(io,4000,900,1100)&&policy(peer,!strcmp(mode,"first")?2000:6000,!strcmp(mode,"first")?2000:1100,!strcmp(mode,"first")?2000:1300),"fresh restart restores primary and expected peer policy");
        check(samefile(path,wanted)&&nostaging(),"fresh restart preserves exact snapshot without staging files");goto done;
    }
    if(!strcmp(mode,"first")) {
        if(!stage_number) {
            check(!exists(path)&&nostaging(),"first save starts without any saved candidate");
            check(set(io,4000,900,1100)&&policy(peer,2000,2000,2000),"set first unit without touching peer");
            check(put("SYS:S/failure-stage","1\n")&&volume_flush(),"persist first-save recovery stage before crash");
            if(failures)goto done;
            cli("SCSIPrefsTest","crash-save",point,NULL);check(0,"checkpoint must block until SIGKILL");goto done;
        }
        main_before=get(path,before,sizeof(before));temp_before=get("SYS:S/SCSI.prefs.tmp",temp,sizeof(temp));
        rc=cli("SCSIPrefs","load",NULL,NULL);
        check(!strcmp(kind,"none")?rc==20:!strcmp(kind,"either")?(rc==0||rc==20):rc==0,"first-save recovery respects the available durable candidate");
        if(rc==0) {
            snapshot(wanted,1,1);
            check(samefile(path,wanted)&&policy(io,4000,900,1100),"successful first-save recovery promotes exactly one sealed record");
            check(nostaging(),"successful first-save recovery cleans staging copies");
        } else {
            check(policy(io,2000,2000,2000),"no complete first-save candidate leaves runtime policy unchanged");
            check((main_before<0?!exists(path):samefile(path,before))&&(temp_before<0?!exists("SYS:S/SCSI.prefs.tmp"):samefile("SYS:S/SCSI.prefs.tmp",temp)),"failed first-save recovery preserves incomplete evidence byte for byte");
            /* User inspection is modeled explicitly before retrying an unsealed first save. */
            DeleteFile(path);DeleteFile("SYS:S/SCSI.prefs.tmp");
        }
        check(policy(peer,2000,2000,2000),"first-save recovery never applies a peer record");
        check(set(io,4000,900,1100)&&!cli("SCSIPrefs","save",NULL,NULL),"production first save succeeds after recovery or inspected cleanup");
        check(set(io,0,0,0)&&!cli("SCSIPrefs","load",NULL,NULL)&&policy(io,4000,900,1100)&&policy(peer,2000,2000,2000),"production first-save retry reloads independently");
        snapshot(wanted,1,1);check(samefile(path,wanted)&&nostaging(),"first-save retry leaves exact one-record snapshot");
    } else {
        check(set(io,4000,900,1100)&&set(peer,6000,1100,1300)&&newer(),"configure both units before injected failure");
        snapshot(wanted,0,2);snapshot(saved,1,2);
        rc=cli("SCSIPrefsTest",!strcmp(mode,"save")?"fault-save":"fault-recover",point,kind);
        check(rc==20,"injected failed barrier returns utility failure");
        if(!strcmp(kind,"drive")) {
            memset(data,0,512);check(transfer(CMD_READ,data)&&!memcmp(data,(UBYTE[512]){[0 ... 511]=0xa7},512),"failed native cache commit preserves acknowledged trigger data");
        } else check(get("SYS:S/utility-output",temp,sizeof(temp))>=0&&strstr(temp,"volume flush failed at ")&&strstr(temp,point)&&put("SYS:S/fault-output",temp),"failure diagnostic names the failed volume barrier");
        check(newer(),"failed file operation changes no runtime policy");
        check(samefile(path,wanted)||samefile(path,saved)||samefile("SYS:S/SCSI.prefs.bak",wanted)||samefile("SYS:S/SCSI.prefs.tmp",saved),"a complete old or new snapshot survives the failed barrier");
        check(!cli("SCSIPrefs","recover",NULL,NULL)&&newer(),"production recovery retries failed barrier without applying policy");
        check(!cli("SCSIPrefs","load",NULL,NULL),"production load succeeds after failed-barrier recovery");
        check(!strcmp(mode,"save")&&(!strcmp(point,"save-main")||!strcmp(point,"save-cleanup"))?newer():old(),"recovery selects exact expected committed primary and peer values");
        check(nostaging(),"production recovery leaves no staging files");
        if(!strcmp(point,"recover-quarantine"))check(samefile("SYS:S/SCSI.prefs.bad","damaged main"),"failed quarantine flush preserves original damaged main");
        if(!strcmp(kind,"drive")) {
            memset(data,0,512);check(transfer(CMD_WRITE,data)&&transfer(CMD_UPDATE,data),"restore reserved drive-failure trigger sector and retry native flush");
            memset(data,0xcc,512);check(transfer(CMD_READ,data)&&!memcmp(data,(UBYTE[512]){0},512),"reserved drive-failure sector reads back restored bytes");
        }
        check(set(io,4000,900,1100)&&!cli("SCSIPrefs","save",NULL,NULL),"subsequent production save succeeds after failed barrier");
        check(set(io,0,0,0)&&set(peer,0,0,0)&&!cli("SCSIPrefs","load",NULL,NULL)&&newer(),"subsequent production snapshot reloads both units");
        snapshot(wanted,1,2);check(samefile(path,wanted)&&nostaging(),"subsequent production snapshot is exact and staging-free");
    }
    check(put("SYS:S/failure-stage","2\n")&&volume_flush(),"commit final state for a second emulator process");
done:
    CloseDevice((APTR)io);CloseDevice((APTR)peer);DeleteIORequest((APTR)io);DeleteIORequest((APTR)peer);DeleteMsgPort(port);
    say(failures?"AMIGAROM_GUEST_TEST_FAIL":"AMIGAROM_GUEST_TEST_PASS");return failures?20:0;
}
