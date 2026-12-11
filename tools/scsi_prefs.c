/* Original SCSIPrefs utility. MIT license. Uses the private APL 1.1 ABI header.
 * Startup example: C:SCSIPrefs load S:SCSI.prefs
 */
#include <exec/errors.h>
#include <dos/dos.h>
#include <dos/dosextens.h>
#include <proto/exec.h>
#include <proto/dos.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "native_scsi_deadlines.h"
#define PREFS_MAX 16
#define PREFS_BYTES 4096
ULONG __stack=32768;
struct Entry { char device[32];ULONG unit;struct NativeSCSIDeadlines cfg; };
#ifndef SCSIPREFS_OFFLINE
struct Handle { struct MsgPort *port;struct IOStdReq *io;struct NativeSCSIDeadlines before; };
#endif
static const char *failure_phase;
static const char *write_failure_phase;
static LONG write_error;
static int incomplete_destination;
#ifdef SCSIPREFS_TEST
static const char *crash_point;
static const char *fault_point,*fault_kind,*test_device;
static ULONG test_unit;
static int fault_used;
static void trace(const char *prefix,const char *point,LONG result) {
    char s[160],*p=s;sprintf(s,"%s %s %ld\n",prefix,point,(long)result);while(*p)RawPutChar(*p++);
}
static int arm_drive_failure(void) {
    struct MsgPort *port=CreateMsgPort();struct IOStdReq *io=port?(APTR)CreateIORequest(port,sizeof(*io)):NULL;
    UBYTE data[512];int okay=0;memset(data,0xa7,sizeof(data));
    if(io&&!OpenDevice(test_device,test_unit,(APTR)io,0)) {
        io->io_Command=CMD_WRITE;io->io_Data=data;io->io_Length=512;io->io_Offset=56*512;
        okay=!DoIO((APTR)io)&&io->io_Actual==512;CloseDevice((APTR)io);
    }
    if(io)DeleteIORequest((APTR)io);if(port)DeleteMsgPort(port);return okay;
}
static void checkpoint(const char *point) {
    if(crash_point&&!strcmp(crash_point,point)) {
        const char *p="PREFS_CRASH_READY ";while(*p)RawPutChar(*p++);
        p=point;while(*p)RawPutChar(*p++);RawPutChar('\n');
        for(;;)Wait(0);
    }
}
#else
#define checkpoint(point) ((void)0)
#endif
static ULONG checksum(const char *data,ULONG length) {
    ULONG hash=2166136261UL,i;for(i=0;i<length;i++)hash=(hash^(UBYTE)data[i])*16777619UL;return hash;
}
#ifndef SCSIPREFS_OFFLINE
static int decimal(const char *s,ULONG max,ULONG *value) {
    ULONG n=0;if(!*s)return 0;
    while(*s) { unsigned d=*s++-'0';if(d>9||n>(max-d)/10||d>max)return 0;n=n*10+d; }
    *value=n;return 1;
}
#endif
static int valid(const struct Entry *e) {
    ULONG values[3]={e->cfg.read_ms,e->cfg.write_ms,e->cfg.flush_ms},i;
    if(strcmp(e->device,"scsi_a3000.device")&&strcmp(e->device,"scsi_a4000t.device"))return 0;
    if(e->unit>76||e->unit%10>6||e->unit/10>7)return 0;
    if(!strcmp(e->device,"scsi_a4000t.device")&&e->unit>6)return 0;
    if(e->cfg.version!=1)return 0;
    for(i=0;i<3;i++)if(values[i]&&(values[i]<NS_DEADLINE_MIN||values[i]>NS_DEADLINE_MAX))return 0;
    return 1;
}
#ifndef SCSIPREFS_OFFLINE
static int same(const struct NativeSCSIDeadlines *a,const struct NativeSCSIDeadlines *b) {
    return a->version==b->version&&a->read_ms==b->read_ms&&a->write_ms==b->write_ms&&a->flush_ms==b->flush_ms;
}
static LONG control(struct Handle *h,UWORD cmd,struct NativeSCSIDeadlines *cfg) {
    h->io->io_Command=cmd;h->io->io_Data=cfg;h->io->io_Length=sizeof(*cfg);h->io->io_Offset=0;
    return DoIO((APTR)h->io);
}
static int open_entry(struct Handle *h,const struct Entry *e) {
    memset(h,0,sizeof(*h));h->port=CreateMsgPort();
    if(h->port)h->io=(APTR)CreateIORequest(h->port,sizeof(*h->io));
    if(!h->io||OpenDevice(e->device,e->unit,(APTR)h->io,0))return 0;
    h->before.version=1;
    return !control(h,NSCMD_GETDEADLINES,&h->before);
}
static void close_entry(struct Handle *h) {
    if(h->io) { if(h->io->io_Device)CloseDevice((APTR)h->io);DeleteIORequest((APTR)h->io); }
    if(h->port)DeleteMsgPort(h->port);
}
#endif
static int exists(const char *path) { BPTR lock=Lock(path,ACCESS_READ);if(lock)UnLock(lock);return lock!=0; }
static int flush_volume(const char *path,const char *phase) {
    struct MsgPort *handler=DeviceProc((CONST_STRPTR)path);
    int okay;
#ifdef SCSIPREFS_TEST
    int inject=fault_point&&!fault_used&&!strcmp(fault_point,phase);
    if(inject) {
        fault_used=1;trace("PREFS_FAULT",phase,!strcmp(fault_kind,"drive")?3:!strcmp(fault_kind,"after")?2:1);
        if(!strcmp(fault_kind,"before")) { failure_phase=phase;return 0; }
        if(!strcmp(fault_kind,"drive")&&!arm_drive_failure()) { trace("PREFS_ARM_FAILED",phase,0);failure_phase=phase;return 0; }
    }
#endif
    okay=handler&&DoPkt(handler,ACTION_FLUSH,0,0,0,0,0)!=DOSFALSE;
#ifdef SCSIPREFS_TEST
    if(inject) {
        trace("PREFS_REAL_FLUSH",phase,okay?0:IoErr());
        if(!strcmp(fault_kind,"after"))okay=0;
    }
#endif
    if(!okay)failure_phase=phase;
    return okay;
}

static LONG write_snapshot_bytes(BPTR file, const char *data, LONG length, const char *phase)
{
    SetIoErr(0);
#ifdef SCSIPREFS_TEST
    if (!fault_used && fault_point && !strcmp(fault_kind, "short") && !strcmp(fault_point, phase)) {
        LONG partial = length - 1;
        if (length > 16 && !memcmp(data, "AMIGAROM-SCSI 1\n", 16)) {
            /* Leave a syntactically valid legacy prefix with one record. */
            const char *end = memchr(data + 16, '\n', length - 16);
            if (end && end + 1 < data + length) partial = end + 1 - data;
        }
        fault_used = 1;
        LONG written = Write(file, (APTR)data, partial);
        trace("PREFS_SHORT_WRITE", phase, written);
        return written;
    }
#endif
    return Write(file, (APTR)data, length);
}

static int write_failed(const char *phase, LONG error)
{
    write_failure_phase = phase;
    write_error = error;
    return 0;
}

/* Called only after we opened a fresh destination and own its contents. */
static int finish_snapshot(BPTR file, const char *target, const char *phase, int complete)
{
    LONG error = complete ? 0 : IoErr();
    if (complete && !Flush(file)) { complete = 0; error = IoErr(); }
    if (!Close(file) && complete) { complete = 0; error = IoErr(); }
    if (complete) return 1;
    incomplete_destination = !DeleteFile(target);
    return write_failed(phase, error);
}

#ifdef SCSIPREFS_OFFLINE
static int prefs_space(unsigned char ch)
{
    return ch == ' ' || (ch >= '\t' && ch <= '\r');
}

static const char *skip_space(const char *cursor)
{
    while (prefs_space(*cursor)) cursor++;
    return cursor;
}

static int scan_unsigned(const char **cursor, unsigned base, ULONG limit, int footer, ULONG *value)
{
    const char *start = skip_space(*cursor);
    int negative = 0;
    ULONG number = 0;
    ULONG cutoff = limit / base;
    ULONG remainder = limit % base;
    if (footer && (*start == '+' || *start == '-')) negative = *start++ == '-';
    if (base == 16 && start[0] == '0' && (start[1] == 'x' || start[1] == 'X')) start += 2;
    const char *end = start;
    while (*end && !prefs_space(*end)) {
        unsigned char ch = *end;
        unsigned digit;
        if (ch >= '0' && ch <= '9') {
            digit = ch - '0';
        } else {
            ch |= 0x20;
            if (ch < 'a' || ch > 'f') return 0;
            digit = ch - 'a' + 10;
        }
        if (digit >= base || number > cutoff || (number == cutoff && digit > remainder)) return 0;
        number = number * base + digit;
        end++;
    }
    if (end == start || (!footer && end - start > 15)) return 0;
    *cursor = end;
    *value = negative ? 0U - number : number;
    return 1;
}

static int parse_record(const char *line, struct Entry *entry)
{
    const char *start = skip_space(line);
    const char *cursor = start;
    while (*cursor && !prefs_space(*cursor)) cursor++;
    size_t length = cursor - start;
    if (!length || length >= sizeof(entry->device)) return 0;
    memset(entry, 0, sizeof(*entry));
    memcpy(entry->device, start, length);
    entry->cfg.version = 1;
    return scan_unsigned(&cursor, 10, 76, 0, &entry->unit) &&
           scan_unsigned(&cursor, 10, NS_DEADLINE_MAX, 0, &entry->cfg.read_ms) &&
           scan_unsigned(&cursor, 10, NS_DEADLINE_MAX, 0, &entry->cfg.write_ms) &&
           scan_unsigned(&cursor, 10, NS_DEADLINE_MAX, 0, &entry->cfg.flush_ms) &&
           !*skip_space(cursor) && valid(entry);
}
#endif

static int read_prefs_ex(const char *path,struct Entry *entries,ULONG *count,int missing_ok,int *sealed) {
    char text[PREFS_BYTES+1],*line,*next;LONG total=0,n;ULONG used=0,declared=0;int version=1;
    BPTR file=Open(path,MODE_OLDFILE);*count=0;
    if(sealed)*sealed=0;
    if(!file)return missing_ok&&IoErr()==ERROR_OBJECT_NOT_FOUND;
    while(total<PREFS_BYTES&&(n=Read(file,text+total,PREFS_BYTES-total))>0)total+=n;
    if(n<0||total==PREFS_BYTES) { Close(file);return 0; }
    if(!Close(file))return 0;
    text[total]=0;if((LONG)strlen(text)!=total)return 0;
    if(!strncmp(text,"AMIGAROM-SCSI 2\n",16)) {
#ifdef SCSIPREFS_OFFLINE
        /* The footer must be the last line. Locate it from the end and scan
         * the two fields once, without bringing in the stdc scanf engine. */
        char *found = text + total - 1;
        const char *cursor;
        ULONG records, hash;
        if (*found != '\n') return 0;
        while (found > text && found[-1] != '\n') found--;
        if (strncmp(found, "END ", 4)) return 0;
        cursor = found + 4;
        if (!scan_unsigned(&cursor, 10, 0xffffffffU, 1, &records) ||
            !scan_unsigned(&cursor, 16, 0xffffffffU, 1, &hash) || *skip_space(cursor)) return 0;
#else
        char *footer=text,*found=NULL,extra;unsigned records,hash;
        while((footer=strstr(footer,"\nEND "))) { found=footer+1;footer++; }
        if(!found||sscanf(found,"END %u %x %c",&records,&hash,&extra)!=2)return 0;
        /* Exactly one final newline, no trailing material, complete snapshot. */
        footer=strchr(found,'\n');if(!footer||footer[1]||footer!=text+total-1)return 0;
#endif
        if(checksum(text,found-text)!=hash)return 0;
        declared=records;*found=0;version=2;
    }
    line=text;next=strchr(line,'\n');if(!next)return 0;*next++=0;
    if(*line&&line[strlen(line)-1]=='\r')line[strlen(line)-1]=0;
    if(strcmp(line,version==2?"AMIGAROM-SCSI 2":"AMIGAROM-SCSI 1"))return 0;
    while(*next) {
#ifdef SCSIPREFS_OFFLINE
        struct Entry e;ULONG i;
#else
        char device[32],unit[16],r[16],w[16],f[16],extra;struct Entry e;ULONG i;
#endif
        line=next;next=strchr(line,'\n');if(!next)return 0;*next++=0;
        if(*line&&line[strlen(line)-1]=='\r')line[strlen(line)-1]=0;
        if(!*line)continue;
#ifdef SCSIPREFS_OFFLINE
        if(used>=PREFS_MAX||!parse_record(line,&e))return 0;
#else
        if(used>=PREFS_MAX||sscanf(line,"%31s %15s %15s %15s %15s %c",device,unit,r,w,f,&extra)!=5)return 0;
        memset(&e,0,sizeof(e));strcpy(e.device,device);e.cfg.version=1;
        if(!decimal(unit,76,&e.unit)||!decimal(r,120000,&e.cfg.read_ms)||!decimal(w,120000,&e.cfg.write_ms)||!decimal(f,120000,&e.cfg.flush_ms)||!valid(&e))return 0;
#endif
        for(i=0;i<used;i++)if(entries[i].unit==e.unit&&!strcmp(entries[i].device,e.device))return 0;
        entries[used++]=e;
    }
    if(!used||(version==2&&used!=declared))return 0;
    if(sealed)*sealed=version==2;
    *count=used;return 1;
}
static int read_prefs(const char *path,struct Entry *entries,ULONG *count,int missing_ok) {
    return read_prefs_ex(path,entries,count,missing_ok,NULL);
}
/* OFS Rename is not crash-atomic. Keep the source until its copy is durable. */
static int copy_prefs(const char *source,const char *target,const char *phase) {
    char data[PREFS_BYTES];LONG n,total=0;BPTR from,to;int okay=1;
    from=Open(source,MODE_OLDFILE);if(!from)return 0;
    while(total<PREFS_BYTES&&(n=Read(from,data+total,PREFS_BYTES-total))>0)total+=n;
    if(n<0||total==PREFS_BYTES)okay=0;
    if(!Close(from))okay=0;
    if(!okay||!total)return 0;
    to=Open(target,MODE_NEWFILE);if(!to)return write_failed(phase, IoErr());
    checkpoint("copy-opened");
    return finish_snapshot(to, target, phase, write_snapshot_bytes(to, data, total, phase) == total);
}
static int recover_prefs(const char *path) {
    char temp[256],backup[256],bad[256];struct Entry records[PREFS_MAX];ULONG count;int sealed=0;
    int main_ok;
#ifdef SCSIPREFS_OFFLINE
    int removed = 0;
#else
    int backup_ok,temp_ok;
#endif
    if(strlen(path)>220)return 0;
    snprintf(temp,sizeof(temp),"%s.tmp",path);snprintf(backup,sizeof(backup),"%s.bak",path);snprintf(bad,sizeof(bad),"%s.bad",path);
    checkpoint("recover-start");
    main_ok=read_prefs(path,records,&count,0);
#ifndef SCSIPREFS_OFFLINE
    backup_ok=read_prefs(backup,records,&count,0);
    temp_ok=read_prefs_ex(temp,records,&count,0,&sealed)&&sealed;
#endif
    if(!main_ok) {
#ifdef SCSIPREFS_OFFLINE
        const char *candidate = NULL;
        if (read_prefs(backup, records, &count, 0)) candidate = backup;
        else if (read_prefs_ex(temp, records, &count, 0, &sealed) && sealed) candidate = temp;
#else
        const char *candidate=backup_ok?backup:temp_ok?temp:NULL;
#endif
        if(!candidate)return 0; /* Keep all evidence if no trustworthy copy exists. */
        /* A failed native commit leaves OFS writefailed set. Retry the barrier
         * before any rename/create; reads alone cannot clear that state. */
        if(!flush_volume(path,"recover-source"))return 0;
        if(exists(path)) {
            if(exists(bad)||!Rename(path,bad)||!flush_volume(path,"recover-quarantine"))return 0;
            checkpoint("recover-quarantine");
        }
        if(!copy_prefs(candidate,path,"recover-copy"))return 0;
        checkpoint("recover-copied");
#ifdef SCSIPREFS_OFFLINE
        if(!read_prefs(path,records,&count,0))return 0;
#endif
        if(!flush_volume(path,"recover-restored"))return 0;
        checkpoint("recover-restored");
    }
    /* Commit the selected main copy before destroying any fallback. */
#ifdef SCSIPREFS_OFFLINE
    if (main_ok && !flush_volume(path, "recover-main")) return 0;
    if (exists(temp)) {
        if (!DeleteFile(temp)) return 0;
        removed = 1;
    }
    checkpoint("recover-temp-removed");
    if (exists(backup)) {
        if (!DeleteFile(backup)) return 0;
        removed = 1;
    }
    checkpoint("recover-backup-removed");
    return !removed || flush_volume(path, "recover-cleanup");
#else
    if(!read_prefs(path,records,&count,0)||!flush_volume(path,"recover-main"))return 0;
    if(exists(temp)&&!DeleteFile(temp))return 0;
    checkpoint("recover-temp-removed");
    if(exists(backup)&&!DeleteFile(backup))return 0;
    checkpoint("recover-backup-removed");
    return flush_volume(path,"recover-cleanup");
#endif
}
#ifndef SCSIPREFS_OFFLINE
static int write_prefs(const char *path,const struct Entry *entries,ULONG count) {
    char temp[256],backup[256],text[PREFS_BYTES],line[128];ULONG i,used=16;BPTR file;int had_old,okay=1;
    if(strlen(path)>220||!count)return 0;
    snprintf(temp,sizeof(temp),"%s.tmp",path);snprintf(backup,sizeof(backup),"%s.bak",path);
    if(exists(temp)||exists(backup))return 0;
    memcpy(text,"AMIGAROM-SCSI 2\n",16);
    for(i=0;i<count;i++) {
        LONG size=snprintf(line,sizeof(line),"%s %u %u %u %u\n",entries[i].device,entries[i].unit,entries[i].cfg.read_ms,entries[i].cfg.write_ms,entries[i].cfg.flush_ms);
        if(size<=0||size>=(LONG)sizeof(line)||used+size+40>=sizeof(text))return 0;
        memcpy(text+used,line,size);used+=size;
    }
    i=snprintf(line,sizeof(line),"END %u %08x\n",count,checksum(text,used));memcpy(text+used,line,i);used+=i;
    checkpoint("before-temp");
    file=Open(temp,MODE_NEWFILE);if(!file)return write_failed("temp-open", IoErr());
    if(write_snapshot_bytes(file,text,16,"temp-header")!=16)okay=0;
    checkpoint("partial-temp");
    if(!okay) return finish_snapshot(file,temp,"temp-header",0);
    okay=write_snapshot_bytes(file,text+16,used-16,"temp-body")== (LONG)(used-16);
    if(!finish_snapshot(file,temp,"temp-body",okay))return 0;
    checkpoint("temp-closed");
    if(!flush_volume(path,"save-temp"))return 0;
    checkpoint("temp-flushed");
    had_old=exists(path);
    if(had_old&&!copy_prefs(path,backup,"backup-copy"))return 0;
    checkpoint("backup-copied");
    if(!flush_volume(path,"save-backup"))return 0;
    checkpoint("backup-flushed");
    if(had_old&&!DeleteFile(path))return 0;
    checkpoint("main-removed");
    /* Rename can strand an OFS directory entry across a crash. Keep both sources. */
    if(!copy_prefs(temp,path,"main-copy"))return 0;
    checkpoint("main-copied");
    if(!flush_volume(path,"save-main"))return 0;
    checkpoint("main-flushed");
    if(had_old&&!DeleteFile(backup))return 0;
    if(exists(temp)&&!DeleteFile(temp))return 0;
    checkpoint("backup-removed");
    if(!flush_volume(path,"save-cleanup"))return 0;
    checkpoint("done");
    return 1;
}
static int load_prefs(const char *path) {
    struct Entry entries[PREFS_MAX];struct Handle handles[PREFS_MAX];ULONG count=0,i,opened=0,applied=0;int okay=0;
    memset(handles,0,sizeof(handles));
    if(!recover_prefs(path)||!read_prefs(path,entries,&count,0))return 0;
    /* Parse/validate/open/query everything before changing any unit. */
    for(i=0;i<count;i++) { opened=i+1;if(!open_entry(&handles[i],&entries[i]))goto done; }
    for(i=0;i<count;i++) {
        struct NativeSCSIDeadlines current={1,0,0,0},wanted=entries[i].cfg;
        if(!wanted.read_ms)wanted.read_ms=2000;
        if(!wanted.write_ms)wanted.write_ms=2000;
        if(!wanted.flush_ms)wanted.flush_ms=2000;
        applied=i+1;
        if(control(&handles[i],NSCMD_SETDEADLINES,&entries[i].cfg)||control(&handles[i],NSCMD_GETDEADLINES,&current)||!same(&wanted,&current))goto rollback;
    }
    okay=1;goto done;
rollback:
    for(i=0;i<applied;i++)if(control(&handles[i],NSCMD_SETDEADLINES,&handles[i].before))PutStr("SCSIPrefs: rollback failed; inspect device settings\n");
done:
    for(i=0;i<opened;i++)close_entry(&handles[i]);
    return okay;
}
int main(int argc,char **argv) {
    struct Entry e,entries[PREFS_MAX];struct Handle handle;ULONG count=0,i;int okay=0;
    memset(&e,0,sizeof(e));e.cfg.version=1;
#ifdef SCSIPREFS_TEST
    if(argc==7&&(!strcmp(argv[1],"fault-save")||!strcmp(argv[1],"fault-recover"))) {
        fault_point=argv[5];fault_kind=argv[6];test_device=argv[3];test_unit=atoi(argv[4]);
        if(strcmp(fault_kind,"before")&&strcmp(fault_kind,"after")&&strcmp(fault_kind,"drive")&&strcmp(fault_kind,"short"))goto finish;
        if(!strcmp(argv[1],"fault-save")) { argv[1]="save";argc=5; }
        else { argv[1]="recover";argc=3; }
    }
    if(argc==6&&!strcmp(argv[1],"crash-save")) { crash_point=argv[5];argv[1]="save";argc=5; }
    if(argc==4&&!strcmp(argv[1],"crash-recover")) { crash_point=argv[3];argv[1]="recover";argc=3; }
#endif
    if(argc==3&&!strcmp(argv[1],"recover")) { okay=recover_prefs(argv[2]);goto finish; }
    if(argc==3&&!strcmp(argv[1],"load")) {
        okay=load_prefs(argv[2]);goto finish;
    }
    if((argc==4&&!strcmp(argv[1],"show"))||(argc==7&&!strcmp(argv[1],"set"))||(argc==5&&!strcmp(argv[1],"save"))) {
        int save=!strcmp(argv[1],"save");ULONG offset=save?1:0;
        if(strlen(argv[2+offset])>=sizeof(e.device)||!decimal(argv[3+offset],76,&e.unit))goto finish;
        strcpy(e.device,argv[2+offset]);
        if(argc==7&&(!decimal(argv[4],120000,&e.cfg.read_ms)||!decimal(argv[5],120000,&e.cfg.write_ms)||!decimal(argv[6],120000,&e.cfg.flush_ms)))goto finish;
        if(!valid(&e))goto finish;
        if(!open_entry(&handle,&e)) { close_entry(&handle);goto finish; }
        if(!strcmp(argv[1],"show")) {
            Printf("%s %lu read=%lu write=%lu flush=%lu ms\n",e.device,e.unit,handle.before.read_ms,handle.before.write_ms,handle.before.flush_ms);okay=1;
        } else if(!strcmp(argv[1],"set"))okay=!control(&handle,NSCMD_SETDEADLINES,&e.cfg);
        else {
            char temp[256],backup[256];
            if(strlen(argv[2])>220) { close_entry(&handle);goto finish; }
            snprintf(temp,sizeof(temp),"%s.tmp",argv[2]);snprintf(backup,sizeof(backup),"%s.bak",argv[2]);
            if((exists(temp)||exists(backup))&&!recover_prefs(argv[2])) { close_entry(&handle);goto finish; }
            if(!read_prefs(argv[2],entries,&count,1)) { close_entry(&handle);goto finish; }
            e.cfg=handle.before;
            for(i=0;i<count;i++)if(entries[i].unit==e.unit&&!strcmp(entries[i].device,e.device))break;
            if(i<PREFS_MAX) { entries[i]=e;if(i==count)count++;okay=write_prefs(argv[2],entries,count); }
        }
        close_entry(&handle);goto finish;
    }
    PutStr("SCSIPrefs show DEVICE UNIT\nSCSIPrefs set DEVICE UNIT READ_MS WRITE_MS FLUSH_MS\nSCSIPrefs save FILE DEVICE UNIT\nSCSIPrefs load FILE\nSCSIPrefs recover FILE\n");
finish:
    if(!okay && write_failure_phase) {
        Printf("SCSIPrefs: snapshot write failed at %s (DOS error %ld)\n", write_failure_phase, write_error);
        if(incomplete_destination) PutStr("SCSIPrefs: incomplete destination needs inspection before retry\n");
    } else if(!okay&&failure_phase) {
        Printf("SCSIPrefs: volume flush failed at %s; inspect/recover saved copies before retrying\n",failure_phase);
    } else if(!okay) PutStr("SCSIPrefs: failed; configuration file or device unavailable/invalid\n");
    return okay?0:20;
}
#else
/* PPC64 can repair the classic snapshot format using native DOS. Runtime
 * deadline controls belong to the classic WD/NCR device ABI. */
#if !defined(__AROS__) || !defined(__powerpc64__) || !defined(__BIG_ENDIAN__)
#error SCSIPREFS_OFFLINE needs big-endian PPC64 AROS
#endif
_Static_assert(sizeof(BPTR) == 8 && sizeof(APTR) == 8 && sizeof(ULONG) == 4, "unexpected PPC64 AROS ABI");

int main(int argc, char **argv)
{
    struct Entry records[PREFS_MAX];
    ULONG count;
    int okay;
#ifdef SCSIPREFS_TEST
    if (argc == 4 && !strcmp(argv[1], "crash-recover")) {
        crash_point = argv[3];
        argv[1] = "recover";
        argc = 3;
    }
#endif
    if (argc != 3) {
        PutStr("Usage: SCSIPrefs check|recover FILE\n");
        return 20;
    }
    if (!strcmp(argv[1], "check")) {
        okay = read_prefs(argv[2], records, &count, 0);
    } else if (!strcmp(argv[1], "recover")) {
        okay = recover_prefs(argv[2]);
#ifdef SCSIPREFS_TEST
    } else if (!strcmp(argv[1], "short-recover")) {
        fault_point = "recover-copy";
        fault_kind = "short";
        okay = recover_prefs(argv[2]);
#endif
    } else {
        PutStr("SCSIPrefs: this build supports file checks and recovery. Live WD/NCR controls require classic Amiga drivers.\n");
        return 20;
    }
    if (okay) return 0;
    char message[160];
    if (write_failure_phase) {
        snprintf(message, sizeof(message), "SCSIPrefs: snapshot write failed at %s (DOS error %d)\n", write_failure_phase, (int)write_error);
        PutStr(message);
        if (incomplete_destination) PutStr("SCSIPrefs: incomplete destination needs inspection before retry\n");
    } else if (failure_phase) {
        snprintf(message, sizeof(message), "SCSIPrefs: volume flush failed at %s\n", failure_phase);
        PutStr(message);
    } else {
        PutStr("SCSIPrefs: no valid snapshot or recovery could not proceed\n");
    }
    return 20;
}
#endif
