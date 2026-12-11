"""Compare complete animateDrawBridge state/profile and generated-vertex writes.

Uses the supplied PAL executable with no substituted routine bodies. Its BSS
render-buffer pointer is redirected to an isolated original-format buffer.
"""
import argparse
import ctypes
import hashlib
import json
import random
import struct
from pathlib import Path
from compare_68k_physics import BASES,CODE_BASE,GAME_BASE,SIZE,load_hunks,locate
from compare_68k_track import Track


def main():
    from machine68k import CPUType,Machine
    p=argparse.ArgumentParser(description=__doc__)
    for name in ('hunk','game_data','native_library'):p.add_argument(name,type=Path)
    p.add_argument('--cases',type=int,default=4000);p.add_argument('--output',type=Path)
    a=p.parse_args();hunk=a.hunk.read_bytes();game=a.game_data.read_bytes()
    if len(game)!=SIZE or a.cases<1:raise ValueError('bad input size/count')
    segments=load_hunks(hunk);code=segments[0]
    entry=locate(code,'1039',0xe333,bytes.fromhex('0c000005670000044e75'))
    # Source unique TST drawBridgeUpdateFlag, branch, MOVEA.L #pointer,A1.
    anchor=locate(code,'4a39',0xd471)
    index=anchor-CODE_BASE+10
    if code[index:index+2]!=bytes.fromhex('227c'):raise ValueError('BSS pointer layout differs')
    pointer=struct.unpack_from('>I',code,index+2)[0]
    lib=ctypes.CDLL(str(a.native_library.resolve()))
    p8=ctypes.POINTER(ctypes.c_uint8)
    lib.scr_track_init.argtypes=[ctypes.POINTER(Track),p8,ctypes.c_size_t]
    lib.scr_track_expand.argtypes=[ctypes.POINTER(Track),ctypes.c_uint]
    lib.scr_bridge_update.argtypes=[ctypes.POINTER(Track),ctypes.c_uint,p8,ctypes.c_size_t,ctypes.POINTER(ctypes.c_int)]
    m=Machine(CPUType.M68000,2048);mem,cpu=m.mem,m.cpu
    for base,data in zip(BASES,segments):mem.w_block(base,bytes(data))
    mem.w32(pointer,0x180000)
    mem.w32(0,0x1f0000);mem.w32(4,CODE_BASE);cpu.execute(cpu.pulse_reset())
    end=m.create_execute_end('bridge returned');trap=m.traps.alloc(lambda op,pc:end);mem.w16(0x1000,0xa000|trap)
    rng=random.Random(0xb21d64);changed_count=0
    try:
        for case in range(a.cases):
            sample=bytearray(game);native=(ctypes.c_uint8*SIZE).from_buffer(sample);track=Track()
            sample[0xe333]=5
            if lib.scr_track_init(ctypes.byref(track),native,SIZE) or lib.scr_track_expand(ctypes.byref(track),5):raise RuntimeError('track setup')
            sample[0xd400:0xd600]=rng.randbytes(0x200)
            sample[0xe333]=5 if case%8 else case%7
            sample[0xd41c]=case%64;sample[0xd41d]=(case//64)%64
            sample[0xd4b0]=(case//16)&255;sample[0xd4a9]=case&255
            sample[0xd471]=0x80 if case&1 else 0
            scratch=bytearray(rng.randbytes(84));vertices=(ctypes.c_uint8*84).from_buffer(scratch)
            mem.w_block(GAME_BASE,bytes(sample));mem.w_block(0x180000,bytes(scratch))
            for reg in range(16):cpu.w_reg(reg,0)
            cpu.w_sr(0x2000);cpu.w_sp(0x1f0000);mem.w32(0x1f0000,0x1000);cpu.w_pc(entry)
            result=m.execute(100000)
            if result.result is not end:raise RuntimeError(f'bridge did not return {cpu.r_pc():#x}')
            expected=bytes(mem.r_block(GAME_BASE,SIZE));expected_vertices=bytes(mem.r_block(0x180000,84));changed=ctypes.c_int()
            status=lib.scr_bridge_update(ctypes.byref(track),6,vertices,84,ctypes.byref(changed))
            if status:raise RuntimeError(f'native status{status}')
            if sample!=expected:
                diffs=[(hex(i),x,y) for i,(x,y) in enumerate(zip(sample,expected)) if x!=y]
                raise AssertionError(f'case{case}: {diffs[:12]}')
            if scratch!=expected_vertices:raise AssertionError(f'case{case} generated vertices differ')
            changed_count+=bool(changed.value)
    finally:m.traps.free(trap);m.cleanup()
    report={'oracle':'machine68k0.5.1 / original animateDrawBridge; no routine stubs',
        'hunk_sha256':hashlib.sha256(hunk).hexdigest(),'game_data_sha256':hashlib.sha256(game).hexdigest(),
        'native_library_sha256':hashlib.sha256(a.native_library.read_bytes()).hexdigest(),
        'entry':hex(entry),'bss_render_pointer':hex(pointer),'total_cases':a.cases,'profile_update_cases':changed_count,
        'comparison':'all 408540 game-data bytes plus all 84 generated render bytes',
        'limitations':['PAL multiplier6 original binary; multiplier7 is source-derived only','No AROS/PPC64 runtime']}
    if a.output:a.output.write_text(json.dumps(report,indent=2)+'\n')
    print(f'PASS animateDrawBridge: {a.cases} whole-state/profile/generated-vertex comparisons')


if __name__=='__main__':main()
