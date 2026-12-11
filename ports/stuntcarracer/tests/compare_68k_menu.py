"""Compare original local menu leaves and complete option rendering with native C.

The displayMenu comparison stops before framebuffer duplication/delays/input
polling. No frame, font, string, cursor, or header drawing body is substituted.
"""
import argparse
import ctypes
import hashlib
import json
import random
import struct
from pathlib import Path
from compare_68k_physics import BASES,CODE_BASE,GAME_BASE,SIZE,load_hunks

def unique(code,pattern):
    sites=[i for i in range(len(code)) if code.startswith(pattern,i)]
    if len(sites)!=1:raise ValueError(f'nonunique {pattern.hex()}: {sites}')
    return CODE_BASE+sites[0]

def main():
    from machine68k import CPUType,Machine
    p=argparse.ArgumentParser(description=__doc__)
    for name in ('hunk','game_data','native_library'):p.add_argument(name,type=Path)
    p.add_argument('--cases',type=int,default=1000);p.add_argument('--output',type=Path)
    args=p.parse_args();hunk=args.hunk.read_bytes();game=args.game_data.read_bytes()
    if len(game)!=SIZE:raise ValueError('wrong game size')
    segments=load_hunks(hunk);code=segments[0]
    a=lambda n:struct.pack('>I',GAME_BASE+n)
    entries={
        'move':unique(code,bytes.fromhex('1239')+a(0xd4d6)+bytes.fromhex('1039')+a(0xd447)+bytes.fromhex('02000003')),
        'set_track':unique(code,bytes.fromhex('1200207c')+a(0x561c2)),
        'cursor':unique(code,bytes.fromhex('550013c0')+a(0xd554)),
        'frame':unique(code,bytes.fromhex('13fc0080')+a(0xd4d3)+bytes.fromhex('2079')+a(0x5be8c))-20,
        'options':unique(code,bytes.fromhex('530213c2')+a(0xd48d)+bytes.fromhex('13c1')+a(0xd48b)),
        'portrait':unique(code,bytes.fromhex('13c0')+a(0x4a4bb)+bytes.fromhex('3f062f0e')),
    }
    end_branch=unique(code,bytes.fromhex('1039')+a(0xd48d)+bytes.fromhex('b039')+a(0xd418))
    menu_stop=end_branch+14+struct.unpack_from('>h',code,end_branch-CODE_BASE+14)[0]
    move=entries['move'];read_stop=move+18+struct.unpack_from('>h',code,move-CODE_BASE+18)[0]
    j=code.index(bytes.fromhex('4ef9'),move-CODE_BASE,move-CODE_BASE+80)
    draw_stop=struct.unpack_from('>I',code,j+2)[0]
    lib=ctypes.CDLL(str(args.native_library.resolve()));p8=ctypes.POINTER(ctypes.c_uint8)
    lib.scr_menu_move.argtypes=[p8,ctypes.c_size_t,ctypes.c_uint8]
    lib.scr_menu_set_track.argtypes=[p8,ctypes.c_size_t,ctypes.c_uint]
    lib.scr_menu_draw_portrait.argtypes=[p8,ctypes.c_size_t,p8,ctypes.c_size_t,ctypes.c_uint,ctypes.c_uint]
    for name in ['frame','cursor','draw_options']:
        tail=[] if name=='frame' else [ctypes.c_uint8] if name=='cursor' else [ctypes.c_uint8]*3
        getattr(lib,'scr_menu_'+name).argtypes=[p8,ctypes.c_size_t,p8,ctypes.c_size_t]+tail
    rng=random.Random(0x6d656e75);counts={};frame=0x140000
    stops={'move':[read_stop,draw_stop],'options':[menu_stop]}
    for name,entry in entries.items():
        machine=Machine(CPUType.M68000,2048);mem,cpu=machine.mem,machine.cpu
        for base,data in zip(BASES,segments):mem.w_block(base,bytes(data))
        for stop in stops.get(name,[]):mem.w16(stop,0x4e75)
        mem.w32(0,0x1f0000);mem.w32(4,CODE_BASE);cpu.execute(cpu.pulse_reset())
        end=machine.create_execute_end('menu operation returned')
        trap=machine.traps.alloc(lambda opcode,pc:end);mem.w16(0x1000,0xa000|trap)
        cases=args.cases if name!='options' else max(120,args.cases//5)
        try:
            for case in range(cases):
                sample=bytearray(game);sample[0xd400:0xd600]=rng.randbytes(512)
                sample[0x4ab4a]=0;sample[0xd4bc]=0x80;sample[0xd472]=0;sample[0x4f024]=0x41
                sample[0xd46d]=0;sample[0xd46e]=0;sample[0x4b143]=0;sample[0x4b144]=0
                sample[0x4b13e]=0;sample[0x4b13f]=9;sample[0x4b12e:0x4b13e]=rng.randbytes(16)
                sample[0xd416]=case%14;sample[0x56518]=case%4
                sample[0xe2ce]=case%4;sample[0xe2d0]=case%2;sample[0x50476]=0;sample[0x55e30]=0
                sample[0x4953c]=0;sample[0x4a4ba]=0
                sample[0x105ab+11*16:0x105ab+11*16+12]=b'Player      ' if case%2 else b'M.J. Racer  '
                sample[0xd48d]=case%3;sample[0xd4d6]=case%4;sample[0xd447]=case%256
                struct.pack_into('>I',sample,0x5be84,frame-32000)
                struct.pack_into('>I',sample,0x5be8c,frame)
                selected,group,count=0,0,3
                if name=='options':
                    group,count=[(0,3),(4,3),(0x10,2),(0x14,1),(0x18,3),(0x1c,2)][case%6]
                    selected=case%(count+1);sample[0x50475]=0x80 if 0x10<=group<=0x18 else 0x40 if group==0x1c else 0
                    sample[0x5047c]=case%4;sample[0x56518]=2
                picture=bytearray(rng.randbytes(32000));native=(ctypes.c_uint8*SIZE).from_buffer(sample)
                pixels=(ctypes.c_uint8*32000).from_buffer(picture)
                mem.w_block(GAME_BASE,bytes(sample));mem.w_block(frame,bytes(picture));mem.w_block(frame-32000,bytes(picture))
                for register in range(16):cpu.w_reg(register,0)
                argument=case%8 if name=='set_track' else 2 if name=='cursor' else selected if name=='options' else 0
                cpu.w_reg(0,argument);cpu.w_reg(1,group);cpu.w_reg(2,count)
                if name=='portrait':cpu.w_reg(0,case%12);cpu.w_reg(3,12+case%19)
                cpu.w_sr(0x2000);cpu.w_sp(0x1f0000);mem.w32(0x1f0000,0x1000);cpu.w_pc(entry)
                result=machine.execute(5000000)
                if result.result is not end:raise RuntimeError(f'{name} case{case} did not return pc{cpu.r_pc():#x}')
                expected=bytes(mem.r_block(GAME_BASE,SIZE));expected_pixels=bytes(mem.r_block(frame,32000))
                if name=='portrait':
                    expected=bytearray(expected)
                    struct.pack_into('>I',expected,0x4ab4c,struct.unpack_from('>I',expected,0x4ab4c)[0]-frame)
                if name=='move':status=lib.scr_menu_move(native,SIZE,sample[0xd447])
                elif name=='set_track':status=lib.scr_menu_set_track(native,SIZE,argument)
                elif name=='portrait':status=lib.scr_menu_draw_portrait(native,SIZE,pixels,32000,case%12,12+case%19)
                else:
                    tail=[argument] if name=='cursor' else [selected,group,count] if name=='options' else []
                    status=getattr(lib,'scr_menu_'+('draw_options' if name=='options' else name))(native,SIZE,pixels,32000,*tail)
                if status:raise RuntimeError(f'native {name} case{case}: {status}')
                if sample!=expected:
                    diff=[(hex(i),v,expected[i]) for i,v in enumerate(sample) if v!=expected[i]]
                    raise AssertionError(f'{name} case{case} state {diff[:20]}')
                if picture!=expected_pixels:
                    diff=[(hex(i),v,expected_pixels[i]) for i,v in enumerate(picture) if v!=expected_pixels[i]]
                    raise AssertionError(f'{name} case{case} pixels {diff[:20]}')
            counts[name]=cases;print(f'PASS {name}: {cases} complete-state/planar comparisons',flush=True)
        finally:machine.traps.free(trap);machine.cleanup()
    report={'oracle':'machine68k / original local menu logic and drawing','hunk_sha256':hashlib.sha256(hunk).hexdigest(),
        'game_data_sha256':hashlib.sha256(game).hexdigest(),'native_library_sha256':hashlib.sha256(args.native_library.read_bytes()).hexdigest(),
        'entries':{name:hex(value) for name,value in entries.items()},'stop_boundaries':{name:[hex(v) for v in values] for name,values in stops.items()},
        'passed_cases':counts,'total_cases':sum(counts.values()),'comparison':'All 408540 game-state bytes and complete selected 32000-byte planar frame',
        'limitations':['Local input movement starts after hardware/key polling; key edges are native host policy',
                       'displayMenu stops before buffer duplication, delay and polling; no called drawing leaves substituted',
                       'One native framebuffer replaces original display-buffer duplication',
                       'Cursor checks cover two-segment standard menu panels, original 14-row position domain',
                       'Portrait checks cover local unmasked mode; framebuffer pointer normalized to native byte offset',
                       'Native high-level async pages and portrait/results/records composition have separate tests, not a whole original menu-loop oracle',
                       'No AROS/PPC64 execution by this CPU harness']}
    if args.output:args.output.write_text(json.dumps(report,indent=2)+'\n')
if __name__=='__main__':main()
