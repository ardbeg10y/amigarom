/* SPDX-License-Identifier: MIT */
#include <aros/asmcall.h>
#include <exec/interrupts.h>
#include <exec/memory.h>
#include <graphics/gfxbase.h>
#include <hardware/custom.h>
#include <hardware/dmabits.h>
#include <hardware/intbits.h>
#include <proto/exec.h>
#include <proto/graphics.h>

struct GfxBase *GfxBase;
static volatile struct Custom *const custom = (APTR)0xdff000;
static volatile ULONG copper_hits;

static AROS_INTH1(copper_probe, APTR, unused)
{
    AROS_INTFUNC_INIT
    ++copper_hits;
    return FALSE;
    AROS_INTFUNC_EXIT
}

static void say(const char *line)
{
    while (*line)
        RawPutChar(*line++);
    RawPutChar('\n');
}

static BOOL check_raster_dma(struct View *empty_view, BOOL enabled)
{
    LoadView(empty_view);
    custom->dmacon = enabled ? DMAF_SETCLR | DMAF_RASTER : DMAF_RASTER;
    LoadView(NULL);
    WaitTOF();
    return ((custom->dmaconr & DMAF_RASTER) != 0) == enabled;
}

int main(void)
{
    static const UWORD instructions[] = {
        0x4001, 0xfffe,             /* Wait until after the VBlank server. */
        0x008a, 0x0000,             /* COPJMP2 */
        0x009c, INTF_SETCLR | INTF_COPER,
        0xffff, 0xfffe,
    };
    struct Interrupt probe = {0};
    UWORD *lists = AllocMem(sizeof(instructions), MEMF_CHIP);
    GfxBase = (struct GfxBase *)OpenLibrary((CONST_STRPTR)"graphics.library", 0);
    say("AMIGAROM_GUEST_TEST_BEGIN");
    if (!lists || !GfxBase) {
        say("FAIL allocate Copper lists and open graphics.library");
        if (lists)
            FreeMem(lists, sizeof(instructions));
        if (GfxBase)
            CloseLibrary((struct Library *)GfxBase);
        return 20;
    }
    CopyMem(instructions, lists, sizeof(instructions));
    struct View *old_view = GfxBase->ActiView;
    struct View empty_view;
    UWORD original_raster = custom->dmaconr & DMAF_RASTER;
    InitView(&empty_view);
    BOOL raster_off = check_raster_dma(&empty_view, FALSE);
    BOOL raster_on = check_raster_dma(&empty_view, TRUE);
    say(raster_off ? "PASS LoadView(NULL) preserves disabled raster DMA"
                   : "FAIL LoadView(NULL) preserves disabled raster DMA");
    say(raster_on ? "PASS LoadView(NULL) preserves enabled raster DMA"
                  : "FAIL LoadView(NULL) preserves enabled raster DMA");
    probe.is_Node.ln_Type = NT_INTERRUPT;
    probe.is_Node.ln_Name = "Copper handoff test";
    probe.is_Code = (APTR)copper_probe;
    AddIntServer(INTB_COPER, &probe);

    const UWORD dma_mask = DMAF_MASTER | DMAF_COPPER;
    Disable();
    UWORD previous_dma = custom->dmaconr & dma_mask;
    custom->dmacon = DMAF_COPPER;
    custom->cop1lc = (ULONG)lists;
    custom->cop2lc = (ULONG)(lists + 4);
    custom->intreq = INTF_COPER;
    custom->copjmp1 = 0;
    custom->dmacon = DMAF_SETCLR | dma_mask;
    Enable();

    WaitTOF();
    ULONG start = copper_hits;
    for (unsigned frame = 0; frame < 5; ++frame)
        WaitTOF();
    BOOL copper_okay = copper_hits - start >= 4;

    Disable();
    custom->dmacon = dma_mask & ~previous_dma;
    custom->cop1lc = (ULONG)GfxBase->copinit;
    custom->cop2lc = (ULONG)GfxBase->LOFlist;
    custom->copjmp1 = 0;
    custom->intreq = INTF_COPER;
    Enable();
    RemIntServer(INTB_COPER, &probe);
    LoadView(old_view);
    WaitTOF();
    WaitTOF();
    BOOL view_restored = GfxBase->ActiView == old_view;
    custom->dmacon = original_raster ? DMAF_SETCLR | DMAF_RASTER : DMAF_RASTER;
    FreeMem(lists, sizeof(instructions));
    CloseLibrary((struct Library *)GfxBase);
    say(copper_okay ? "PASS custom Copper list 2 survives VBlank after LoadView(NULL)"
                    : "FAIL custom Copper list 2 survives VBlank after LoadView(NULL)");
    say(view_restored ? "PASS restore graphics view" : "FAIL restore graphics view");
    BOOL okay = raster_off && raster_on && copper_okay && view_restored;
    if (okay)
        say("AMIGAROM_GUEST_TEST_PASS");
    return okay ? 0 : 20;
}
