"""Validate local main-loop end/restart decisions against the original CPU.

Presentation, audio, pause and menu entry are explicit leaf boundaries. No
race/physics implementation is replaced because execution begins after them.
"""
import argparse
import ctypes
import hashlib
import json
import random
import struct
from pathlib import Path
from compare_68k_physics import BASES,CODE_BASE,GAME_BASE,SIZE,load_hunks,locate


class Flow(ctypes.Structure):
    _fields_=[('action',ctypes.c_int),('restart_segment',ctypes.c_uint8),
              ('existing_hole',ctypes.c_uint8),('show_player2_icon',ctypes.c_uint8)]


def main():
    from machine68k import CPUType,Machine
    p=argparse.ArgumentParser(description=__doc__)
    for name in ('hunk','game_data','native_library'):p.add_argument(name,type=Path)
    p.add_argument('--cases',type=int,default=4000);p.add_argument('--output',type=Path)
    a=p.parse_args();hunk=a.hunk.read_bytes();game=a.game_data.read_bytes()
    segments=load_hunks(hunk);code=segments[0]
    entry=locate(code,'1039',0xd46f,bytes.fromhex('c039')+struct.pack('>I',GAME_BASE+0xd4c8))
    top=locate(code,'5339',0xd4ac,bytes.fromhex('13f9')+struct.pack('>II',GAME_BASE+0xd4a9,GAME_BASE+0xd442))
    pos=locate(code,'1239',0xd49b,bytes.fromhex('4ef9'))-CODE_BASE
    restart=struct.unpack_from('>I',code,pos+8)[0]
    over=locate(code,'13fc0080',0xd463,bytes.fromhex('13fc0080')+struct.pack('>I',GAME_BASE+0x4955b))+16
    start=entry-CODE_BASE;restart_jump=pos+12
    # Stub every direct leaf call in this section. Trap both network-update
    # call sites before entering their body, preserving exit-boundary state.
    endsection=code.find(bytes.fromhex('33fc0020'),restart_jump)
    if endsection<0:raise ValueError('missing menu transition')
    leaves=set()
    for offset in range(start,endsection-5,2):
        if code[offset:offset+2]==bytes.fromhex('4eb9'):leaves.add(struct.unpack_from('>I',code,offset+2)[0])
    flags=struct.unpack_from('>I',code,over-CODE_BASE+2)[0]
    key_exit=[CODE_BASE+i for i in range(restart_jump,endsection-5,2)
              if code[i:i+6]==bytes.fromhex('4eb9')+struct.pack('>I',flags)]
    if len(key_exit)!=1:raise ValueError('key exit call boundary differs')
    # continueGameLoop starts with swapDisplayBuffers, then handlePause.
    sequence=bytes.fromhex('4eb9')
    # Identify the swap by the source game-over call followed by gameExitFlag.
    swap=struct.unpack_from('>I',code,over-CODE_BASE-20)[0]
    # Key-check unique signature supplies rawkey45 and playerInputState.
    key_site=code.find(bytes.fromhex('123c00451039')+struct.pack('>I',GAME_BASE+0xd464),restart_jump)
    if key_site<0 or code[key_site+10:key_site+12]!=sequence:raise ValueError('key call layout')
    keycheck=struct.unpack_from('>I',code,key_site+12)[0]
    lib=ctypes.CDLL(str(a.native_library.resolve()));lib.scr_flow_after_display.argtypes=[ctypes.POINTER(ctypes.c_uint8),ctypes.c_size_t,ctypes.c_int,ctypes.POINTER(Flow)]
    m=Machine(CPUType.M68000,2048);mem,cpu=m.mem,m.cpu
    for base,data in zip(BASES,segments):mem.w_block(base,bytes(data))
    for leaf in leaves:mem.w16(leaf,0x4e75)
    mem.w32(0,0x1f0000);mem.w32(4,CODE_BASE);cpu.execute(cpu.pulse_reset())
    end=m.create_execute_end('main-loop decision');ends={top:0,restart:1,over:2,key_exit[0]:3};seen=[];calls=[]
    traps=[]
    for address,action in ends.items():
        def stop(op,pc,action=action):seen.append(action);return end
        trap=m.traps.alloc(stop);traps.append(trap);mem.w16(address,0xa000|trap)
    escape=False
    def hook(pc):
        if pc==swap:mem.w8(GAME_BASE+0xd4c8,mem.r8(GAME_BASE+0xd4c8)^0x80)
        if pc==keycheck:cpu.w_sr((cpu.r_sr()&~4)|(0 if not escape else 4))
        if pc in leaves:calls.append(pc)
    cpu.set_instr_hook_callback(hook);rng=random.Random(0xf10a64);counts=[0]*4
    try:
        for case in range(a.cases):
            sample=bytearray(game);sample[0xd400:0xd600]=rng.randbytes(0x200);sample[0x4953c]=0
            # Systematically cover all branch predicates and signed countdowns.
            sample[0xd46f]=0x80 if case&1 else 0;sample[0xd4c8]=0x80 if case&2 else 0
            sample[0xd4cc]=0 if case&4 else 1;sample[0xd4df]=0 if case&8 else 1
            sample[0xd47e]=0x80 if case&16 else 0;sample[0xd49c]=0xc0 if case&32 else 0
            sample[0xd441]=case&255;sample[0xd4a9]=(case//4)&255;sample[0xd46c]=0 if case&64 else 1
            sample[0xd4af]=0 if case&128 else 0x80;sample[0xd473]=0xff if case&256 else 1
            escape=bool(case&512);mem.w_block(GAME_BASE,bytes(sample));seen.clear();calls.clear()
            for reg in range(16):cpu.w_reg(reg,0)
            cpu.w_sr(0x2000);cpu.w_sp(0x1f0000);mem.w32(0x1f0000,0x1000);cpu.w_pc(entry)
            result=m.execute(100000)
            if result.result is not end or len(seen)!=1:raise RuntimeError(f'flow did not reachboundary pc{cpu.r_pc():#x}')
            expected=bytes(mem.r_block(GAME_BASE,SIZE));native=(ctypes.c_uint8*SIZE).from_buffer(sample);flow=Flow()
            if lib.scr_flow_after_display(native,SIZE,int(escape),ctypes.byref(flow)):raise RuntimeError('native status')
            if flow.action!=seen[0]:raise AssertionError(f'case{case}: action{flow.action} expected{seen}')
            if sample!=expected:
                diffs=[(hex(i),x,y) for i,(x,y) in enumerate(zip(sample,expected)) if x!=y]
                raise AssertionError(f'case{case}: {diffs[:12]}')
            counts[flow.action]+=1
    finally:
        cpu.set_instr_hook_callback(None)
        for trap in traps:m.traps.free(trap)
        m.cleanup()
    report={'oracle':'machine68k0.5.1 / original local mainGameLoop end/restart section',
        'hunk_sha256':hashlib.sha256(hunk).hexdigest(),'game_data_sha256':hashlib.sha256(game).hexdigest(),
        'native_library_sha256':hashlib.sha256(a.native_library.read_bytes()).hexdigest(),
        'entry':hex(entry),'stubbed_leaf_addresses':[hex(i) for i in sorted(leaves)],
        'boundaries':{hex(k):v for k,v in ends.items()},
        'original_boundary_words':{hex(k):code[k-CODE_BASE:k-CODE_BASE+2].hex() for k in ends},
        'total_cases':a.cases,
        'actions':dict(zip(('continue','restart','game_over','return_to_menu'),counts)),
        'comparison':'all408540 game bytes and action at original branchboundary',
        'limitations':['Local mode only','Presentation/audio/pause callees RTS only in emulator RAM; display toggle hook',
                       'Keycheck flags supplied by test input; menu/restart routines are stopboundaries','No AROS/PPC64 runtime']}
    if a.output:a.output.write_text(json.dumps(report,indent=2)+'\n')
    print(f'PASS local loop exit/restart: {a.cases} whole-state comparisons {counts}')


if __name__=='__main__':main()
