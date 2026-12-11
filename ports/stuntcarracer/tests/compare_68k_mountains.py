"""Compare original mountain loading and complete mountain planar output.

Uses recovered silhouette data and the supplied original native drawing code.
No original code, silhouette data or framebuffer bytes are embedded here.
"""
import argparse
import ctypes
import hashlib
import json
import random
import struct
from pathlib import Path
from compare_68k_physics import BASES,CODE_BASE,GAME_BASE,SIZE,Physics,load_hunks,locate

class Point(ctypes.Structure):_fields_=[('x',ctypes.c_int32),('y',ctypes.c_int32)]
class Edge(ctypes.Structure):_fields_=[('a',ctypes.c_uint8),('b',ctypes.c_uint8)]
class Polygon(ctypes.Structure):_fields_=[('color',ctypes.c_uint8),('count',ctypes.c_uint8),('edge',ctypes.c_uint8*4)]
class Shape(ctypes.Structure):
    _fields_=[('vertex',Point*16),('edge',Edge*32),('polygon',Polygon*16),
        ('vertices',ctypes.c_uint),('edges',ctypes.c_uint),('polygons',ctypes.c_uint),
        ('screen_x',ctypes.c_uint16),('screen_y',ctypes.c_uint16),('visible',ctypes.c_int)]


def main():
    from machine68k import CPUType,Machine
    p=argparse.ArgumentParser(description=__doc__)
    for name in ('hunk','game_data','native_library'):p.add_argument(name,type=Path)
    p.add_argument('--cases',type=int,default=1000);p.add_argument('--output',type=Path)
    a=p.parse_args();hunk=a.hunk.read_bytes();game=a.game_data.read_bytes();segments=load_hunks(hunk);code=segments[0]
    store=locate(code,'13c3',0x5b099);offset=store-CODE_BASE
    prefix=code.rfind(bytes.fromhex('123c0000227c'),max(0,offset-32),offset)
    if prefix<0:raise ValueError('loadMountainData prologue differs')
    load=CODE_BASE+prefix
    render=locate(code,'3039',0xd542,bytes.fromhex('e640444033c0')+struct.pack('>I',GAME_BASE+0x5b09c))
    clipped=locate(code,'33fc0000',0x581a6,bytes.fromhex('33fcffff')+struct.pack('>I',GAME_BASE+0x581a2))-6
    lib=ctypes.CDLL(str(a.native_library.resolve()));p8=ctypes.POINTER(ctypes.c_uint8)
    lib.scr_mountains_load.argtypes=[p8,ctypes.c_size_t]
    lib.scr_mountains_render.argtypes=[p8,ctypes.c_size_t,p8,ctypes.c_size_t]
    lib.scr_mountains_shape.argtypes=[p8,ctypes.c_size_t,ctypes.c_uint,ctypes.POINTER(Shape)]
    lib.scr_physics_trig.argtypes=[ctypes.POINTER(Physics),ctypes.c_uint16,ctypes.c_int,ctypes.POINTER(ctypes.c_uint16)]
    m=Machine(CPUType.M68000,2048);mem,cpu=m.mem,m.cpu
    for base,data in zip(BASES,segments):mem.w_block(base,bytes(data))
    mem.w32(0,0x1f0000);mem.w32(4,CODE_BASE);cpu.execute(cpu.pulse_reset())
    end=m.create_execute_end('mountains returned');trap=m.traps.alloc(lambda op,pc:end);mem.w16(0x1000,0xa000|trap)
    edge_trace=[]
    def signed(n):return n if n<32768 else n-65536
    def hook(pc):
        if pc==clipped:
            a,b=cpu.r_reg(1)&255,cpu.r_reg(2)&255
            edge_trace.append((signed(mem.r16(GAME_BASE+0xd8b0+a)),signed(mem.r16(GAME_BASE+0xd9f0+a)),
                               signed(mem.r16(GAME_BASE+0xd8b0+b)),signed(mem.r16(GAME_BASE+0xd9f0+b))))
    cpu.set_instr_hook_callback(hook)
    def call(address):
        for reg in range(16):cpu.w_reg(reg,0)
        cpu.w_sr(0x2000);cpu.w_sp(0x1f0000);mem.w32(0x1f0000,0x1000);cpu.w_pc(address)
        result=m.execute(20000000)
        if result.result is not end:raise RuntimeError(f'mountain routine did not return pc{cpu.r_pc():#x}')
    rng=random.Random(0x4d07464);counts={'load_full_state':0,'complete_mountain_framebuffers':0}
    try:
        sample=bytearray(game);native=(ctypes.c_uint8*SIZE).from_buffer(sample)
        mem.w_block(GAME_BASE,bytes(sample));call(load)
        if lib.scr_mountains_load(native,SIZE):raise RuntimeError('native loader')
        if bytes(mem.r_block(GAME_BASE,SIZE))!=sample:raise AssertionError('loader differs')
        counts['load_full_state']+=1
        for case in range(a.cases):
            sample=bytearray(game);native=(ctypes.c_uint8*SIZE).from_buffer(sample)
            if lib.scr_mountains_load(native,SIZE):raise RuntimeError('native loader')
            physics=Physics(native,SIZE,6,39);roll=(case*67)&65535;pitch=rng.randrange(0xf000,0x11000)&65535
            sine,cosine=ctypes.c_uint16(),ctypes.c_uint16()
            lib.scr_physics_trig(ctypes.byref(physics),roll,0,ctypes.byref(sine));lib.scr_physics_trig(ctypes.byref(physics),roll,1,ctypes.byref(cosine))
            for offset,value in [(0xd542,pitch),(0xd5e6,(case*977)&65535),(0xdb50,sine.value),(0xdb52,cosine.value)]:struct.pack_into('>H',sample,offset,value)
            struct.pack_into('>I',sample,0x59a44,BASES[4]);struct.pack_into('>I',sample,0x5be90,0x140284)
            sample[0xd477]=0;sample[0xd438]=0
            picture=bytearray(rng.randbytes(32000));native_picture=(ctypes.c_uint8*32000).from_buffer(picture)
            mem.w_block(GAME_BASE,bytes(sample));mem.w_block(0x140000,bytes(picture));mem.w_block(BASES[4],bytes(10000));edge_trace.clear();call(render)
            expected=bytes(mem.r_block(0x140000,32000))
            native_trace=[]
            for segment in reversed(range(sample[0x5b099])):
                shape=Shape();status=lib.scr_mountains_shape(native,SIZE,segment,ctypes.byref(shape))
                if status:raise RuntimeError(f'shape{segment} status{status}')
                for edge in list(shape.edge)[:shape.edges]:
                    first,last=shape.vertex[edge.a],shape.vertex[edge.b];native_trace.append((first.x,first.y,last.x,last.y))
            if native_trace!=edge_trace:raise AssertionError(f'mountain{case}: edge trace {native_trace[:4]} vs {edge_trace[:4]}')
            status=lib.scr_mountains_render(native,SIZE,native_picture,32000)
            if status or picture!=expected:
                differences=[(hex(i),x,y) for i,(x,y) in enumerate(zip(picture,expected)) if x!=y]
                raise AssertionError(f'mountain case{case}, status{status}: {len(differences)} pixels {differences[:12]}')
            counts['complete_mountain_framebuffers']+=1
    finally:cpu.set_instr_hook_callback(None);m.traps.free(trap);m.cleanup()
    report={'oracle':'machine68k0.5.1 / supplied loadMountainData and renderMountainHorizon; no leaf stubs',
        'hunk_sha256':hashlib.sha256(hunk).hexdigest(),'game_data_sha256':hashlib.sha256(game).hexdigest(),
        'native_library_sha256':hashlib.sha256(a.native_library.read_bytes()).hexdigest(),
        'routine_addresses':{'load':hex(load),'render':hex(render)},'passed_cases':counts,'total_cases':sum(counts.values()),
        'comparison':'loader all408540 game bytes; renderer complete32000-byte planar frame',
        'limitations':['Rendering scratch isolated rather than full game-state/queue replay','No AROS/PPC64 runtime']}
    if a.output:a.output.write_text(json.dumps(report,indent=2)+'\n')
    print(f'PASS source mountains: {counts}',flush=True)


if __name__=='__main__':main()
