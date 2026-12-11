/* Guest CPU, FPU, cache-coherency, and Exec MemList probe for AROS m68k. */
#include <exec/execbase.h>
#include <exec/memory.h>
#include <exec/nodes.h>
#include <dos/dos.h>
#include <proto/exec.h>
#include <proto/dos.h>

static BPTR log_file;
static int failures;

static void put_hex32(ULONG v)
{
    char buf[11];
    const char *hex = "0123456789ABCDEF";
    int i;
    buf[0] = '0';
    buf[1] = 'x';
    for (i = 0; i < 8; i++)
        buf[2 + i] = hex[(v >> (28 - i * 4)) & 0xf];
    buf[10] = '\0';
    FPuts(log_file, buf);
}

static void check(int okay, const char *name)
{
    if (!okay) failures++;
    FPuts(log_file, okay ? "PASS " : "FAIL ");
    FPuts(log_file, name);
    FPuts(log_file, "\n");
}

static ULONG run_code_buf(UWORD *code, UWORD instr)
{
    typedef ULONG (*fn_t)(void);
    ULONG res;
    code[0] = instr;
    code[1] = 0x4E75; /* RTS */
    CacheClearE(code, 4, CACRF_ClearI | CACRF_ClearD);
    CacheClearU();
    res = ((fn_t)code)();
    return res;
}

static LONG fpu_add_3_4(void)
{
    register LONG res __asm("d0");
    __asm__ volatile (
        ".chip 68040\n\t"
        "fmove.l #3,%%fp0\n\t"
        "fadd.l #4,%%fp0\n\t"
        "fmove.l %%fp0,%0\n\t"
        ".chip 68000"
        : "=d"(res)
        :
        : "fp0"
    );
    return res;
}

int main(void)
{
    struct ExecBase *eb = SysBase;
    UWORD attn;
    struct MemHeader *mh;
    int mem_nodes = 0;
    int has_chip = 0;
    ULONG total_chip, total_fast;
    UWORD *code_buf;

    log_file = Open("SYS:cpu-accel-results.txt", MODE_NEWFILE);
    if (!log_file) return 20;
    FPuts(log_file, "AMIGAROM_CPU_ACCEL_BEGIN\n");

    attn = eb->AttnFlags;
    FPuts(log_file, "INFO AttnFlags=");
    put_hex32(attn);
    FPuts(log_file, "\n");

    Forbid();
    for (mh = (struct MemHeader *)eb->MemList.lh_Head;
         mh->mh_Node.ln_Succ;
         mh = (struct MemHeader *)mh->mh_Node.ln_Succ) {
        mem_nodes++;
        if (mh->mh_Attributes & MEMF_CHIP) has_chip = 1;
        FPuts(log_file, "MEM ");
        put_hex32((ULONG)mh->mh_Attributes);
        FPuts(log_file, " ");
        put_hex32((ULONG)mh->mh_Lower);
        FPuts(log_file, " ");
        put_hex32((ULONG)mh->mh_Upper);
        FPuts(log_file, " ");
        put_hex32(mh->mh_Free);
        FPuts(log_file, "\n");
    }
    Permit();

    total_chip = AvailMem(MEMF_CHIP);
    total_fast = AvailMem(MEMF_FAST);
    FPuts(log_file, "INFO AvailChip=");
    put_hex32(total_chip);
    FPuts(log_file, " AvailFast=");
    put_hex32(total_fast);
    FPuts(log_file, "\n");

    check(mem_nodes >= 1 && has_chip && total_chip > 0, "Exec MemList has Chip node");

    code_buf = (UWORD *)AllocMem(64, MEMF_PUBLIC | MEMF_CLEAR);
    check(code_buf != 0, "AllocMem 64 bytes for cache coherency");
    if (code_buf) {
        ULONG v1 = run_code_buf(code_buf, 0x702A); /* MOVEQ #42,D0 */
        ULONG v2 = run_code_buf(code_buf, 0x7063); /* MOVEQ #99,D0 */
        check(v1 == 42 && v2 == 99, "CacheClearE/CacheClearU code modification");
        FreeMem(code_buf, 64);
    }

    if (attn & AFF_68020) {
        ULONG orig = CacheControl(0, 0);
        ULONG prev_off = CacheControl(0, CACRF_EnableI);
        ULONG now_off = CacheControl(0, 0);
        ULONG prev_on = CacheControl(CACRF_EnableI, CACRF_EnableI);
        ULONG now_on = CacheControl(0, 0);
        CacheControl(orig, CACRF_EnableI | CACRF_EnableD);
        check((now_off & CACRF_EnableI) == 0 && (now_on & CACRF_EnableI) != 0,
              "CacheControl EnableI transition");
        (void)prev_off;
        (void)prev_on;
    }

    if (attn & AFF_68030) {
        ULONG orig = CacheControl(0, 0);
        ULONG prev_off = CacheControl(0, CACRF_EnableD);
        ULONG now_off = CacheControl(0, 0);
        ULONG prev_on = CacheControl(CACRF_EnableD, CACRF_EnableD);
        ULONG now_on = CacheControl(0, 0);
        CacheControl(orig, CACRF_EnableI | CACRF_EnableD);
        check((now_off & CACRF_EnableD) == 0 && (now_on & CACRF_EnableD) != 0,
              "CacheControl EnableD transition");
        (void)prev_off;
        (void)prev_on;
    }

    if (attn & (AFF_68881 | AFF_68882 | AFF_FPU40)) {
        LONG fpu_res = fpu_add_3_4();
        check(fpu_res == 7, "FPU 3+4 arithmetic");
    }

    FPuts(log_file, failures ? "AMIGAROM_CPU_ACCEL_FAIL\n" : "AMIGAROM_CPU_ACCEL_PASS\n");
    Close(log_file);
    return failures ? 20 : 0;
}
