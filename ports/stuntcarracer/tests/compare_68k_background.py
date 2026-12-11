"""Execute supplied original background routines and compare all mutable state.

Checks game bytes (edge pointer normalized), shared queue, complete edge storage
including the horizon's unallocated temporary edge, and complete planar frame.
No original instruction or drawing leaf is patched or stubbed.
"""
import argparse
import ctypes as C
import hashlib
import json
import random
import struct
from pathlib import Path
from compare_68k_physics import BASES,CODE_BASE,GAME_BASE,SIZE,Physics,load_hunks,locate
from compare_68k_visibility import Visibility,EDGE_BASE,EDGE_STORAGE,QUEUE_SIZE
from compare_68k_track import absolute,unique

def main():
    from machine68k import Machine,CPUType
    p=argparse.ArgumentParser(description=__doc__)
    for name in ('hunk','game_data','native_library'):p.add_argument(name,type=Path)
    p.add_argument('--cases',type=int,default=1000);p.add_argument('--output',type=Path)
    a=p.parse_args()
    if not 1<=a.cases<=10000:p.error('--cases must be1..10000')
    hunk=a.hunk.read_bytes();game=a.game_data.read_bytes();segments=load_hunks(hunk);code=segments[0]
    horizon=unique(code,bytes.fromhex('303c0500')+absolute('33c0',0xd8b6))
    mountains=locate(code,'3039',0xd542,bytes.fromhex('e640444033c0')+struct.pack('>I',GAME_BASE+0x5b09c))
    drawline=unique(code,absolute('33fc0000',0x581a6)+absolute('33fcffff',0x581a2))-6
    queue_address=struct.unpack_from('>I',code,drawline-CODE_BASE+2)[0]
    clear=unique(code,bytes.fromhex('227c')+struct.pack('>I',queue_address)+bytes.fromhex('2649203c80000000')+bytes.fromhex('26c0')*7)-6
    original_edge_base=struct.unpack_from('>I',code,clear-CODE_BASE+2)[0]
    lib=C.CDLL(str(a.native_library.resolve()));p8=C.POINTER(C.c_uint8)
    lib.scr_visibility_init.argtypes=[C.POINTER(Visibility),p8,C.c_size_t]
    lib.scr_mountains_load.argtypes=[p8,C.c_size_t]
    lib.scr_physics_trig.argtypes=[C.POINTER(Physics),C.c_uint16,C.c_int,C.POINTER(C.c_uint16)]
    for name in ('horizon','mountains'):getattr(lib,'scr_background_'+name).argtypes=[C.POINTER(Visibility),p8,C.c_size_t]
    scratch=(C.c_uint8*SIZE)();picture_scratch=(C.c_uint8*32000)();bounds=Visibility()
    if lib.scr_background_horizon(None,picture_scratch,32000)!=1:raise AssertionError('null context accepted')
    lib.scr_visibility_init(C.byref(bounds),scratch,SIZE)
    if lib.scr_background_horizon(C.byref(bounds),None,32000)!=1:raise AssertionError('null planar accepted')
    if lib.scr_background_horizon(C.byref(bounds),picture_scratch,31999)!=2:raise AssertionError('short planar accepted')
    bounds.size=SIZE-1
    if lib.scr_background_mountains(C.byref(bounds),picture_scratch,32000)!=2:raise AssertionError('short game accepted')
    bounds.size=SIZE;bounds.edge_used=EDGE_STORAGE+1
    if lib.scr_background_horizon(C.byref(bounds),picture_scratch,32000)!=2:raise AssertionError('oversized allocation accepted')
    bounds.edge_used=0
    if lib.scr_background_mountains(C.byref(bounds),picture_scratch,32000)!=3:raise AssertionError('empty mountain table accepted')
    machine=Machine(CPUType.M68000,2048);mem,cpu=machine.mem,machine.cpu
    for base,data in zip(BASES,segments):mem.w_block(base,bytes(data))
    mem.w32(0,0x1f0000);mem.w32(4,CODE_BASE);cpu.execute(cpu.pulse_reset())
    end=machine.create_execute_end('background returned');trap=machine.traps.alloc(lambda op,pc:end);mem.w16(0x1000,0xa000|trap)
    def execute(address):
        for reg in range(16):cpu.w_reg(reg,0)
        cpu.w_sr(0x2000);cpu.w_sp(0x1f0000);mem.w32(0x1f0000,0x1000);cpu.w_pc(address)
        result=machine.execute(30000000)
        if result.result is not end:raise RuntimeError(f'background did not return pc{cpu.r_pc():#x}')
    rng=random.Random(0xbac6464);counts={};edge_bytes=0
    try:
        for name,address in [('horizon',horizon),('mountains',mountains)]:
            for case in range(a.cases):
                sample=bytearray(game);sample[0xd400:0xdc00]=rng.randbytes(0x800)
                native=(C.c_uint8*SIZE).from_buffer(sample);physics=Physics(native,SIZE,6,39)
                roll=case*131&65535;pitch=rng.randrange(-8192,8193)&65535
                sine,cosine=C.c_uint16(),C.c_uint16()
                lib.scr_physics_trig(C.byref(physics),roll,0,C.byref(sine));lib.scr_physics_trig(C.byref(physics),roll,1,C.byref(cosine))
                for offset,value in [(0xd542,pitch),(0xd5e6,rng.randrange(65536)),(0xdb50,sine.value),(0xdb52,cosine.value)]:struct.pack_into('>H',sample,offset,value)
                sample[0xd477]=0;sample[0xd438]=case%2*128;sample[0xd468]=case%3*64
                used=rng.randrange(0,6001,2) if name=='horizon' else rng.choice((0,1000,6000,9500,10000,10002))
                if lib.scr_mountains_load(native,SIZE):raise RuntimeError('native mountain loading')
                struct.pack_into('>I',sample,0x59a44,EDGE_BASE+used);struct.pack_into('>H',sample,0x59a48,128)
                struct.pack_into('>I',sample,0x5be90,0x140284)
                v=Visibility()
                if lib.scr_visibility_init(C.byref(v),native,SIZE):raise RuntimeError('native visibility init')
                v.edge_used=used;before_edges=rng.randbytes(EDGE_STORAGE);C.memmove(v.edges,before_edges,EDGE_STORAGE)
                queue=bytes.fromhex('80000000')*(QUEUE_SIZE//4);C.memmove(v.queue,queue,QUEUE_SIZE)
                picture=bytearray(rng.randbytes(32000));pixels=(C.c_uint8*32000).from_buffer(picture)
                mem.w_block(GAME_BASE,bytes(sample));mem.w32(GAME_BASE+0x59a44,original_edge_base+used)
                mem.w_block(queue_address,queue);mem.w_block(original_edge_base,before_edges);mem.w_block(0x140000,bytes(picture))
                execute(address)
                status=getattr(lib,'scr_background_'+name)(C.byref(v),pixels,32000)
                if status:raise RuntimeError(f'{name} case{case}: native rejected{status}, pool start{used}')
                expected=bytearray(mem.r_block(GAME_BASE,SIZE));original_used=struct.unpack_from('>I',expected,0x59a44)[0]-original_edge_base
                struct.pack_into('>I',expected,0x59a44,EDGE_BASE+original_used)
                if sample!=expected:
                    differences=[(hex(i),x,y) for i,(x,y) in enumerate(zip(sample,expected)) if x!=y]
                    raise AssertionError(f'{name} case{case} game:{differences[:20]}')
                expected_queue=bytearray(mem.r_block(queue_address,QUEUE_SIZE))
                for offset in range(0,QUEUE_SIZE,4):
                    raw=struct.unpack_from('>I',expected_queue,offset)[0];ptr=raw&0xffffff
                    if original_edge_base<=ptr<original_edge_base+EDGE_STORAGE:
                        struct.pack_into('>I',expected_queue,offset,raw&0xff000000|EDGE_BASE+ptr-original_edge_base)
                if bytes(v.queue)!=expected_queue:raise AssertionError(f'{name} case{case}: queue differs')
                if v.edge_used!=original_used:raise AssertionError(f'{name} case{case}: edge usage{v.edge_used}!={original_used}')
                if bytes(v.edges)!=mem.r_block(original_edge_base,EDGE_STORAGE):
                    original_edges=mem.r_block(original_edge_base,EDGE_STORAGE)
                    diff=[(hex(i),x,y) for i,(x,y) in enumerate(zip(v.edges,original_edges)) if x!=y]
                    raise AssertionError(f'{name} case{case}: edge storage differs {diff[:12]}')
                if picture!=mem.r_block(0x140000,32000):
                    original_picture=mem.r_block(0x140000,32000)
                    diff=[(hex(i),x,y) for i,(x,y) in enumerate(zip(picture,original_picture)) if x!=y]
                    raise AssertionError(f'{name} case{case}: planar differs {diff[:12]}')
                edge_bytes+=v.edge_used-used
            counts[name]=a.cases;print(f'PASS {name}: {a.cases} full game/queue/edge-storage/planar comparisons',flush=True)
    finally:machine.traps.free(trap);machine.cleanup()
    report={'format':1,'status':'passed','oracle':'machine68k0.5.1/Musashi actual originalbackground; no instruction or drawing stub',
            'hunk_sha256':hashlib.sha256(hunk).hexdigest(),'game_data_sha256':hashlib.sha256(game).hexdigest(),
            'native_library_sha256':hashlib.sha256(a.native_library.read_bytes()).hexdigest(),
            'passed_cases':counts,'total_cases':sum(counts.values()),'allocated_edge_bytes':edge_bytes,
            'native_bounds_checks':6,
            'comparison':'all408540 game bytes after edge-pointer normalization, all1648 queue bytes, all10272 edge bytes (including unallocated horizon temporary), all32000 planar bytes',
            'routine_addresses':{'horizon':hex(horizon),'mountains':hex(mountains)},'limitations':['No AROS/PPC64 runtime validation']}
    if a.output:a.output.parent.mkdir(parents=True,exist_ok=True);a.output.write_text(json.dumps(report,indent=2)+'\n')
    print(json.dumps(report,indent=2))
if __name__=='__main__':main()
