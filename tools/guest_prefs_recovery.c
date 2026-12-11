/* Original SCSIPrefs interrupted-save tests. MIT license. */
#include <exec/errors.h>
#include <dos/dosextens.h>
#include <proto/exec.h>
#include <proto/dos.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "native_scsi_deadlines.h"
ULONG __stack=32768;
static const char *dev,*prefs="SYS:S/SCSI.prefs";
static struct IOStdReq *io,*peer;
static int failures;
static void say(const char *s) { while(*s)RawPutChar(*s++);RawPutChar('\n'); }
static void check(int okay,const char *s) { const char *p=okay?"PASS ":"FAIL ";while(*p)RawPutChar(*p++);say(s);if(!okay)failures++; }
static int put(const char *path,const char *s) { BPTR f=Open(path,MODE_NEWFILE);LONG n=strlen(s);int ok=f&&Write(f,(APTR)s,n)==n;if(f&&!Close(f))ok=0;return ok; }
static int exists(const char *path) { BPTR l=Lock(path,ACCESS_READ);if(l)UnLock(l);return l!=0; }
static int get(const char *path,char *s,ULONG size) { BPTR f=Open(path,MODE_OLDFILE);LONG n;if(!f)return 0;n=Read(f,s,size-1);Close(f);if(n<0)return 0;s[n]=0;return n; }
static int volume_flush(void) { struct MsgPort *p=DeviceProc("SYS:");return p&&DoPkt(p,ACTION_FLUSH,0,0,0,0,0)!=DOSFALSE; }
static LONG command(const char *tool,const char *verb,const char *path,const char *point) {
    char s[512];
    if(!strcmp(verb,"save")||!strcmp(verb,"crash-save"))snprintf(s,sizeof(s),"C:%s %s %s %s 0 %s",tool,verb,path,dev,point?point:"");
    else snprintf(s,sizeof(s),"C:%s %s %s %s",tool,verb,path,point?point:"");
    return SystemTagList(s,NULL);
}
static int set(struct IOStdReq *r,ULONG a,ULONG b,ULONG c) { struct NativeSCSIDeadlines v={1,a,b,c};r->io_Command=NSCMD_SETDEADLINES;r->io_Data=&v;r->io_Length=sizeof(v);return !DoIO((APTR)r); }
static int policy(struct IOStdReq *r,ULONG a,ULONG b,ULONG c) { struct NativeSCSIDeadlines v={1,0,0,0};r->io_Command=NSCMD_GETDEADLINES;r->io_Data=&v;r->io_Length=sizeof(v);return !DoIO((APTR)r)&&v.read_ms==a&&v.write_ms==b&&v.flush_ms==c; }
static int old(void) { return policy(io,3000,800,1000)&&policy(peer,6000,1100,1300); }
static int newer(void) { return policy(io,4000,900,1100)&&policy(peer,6000,1100,1300); }
static ULONG hash(const char *s) { ULONG v=2166136261UL;while(*s)v=(v^(UBYTE)*s++)*16777619UL;return v; }
static void snapshot(char *s,int version,int isnew) {
    char footer[64];sprintf(s,"AMIGAROM-SCSI %d\n%s 0 %d %d %d\n%s 2 6000 1100 1300\n",version,dev,isnew?4000:3000,isnew?900:800,isnew?1100:1000,dev);
    if(version==2) { sprintf(footer,"END 2 %08x\n",hash(s));strcat(s,footer); }
}
static void clean(void) { DeleteFile(prefs);DeleteFile("SYS:S/SCSI.prefs.tmp");DeleteFile("SYS:S/SCSI.prefs.bak");DeleteFile("SYS:S/SCSI.prefs.bad"); }
static int nostaging(void) { return !exists("SYS:S/SCSI.prefs.tmp")&&!exists("SYS:S/SCSI.prefs.bak"); }
static int samefile(const char *path,const char *expected) { char s[1024]={0};return exists(path)&&get(path,s,sizeof(s))>=0&&!strcmp(s,expected); }
static void edges(void) {
    char a[1024],b[1024],v1[1024],bad[1024];snapshot(a,2,0);snapshot(b,2,1);snapshot(v1,1,0);
    clean();put(prefs,v1);check(!command("SCSIPrefs","load",prefs,NULL)&&old(),"release reads legacy version 1");
    put("SYS:S/SCSI.prefs.tmp","incomplete");put("SYS:S/SCSI.prefs.bak",b);
    check(!command("SCSIPrefs","load",prefs,NULL)&&old()&&nostaging(),"valid main wins and clears stale candidates");
    clean();put("SYS:S/SCSI.prefs.bak",a);put("SYS:S/SCSI.prefs.tmp",b);
    check(!command("SCSIPrefs","load",prefs,NULL)&&old()&&samefile(prefs,a)&&nostaging(),"missing main rolls back backup before newer temporary snapshot");
    clean();put(prefs,"damaged main");put("SYS:S/SCSI.prefs.bak",a);
    check(!command("SCSIPrefs","load",prefs,NULL)&&old()&&samefile("SYS:S/SCSI.prefs.bad","damaged main"),"invalid main is quarantined before backup restoration");
    check(!command("SCSIPrefs","recover",prefs,NULL)&&old(),"explicit recovery is idempotent and does not change runtime policy");
    clean();put("SYS:S/SCSI.prefs.tmp",b);
    check(!command("SCSIPrefs","load",prefs,NULL)&&newer()&&samefile(prefs,b)&&nostaging(),"sealed temporary snapshot is last fallback");
    clean();put("SYS:S/SCSI.prefs.tmp",v1);
    check(command("SCSIPrefs","load",prefs,NULL)==20&&newer()&&samefile("SYS:S/SCSI.prefs.tmp",v1)&&!exists(prefs),"legacy temporary prefix is never promoted");
    clean();strcpy(bad,a);*strstr(bad,"END ")=0;put("SYS:S/SCSI.prefs.tmp",bad);
    check(command("SCSIPrefs","load",prefs,NULL)==20&&newer()&&samefile("SYS:S/SCSI.prefs.tmp",bad),"complete-looking records without footer are preserved and rejected");
    clean();strcpy(bad,a);strstr(bad,"3000")[0]='4';put(prefs,bad);
    check(command("SCSIPrefs","load",prefs,NULL)==20&&newer()&&samefile(prefs,bad),"checksum mismatch fails without policy or file changes");
    clean();strcpy(bad,a);strstr(bad,"END 2")[4]='1';put(prefs,bad);
    check(command("SCSIPrefs","load",prefs,NULL)==20&&newer(),"footer record count mismatch is rejected");
    clean();put(prefs,"damaged main");put("SYS:S/SCSI.prefs.bad","prior evidence");put("SYS:S/SCSI.prefs.bak",a);
    check(command("SCSIPrefs","load",prefs,NULL)==20&&newer()&&samefile(prefs,"damaged main")&&samefile("SYS:S/SCSI.prefs.bad","prior evidence")&&samefile("SYS:S/SCSI.prefs.bak",a),"quarantine collision fails closed and preserves every copy");
    clean();put("SYS:S/SCSI.prefs.bak",v1);
    check(!command("SCSIPrefs","load",prefs,NULL)&&old(),"legacy backup remains eligible for recovery");
    clean();put("SYS:S/SCSI.prefs.bak",a);put("SYS:S/SCSI.prefs.tmp",b);set(io,4000,900,1100);
    check(!command("SCSIPrefs","save",prefs,NULL)&&!command("SCSIPrefs","load",prefs,NULL)&&newer()&&samefile(prefs,b)&&nostaging(),"save automatically recovers then merges a new sealed snapshot");
    check(command("SCSIPrefs","crash-recover",prefs,"recover-start")==20,"release binary exposes no crash hook command");
    clean();put(prefs,"invalid");
    check(command("SCSIPrefs","save",prefs,NULL)==20&&samefile(prefs,"invalid")&&newer(),"save refuses malformed main with no valid fallback");
    clean();check(command("SCSIPrefs","load",prefs,NULL)==20&&newer(),"missing all copies fails without changing runtime policy");
}
int main(int argc,char **argv) {
    struct MsgPort *port=CreateMsgPort();char stage[16]={0},s[1024],wanted[1024],interrupted[1024]={0};const char *mode=argc>2?argv[2]:"edges",*point=argc>3?argv[3]:"before-temp",*expected=argc>4?argv[4]:"old";
    dev=argc>1?argv[1]:"scsi_a3000.device";
    say("AMIGAROM_GUEST_TEST_BEGIN");io=port?(APTR)CreateIORequest(port,sizeof(*io)):NULL;peer=port?(APTR)CreateIORequest(port,sizeof(*peer)):NULL;
    check(io&&peer,"allocate recovery requests");if(!io||!peer)return 20;
    check(!OpenDevice(dev,0,(APTR)io,0),"open primary recovery device");check(!OpenDevice(dev,2,(APTR)peer,0),"open independent peer");
    if(!io->io_Device||!peer->io_Device)return 20;
    check(policy(io,2000,2000,2000)&&policy(peer,2000,2000,2000),"fresh emulator starts with default deadlines");
    if(!strcmp(mode,"edges")) { edges();goto done; }
    if(!get("SYS:S/recovery-stage",stage,sizeof(stage))) {
        check(put("SYS:S/recovery-stage","recover\n")&&volume_flush(),"commit recovery boot stage before crash operation");
        if(!strcmp(mode,"save")) {
            check(!command("SCSIPrefs","load",prefs,NULL)&&old(),"seeded old snapshot restores both units");
            check(set(io,4000,900,1100)&&newer(),"prepare new primary with peer unchanged");
        }
        if(failures)goto done;
        command("SCSIPrefsTest",!strcmp(mode,"save")?"crash-save":"crash-recover",prefs,point);
        check(0,"crash checkpoint must block until host kills emulator");goto done;
    }
    check(!strcmp(stage,"recover\n"),"recovery stage survives abrupt emulator termination");
    get(prefs,interrupted,sizeof(interrupted));
    check(!command("SCSIPrefs","load",prefs,NULL),"production utility automatically recovers interrupted operation");
    check((!strcmp(expected,"either")?(old()||newer()):!strcmp(expected,"new")?newer():old()),"recovered primary matches allowed commit boundary and peer stays intact");
    snapshot(wanted,2,newer());check(get(prefs,s,sizeof(s))&&!strcmp(s,wanted),"recovered file is an exact complete two-record sealed snapshot");
    check(nostaging(),"recovery removes staging files after durable main selection");
    check(!strcmp(point,"recover-quarantine")?samefile("SYS:S/SCSI.prefs.bad","damaged main"):(!strcmp(point,"recover-copied")||!strcmp(point,"main-copied"))?(!exists("SYS:S/SCSI.prefs.bad")||samefile("SYS:S/SCSI.prefs.bad",interrupted)):!exists("SYS:S/SCSI.prefs.bad"),"quarantine preserves exact interrupted main when needed");
    check(!command("SCSIPrefs","recover",prefs,NULL)&&samefile(prefs,wanted),"repeated production recovery is idempotent");
    check(set(io,4000,900,1100)&&!command("SCSIPrefs","save",prefs,NULL),"a subsequent save succeeds after recovery");
    check(set(io,0,0,0)&&set(peer,0,0,0)&&!command("SCSIPrefs","load",prefs,NULL)&&newer(),"subsequent saved primary and peer both reload correctly");
    snapshot(wanted,2,1);check(samefile(prefs,wanted)&&nostaging()&&volume_flush(),"subsequent transaction leaves exact durable snapshot without staging files");
done:
    CloseDevice((APTR)io);CloseDevice((APTR)peer);DeleteIORequest((APTR)io);DeleteIORequest((APTR)peer);DeleteMsgPort(port);
    say(failures?"AMIGAROM_GUEST_TEST_FAIL":"AMIGAROM_GUEST_TEST_PASS");return failures?20:0;
}
