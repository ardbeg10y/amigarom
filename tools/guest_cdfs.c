/* Original CDFS regression workload. MIT license (workspace tooling). */
#include <dos/dos.h>
#include <dos/dosextens.h>
#include <proto/dos.h>
#include <proto/exec.h>
#include <string.h>
static int failures;
static void say(const char *s) { while (*s) RawPutChar(*s++); RawPutChar('\n'); }
static void test(int ok,const char *s) { const char *p=ok?"PASS ":"FAIL "; while(*p) RawPutChar(*p++); say(s); if(!ok) failures++; }
static UBYTE data[4096];
static int pattern(ULONG offset,ULONG count) { ULONG i; for(i=0;i<count;i++) if(data[i]!=(UBYTE)(((offset+i)*13)^0x5a)) return 0; return 1; }
int main(void) {
    BPTR file,lock,parent,duplicate,other;
    struct FileInfoBlock *fib=AllocDosObject(DOS_FIB,0);
    int found=0;
    say("AMIGAROM_GUEST_TEST_BEGIN");
    test(fib!=0,"allocate filesystem info block"); if(!fib) return 20;
    file=Open("SYS:payload.bin",MODE_OLDFILE);
    test(file!=0,"open ISO payload");
    if(file) {
        test(Read(file,data,4096)==4096&&pattern(0,4096),"read across optical sectors");
        test(Seek(file,2045,OFFSET_BEGINNING)==4096,"seek absolute returns previous offset");
        test(Read(file,data,4096)==4096&&pattern(2045,4096),"unaligned cross-sector read");
        test(Seek(file,-7,OFFSET_CURRENT)==6141,"relative negative seek");
        test(Read(file,data,31)==31&&pattern(6134,31),"relative seek payload");
        test(Seek(file,-9,OFFSET_END)==6165,"seek relative to EOF");
        test(Read(file,data,32)==9&&pattern(65528,9),"short read at EOF");
        test(Read(file,data,32)==0,"EOF returns zero bytes");
        test(Seek(file,-65538,OFFSET_END)==-1&&IoErr()==ERROR_SEEK_ERROR,"seek before beginning rejected");
        test(Seek(file,1,OFFSET_END)==-1&&IoErr()==ERROR_SEEK_ERROR,"seek past EOF rejected");
        test(Seek(file,0,OFFSET_CURRENT)==65537,"failed seek preserves position");
        Close(file);
    }
    file=Open("SYS:empty",MODE_OLDFILE);
    test(file&&Read(file,data,1)==0,"empty file reads EOF"); if(file) Close(file);
    file=Open("SYS:Directory With Spaces/Mixed Case Long Filename.txt",MODE_OLDFILE);
    test(file&&Read(file,data,17)==17&&!memcmp(data,"Rock Ridge works\n",17),"Rock Ridge nested long filename"); if(file) Close(file);
    file=Open("SYS:directory with spaces/mixed case long filename.TXT",MODE_OLDFILE);
    test(file!=0,"case-insensitive DOS lookup"); if(file) Close(file);
    file=Open("SYS:missing-file",MODE_OLDFILE);
    test(!file&&IoErr()==ERROR_OBJECT_NOT_FOUND,"missing path reports object not found"); if(file) Close(file);
    file=Open("SYS:new-file",MODE_NEWFILE);
    test(!file&&IoErr()==ERROR_WRITE_PROTECTED,"create rejected on read-only CD"); if(file) Close(file);
    test(!DeleteFile("SYS:payload.bin")&&IoErr()==ERROR_WRITE_PROTECTED,"delete rejected on read-only CD");
    lock=Lock("SYS:Directory With Spaces",ACCESS_READ);
    test(lock!=0,"lock nested directory");
    if(lock) {
        test(Examine(lock,fib)&&fib->fib_DirEntryType>0,"examine directory");
        while(ExNext(lock,fib)) { if(!strcmp(fib->fib_FileName,"Mixed Case Long Filename.txt")) found++; }
        test(found==1&&IoErr()==ERROR_NO_MORE_ENTRIES,"directory enumeration and termination");
        parent=ParentDir(lock); test(parent!=0,"parent directory lock"); if(parent) UnLock(parent);
        duplicate=DupLock(lock); test(duplicate!=0,"duplicate directory lock"); if(duplicate) UnLock(duplicate);
        duplicate=DupLock(lock);
        file=duplicate?OpenFromLock(duplicate):0;
        test(!file&&IoErr()==ERROR_OBJECT_WRONG_TYPE,"directory lock cannot become file handle");
        if(file) Close(file); else if(duplicate) UnLock(duplicate);
        other=CurrentDir(lock);
        file=Open("Mixed Case Long Filename.txt",MODE_OLDFILE);
        test(file!=0,"lookup relative to current directory"); if(file) Close(file);
        CurrentDir(other); UnLock(lock);
    }
    lock=Lock("SYS:payload.bin",ACCESS_READ);
    test(lock&&Examine(lock,fib)&&fib->fib_Size==65537,"examine exact file size");
    if(lock) {
        file=OpenFromLock(lock);
        test(file!=0,"convert file lock to handle");
        if(file) { test(Read(file,data,19)==19&&pattern(0,19),"read converted file handle"); Close(file); }
        else UnLock(lock);
    }
    FreeDosObject(DOS_FIB,fib);
    say(failures?"AMIGAROM_GUEST_TEST_FAIL":"AMIGAROM_GUEST_TEST_PASS");
    return failures?20:0;
}
