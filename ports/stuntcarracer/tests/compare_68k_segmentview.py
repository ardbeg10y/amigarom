"""Compare source per-segment geometry/projection without substituted leaves."""
import argparse
import ctypes
import hashlib
import json
import random
import struct
from pathlib import Path
from compare_68k_physics import BASES,CODE_BASE,GAME_BASE,SIZE,Physics,load_hunks,locate
from compare_68k_track import Track,absolute,unique
from compare_68k_visibility import Visibility


def main():
    from machine68k import CPUType,Machine
    p=argparse.ArgumentParser(description=__doc__)
    for name in ('hunk','game_data','native_library'):p.add_argument(name,type=Path)
    p.add_argument('--cases',type=int,default=1000);p.add_argument('--output',type=Path)
    a=p.parse_args();hunk=a.hunk.read_bytes();game=a.game_data.read_bytes();segments=load_hunks(hunk);code=segments[0]
    prefix=absolute('3039',0xd58c)+bytes.fromhex('e1580440b10002800000ffff0680')+struct.pack('>I',GAME_BASE+0x10882)+bytes.fromhex('2840')
    prefix+=absolute('3039',0xd590)+bytes.fromhex('e1580440b10002800000ffff0680')+struct.pack('>I',GAME_BASE+0x10882)+bytes.fromhex('2a40267c')+struct.pack('>I',GAME_BASE+0xd6d0)
    addresses={'setup':unique(code,prefix),'transform':locate(code,'2c7c',0xd770,absolute('1239',0xd485)+bytes.fromhex('4eb9'))}
    lib=ctypes.CDLL(str(a.native_library.resolve()));p8=ctypes.POINTER(ctypes.c_uint8)
    lib.scr_track_init.argtypes=[ctypes.POINTER(Track),p8,ctypes.c_size_t]
    lib.scr_track_expand.argtypes=[ctypes.POINTER(Track),ctypes.c_uint]
    lib.scr_track_load_segment.argtypes=[ctypes.POINTER(Track),ctypes.c_uint8]
    lib.scr_visibility_init.argtypes=[ctypes.POINTER(Visibility),p8,ctypes.c_size_t]
    lib.scr_visibility_camera.argtypes=[ctypes.POINTER(Visibility)]
    lib.scr_physics_init.argtypes=[ctypes.POINTER(Physics),p8,ctypes.c_size_t,ctypes.c_int]
    lib.scr_physics_run.argtypes=[ctypes.POINTER(Physics),ctypes.c_int]
    for name in addresses:getattr(lib,'scr_segmentview_'+name).argtypes=[ctypes.POINTER(Visibility),ctypes.POINTER(Track)]
    m=Machine(CPUType.M68000,2048);mem,cpu=m.mem,m.cpu
    for base,data in zip(BASES,segments):mem.w_block(base,bytes(data))
    mem.w32(0,0x1f0000);mem.w32(4,CODE_BASE);cpu.execute(cpu.pulse_reset())
    end=m.create_execute_end('segment view returned');trap=m.traps.alloc(lambda op,pc:end);mem.w16(0x1000,0xa000|trap)
    rng=random.Random(0x53a64);counts={};formats=set()
    try:
        for name,entry in addresses.items():
            for case in range(a.cases):
                sample=bytearray(game);native=(ctypes.c_uint8*SIZE).from_buffer(sample);track=Track();visibility=Visibility();physics=Physics()
                sample[0xd3f8:0xe336]=bytes(0xe336-0xd3f8);sample[0xe333]=case%8
                if lib.scr_track_init(ctypes.byref(track),native,SIZE) or lib.scr_track_expand(ctypes.byref(track),case%8):raise RuntimeError('track')
                segment=case%sample[0xe31a];sample[0xd485]=segment
                if lib.scr_track_load_segment(ctypes.byref(track),segment):raise RuntimeError('segment')
                sample[0xd6d0:0xd9a0]=rng.randbytes(0x2d0)
                sample[0xd4c5]=4 if case&1 and sample[0xd45a]>=4 else 0
                struct.pack_into('>H',sample,0xd526,case%65)
                sample[0xd47f]=case&1;sample[0xd460]=4 if case&2 else 0
                sample[0x4f024]=0x80 if case&4 else 0;sample[0xd468]=0x80 if case&8 else 0
                sample[0xd49c]=0x40 if case&16 else 0;sample[0xd4d1]=[0,2,0x80,0x82][case%4]
                sample[0xd514]=0x80 if case&32 else 0;sample[0xd516]=0x80 if case&32 else 2
                coordinate=sample[0xde88+segment]
                struct.pack_into('>I',sample,0xd5d8,((coordinate&15)*2048+1024)<<12)
                struct.pack_into('>I',sample,0xd5e0,((coordinate>>4)*2048+1024)<<12)
                struct.pack_into('>I',sample,0xd5dc,0x200000)
                for offset,value in [(0xd5e4,(case*17)%2048-1024),(0xd5e6,(case*997)&65535),(0xd5e8,(case*31)%1024-512)]:struct.pack_into('>H',sample,offset,value&65535)
                if lib.scr_physics_init(ctypes.byref(physics),native,SIZE,0) or lib.scr_physics_run(ctypes.byref(physics),5):raise RuntimeError('matrix')
                if lib.scr_visibility_init(ctypes.byref(visibility),native,SIZE) or lib.scr_visibility_camera(ctypes.byref(visibility)):raise RuntimeError('camera')
                formats.add(sample[0xd479]>>7)
                mem.w_block(GAME_BASE,bytes(sample))
                for reg in range(16):cpu.w_reg(reg,0)
                cpu.w_reg(14,GAME_BASE+0xd770);cpu.w_sr(0x2000);cpu.w_sp(0x1f0000);mem.w32(0x1f0000,0x1000);cpu.w_pc(entry)
                result=m.execute(2000000)
                if result.result is not end:raise RuntimeError(f'{name} did not return pc{cpu.r_pc():#x}')
                expected=bytes(mem.r_block(GAME_BASE,SIZE))
                status=getattr(lib,'scr_segmentview_'+name)(ctypes.byref(visibility),ctypes.byref(track))
                if status or sample!=expected:
                    differences=[(hex(i),x,y) for i,(x,y) in enumerate(zip(sample,expected)) if x!=y]
                    raise AssertionError(f'{name}case{case} track{case%8} seg{segment} status{status}: {differences[:14]}')
            counts[name]=a.cases;print(f'PASS segment {name}: {a.cases} complete-state comparisons',flush=True)
    finally:m.traps.free(trap);m.cleanup()
    report={'oracle':'machine68k0.5.1 / supplied source segment geometry/projection; no leaf stubs',
        'hunk_sha256':hashlib.sha256(hunk).hexdigest(),'game_data_sha256':hashlib.sha256(game).hexdigest(),
        'native_library_sha256':hashlib.sha256(a.native_library.read_bytes()).hexdigest(),
        'routine_addresses':{n:hex(v) for n,v in addresses.items()},'passed_cases':counts,'total_cases':sum(counts.values()),
        'curve_formats':sorted(formats),'comparison':'all408540 gamebytes after complete original entry',
        'limitations':['Real expanded tracks and bounded source indices; not a whole-frame trace','No AROS/PPC64 runtime']}
    if a.output:a.output.write_text(json.dumps(report,indent=2)+'\n')


if __name__=='__main__':main()
