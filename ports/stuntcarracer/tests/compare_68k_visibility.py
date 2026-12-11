"""Compare source coordinate/edge producers with recovered original 68k code.

Native BSS is explicit and source edge addresses normalize to integer handles.
No original instruction is stubbed or patched in this comparison.
"""
import argparse
import ctypes
import hashlib
import json
import random
import struct
from pathlib import Path
from compare_68k_physics import BASES,CODE_BASE,GAME_BASE,SIZE,load_hunks
from compare_68k_track import absolute,unique

EDGE_BASE=0x1000
EDGE_STORAGE=10272
QUEUE_SIZE=0x670


class Visibility(ctypes.Structure):
    _fields_=[('data',ctypes.POINTER(ctypes.c_uint8)),('size',ctypes.c_size_t),
              ('edges',ctypes.c_uint8*EDGE_STORAGE),('queue',ctypes.c_uint8*QUEUE_SIZE),
              ('render_buffer',ctypes.c_uint8*128),('segment_geometry',ctypes.c_uint8*0x4b0),
              ('segment_data',ctypes.c_uint32*0x50),('edge_used',ctypes.c_size_t),('fault',ctypes.c_int)]


def main():
    from machine68k import CPUType,Machine
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('hunk',type=Path);p.add_argument('game_data',type=Path);p.add_argument('native_library',type=Path)
    p.add_argument('--cases',type=int,default=150);p.add_argument('--output',type=Path)
    a=p.parse_args();hunk=a.hunk.read_bytes();game=a.game_data.read_bytes();segments=load_hunks(hunk);code=segments[0]
    if len(game)!=SIZE:raise ValueError('unexpected data length')
    camera=unique(code,absolute('3039',0xd5e6)+bytes.fromhex('064020000240c00033c0')+struct.pack('>I',GAME_BASE+0xd530))
    drawline=unique(code,absolute('33fc0000',0x581a6)+absolute('33fcffff',0x581a2))-6
    queue_address=struct.unpack_from('>I',code,drawline-CODE_BASE+2)[0]
    pattern=bytes.fromhex('227c')+struct.pack('>I',queue_address)+bytes.fromhex('2649203c80000000')+bytes.fromhex('26c0')*7
    clear=unique(code,pattern)-6
    original_edge_base=struct.unpack_from('>I',code,clear-CODE_BASE+2)[0]
    project_x=unique(code,absolute('3039',0xd4f6)+absolute('3639',0xd4f8)+absolute('4a39',0xd48f))
    project_y=unique(code,absolute('207c',0xd770)+bytes.fromhex('30301000'))
    process_prefix=bytes.fromhex('183c00ff')+absolute('1039',0xd4a6)+absolute('b039',0xd485)
    process_sites=[i for i in range(len(code)) if code.startswith(process_prefix,i) and
                   code.find(absolute('33fc0030',0x59a48),i,i+80)>=0]
    if len(process_sites)!=1:raise ValueError('processTrackSegments signature changed')
    addresses={
        'camera':camera,'clear':clear,
        'prepare':unique(code,bytes.fromhex('4eb9')+struct.pack('>I',camera)+bytes.fromhex('103c0000')+absolute('13c0',0xd4ae)),
        'view_segment':unique(code,absolute('227c',0xde88)+bytes.fromhex('024000ff')),
        'shift':unique(code,absolute('287c',0xd8b0)+absolute('2a7c',0xd9f0)+absolute('1239',0xd459)),
        'coordinate':unique(code,absolute('207c',0xd68e)+bytes.fromhex('33f02000')+struct.pack('>I',GAME_BASE+0xd4f6)+bytes.fromhex('33f02020')+struct.pack('>I',GAME_BASE+0xd4f8)+bytes.fromhex('4eb9')+struct.pack('>I',project_x)+bytes.fromhex('4eb9')+struct.pack('>I',project_y)+absolute('207c',0xd8b0)),
        'draw_far_lines':unique(code,absolute('13fc0000',0xd467)+absolute('2c7c',0xd770)+bytes.fromhex('143c0000123c0004')),
        'generate_edges':unique(code,absolute('267c',0xd6d0)+absolute('0c7905e0',0x59a48)),
        'process_segments':CODE_BASE+process_sites[0],
        'line':drawline,
        'characteristics':unique(code,bytes.fromhex('1400')+absolute('3039',0xd5bc)+bytes.fromhex('e1580440b10002800000ffff')),
        'interpolate_pair':unique(code,absolute('33c0',0x4be4e)+bytes.fromhex('4eb9')),
        'load_vertex':unique(code,absolute('207c',0xd68e)+bytes.fromhex('33f02000')+struct.pack('>I',GAME_BASE+0xd4f6)+bytes.fromhex('33f02020')+struct.pack('>I',GAME_BASE+0xd4f8)+bytes.fromhex('4eb9')+struct.pack('>I',project_x)+bytes.fromhex('4eb9')+struct.pack('>I',project_y)+bytes.fromhex('4ef9')),
        'process_visibility':CODE_BASE+next(i for i in range(len(code)) if code.startswith(bytes.fromhex('4240')+absolute('1039',0xd485)+bytes.fromhex('207c'),i) and code[i+14:i+16]==bytes.fromhex('e540')),
        'process_render_data':unique(code,absolute('1239',0xd460)+bytes.fromhex('660000044e75363c0008')),
    }
    segment_table=struct.unpack_from('>I',code,addresses['process_visibility']-CODE_BASE+10)[0]
    far_start=addresses['draw_far_lines']-CODE_BASE
    marker=code.find(bytes.fromhex('267c'),far_start,far_start+1200)
    render_buffer_address=struct.unpack_from('>I',code,marker+2)[0]
    if marker<0:raise ValueError('render buffer address not found')
    lib=ctypes.CDLL(str(a.native_library.resolve()));p8=ctypes.POINTER(ctypes.c_uint8)
    lib.scr_visibility_init.argtypes=[ctypes.POINTER(Visibility),p8,ctypes.c_size_t]
    for name in ('camera','clear','prepare','shift','draw_far_lines','generate_edges','process_segments','process_visibility','process_render_data'):
        getattr(lib,'scr_visibility_'+name).argtypes=[ctypes.POINTER(Visibility)]
    lib.scr_visibility_view_segment.argtypes=[ctypes.POINTER(Visibility),ctypes.c_uint8]
    lib.scr_visibility_update_coordinate.argtypes=[ctypes.POINTER(Visibility),ctypes.POINTER(ctypes.c_uint16),ctypes.c_uint16]
    lib.scr_visibility_line.argtypes=[ctypes.POINTER(Visibility),ctypes.c_uint16,ctypes.c_uint16]
    lib.scr_visibility_characteristics.argtypes=[ctypes.POINTER(Visibility),ctypes.c_uint8]
    lib.scr_visibility_interpolate_pair.argtypes=[ctypes.POINTER(Visibility),ctypes.c_uint8,ctypes.c_uint8,ctypes.c_uint16]
    lib.scr_visibility_load_vertex.argtypes=[ctypes.POINTER(Visibility),ctypes.c_uint16,ctypes.c_uint16]
    machine=Machine(CPUType.M68000,2048);mem,cpu=machine.mem,machine.cpu
    for base,data in zip(BASES,segments):mem.w_block(base,bytes(data))
    mem.w32(0,0x1f0000);mem.w32(4,CODE_BASE);cpu.execute(cpu.pulse_reset())
    end=machine.create_execute_end('visibility routine returned');trap=machine.traps.alloc(lambda opcode,pc:end)
    mem.w16(0x1000,0xa000|trap)
    rng=random.Random(0x715168)
    counts={};rejected={}

    def call(name,d0=0,d1=0,d2=0):
        for reg in range(16):cpu.w_reg(reg,0)
        cpu.w_reg(0,d0);cpu.w_reg(1,d1);cpu.w_reg(2,d2);cpu.w_reg(14,GAME_BASE+0xd770)
        cpu.w_sr(0x2000);cpu.w_sp(0x1f0000);mem.w32(0x1f0000,0x1000);cpu.w_pc(addresses[name])
        result=machine.execute(10000000)
        if result.result is not end:raise RuntimeError(f'{name} failed to return at {cpu.r_pc():#x}')

    def normalize_pointer(value):
        if original_edge_base<=value<=original_edge_base+EDGE_STORAGE:return EDGE_BASE+value-original_edge_base
        return value

    def compare(sample,v,name,case):
        expected=bytearray(mem.r_block(GAME_BASE,SIZE))
        value=struct.unpack_from('>I',expected,0x59a44)[0]
        struct.pack_into('>I',expected,0x59a44,normalize_pointer(value))
        if expected!=sample:
            differences=[(hex(i),x,y) for i,(x,y) in enumerate(zip(sample,expected)) if x!=y]
            raise AssertionError(f'{name} case{case}: {len(differences)} game differences {differences[:12]}')
        cpu_queue=bytearray(mem.r_block(queue_address,QUEUE_SIZE))
        for base in range(0,QUEUE_SIZE,32):
            for offset in range(0,28,4):
                index=base+offset
                if index+4>QUEUE_SIZE:continue
                value=struct.unpack_from('>I',cpu_queue,index)[0];pointer=value&0xffffff
                struct.pack_into('>I',cpu_queue,index,(value&0xff000000)|normalize_pointer(pointer))
        if bytes(v.queue)!=cpu_queue:
            differences=[(hex(i),x,y) for i,(x,y) in enumerate(zip(v.queue,cpu_queue)) if x!=y]
            raise AssertionError(f'{name} case{case}: queue differences {differences[:12]}')
        cpu_used=mem.r32(GAME_BASE+0x59a44)-original_edge_base
        if cpu_used!=v.edge_used or bytes(v.edges[:v.edge_used])!=bytes(mem.r_block(original_edge_base,cpu_used)):
            raise AssertionError(f'{name} case{case}: edge pool differs native_used{v.edge_used} cpu_used{cpu_used}')

    try:
        for name in addresses:
            for case in range(a.cases):
                sample=bytearray(game)
                sample[0xd400:0xdc00]=rng.randbytes(0x800)
                for offset in (0xd5d8,0xd5dc,0xd5e0):struct.pack_into('>I',sample,offset,rng.randrange(1<<27))
                # Source producer byte-index domains and bounded valid original
                # lookup coordinates; cover source skip/sign flag combinations.
                for offset in range(0,240,2):
                    struct.pack_into('>H',sample,0xd8b0+offset,rng.randrange(-700,701)&65535)
                    struct.pack_into('>H',sample,0xd9f0+offset,rng.randrange(-300,301)&65535)
                    struct.pack_into('>H',sample,0xd770+offset,rng.choice((0,512,1024,0x8000)))
                sample[0xd477]=0;sample[0xd459]=rng.randrange(2,15)*4;sample[0xd460]=rng.randrange(sample[0xd459]//4)*4
                sample[0x56dc0]=rng.choice((0x80,sample[0xd459]-4));sample[0x579fa]=rng.randrange(2,15)*4
                sample[0xd4a6]=rng.randrange(8);sample[0xd485]=rng.randrange(8);sample[0xd524]=rng.randrange(8)
                encoded=struct.unpack_from('>H',game,0x10882+rng.randrange(8)*2)[0]
                struct.pack_into('>H',sample,0xd5bc,encoded);sample[0xd46a]=8
                sample[0xd532]=rng.choice((0,0x80));sample[0xd40e]=rng.randrange(4);sample[0xd40f]=rng.randrange(256)
                # Keep projection denominator away from the original ABS(-32768) singularity.
                struct.pack_into('>H',sample,0xd422,rng.randrange(-1200,1201)&65535)
                struct.pack_into('>H',sample,0xd426,rng.randrange(2000,6001));sample[0xd48f]=0
                struct.pack_into('>H',sample,0xd4fa,80);struct.pack_into('>H',sample,0xd52e,0)
                struct.pack_into('>H',sample,0xd542,0);struct.pack_into('>H',sample,0xdb50,0);struct.pack_into('>H',sample,0xdb52,0x7fff)
                struct.pack_into('>H',sample,0x59a48,32);struct.pack_into('>I',sample,0x59a44,EDGE_BASE)
                if name=='process_visibility':struct.pack_into('>H',sample,0x59a48,rng.choice((32,64,96,128)))
                if name=='process_render_data' and case%2==0:
                    sample[0xd460]=rng.randrange(1,15)*4
                    for offset in (sample[0xd460],sample[0xd460]+2,sample[0xd460]+0x78,sample[0xd460]+0x7a):
                        struct.pack_into('>H',sample,0xd8b0+offset,rng.randrange(256))
                        struct.pack_into('>H',sample,0xd9f0+offset,rng.randrange(128))
                        struct.pack_into('>H',sample,0xd770+offset,rng.randrange(1024))
                native=(ctypes.c_uint8*SIZE).from_buffer(sample);v=Visibility()
                if lib.scr_visibility_init(ctypes.byref(v),native,SIZE):raise RuntimeError('native init')
                buffer=bytes(rng.randrange(256) for _ in range(128))
                ctypes.memmove(v.render_buffer,buffer,128)
                mem.w_block(GAME_BASE,bytes(sample));mem.w32(GAME_BASE+0x59a44,original_edge_base)
                mem.w_block(queue_address,bytes(v.queue));mem.w_block(original_edge_base,bytes(EDGE_STORAGE))
                mem.w_block(render_buffer_address,buffer)
                for offset in range(80):mem.w32(segment_table+offset*4,0x180000)
                flags=rng.randrange(65536);v.segment_geometry[0]=flags>>8;v.segment_geometry[1]=flags&255
                mem.w16(0x180000,flags)
                if name=='view_segment':
                    index=rng.randrange(100);sample[0xde88+index]=rng.randrange(256);mem.w8(GAME_BASE+0xde88+index,sample[0xde88+index])
                    call(name,d0=index);status=lib.scr_visibility_view_segment(ctypes.byref(v),index)
                elif name=='coordinate':
                    index=rng.choice((0xf4,0xf8,0xf6,0xfa,0,2));pair=rng.choice((0xa,0xe,0x10,0x14))
                    for offset in (0xd68e+pair,0xd6ae+pair,0xd4fa):struct.pack_into('>H',sample,offset,rng.randrange(-8000,8001)&65535)
                    for offset in (0xd770+index,0xd770+index+0x24):struct.pack_into('>H',sample,offset,rng.randrange(-8000,8001)&65535)
                    mem.w_block(GAME_BASE,bytes(sample));mem.w32(GAME_BASE+0x59a44,original_edge_base)
                    native_index=ctypes.c_uint16(index)
                    status=lib.scr_visibility_update_coordinate(ctypes.byref(v),ctypes.byref(native_index),pair)
                    if status:
                        rejected[name]=rejected.get(name,0)+1;continue
                    call(name,d1=index,d2=pair)
                    if native_index.value!=(cpu.r_reg(1)&65535):raise AssertionError('coordinate index return differs')
                elif name=='line':
                    index0,index1=rng.randrange(60)*2,rng.randrange(60)*2
                    call(name,d1=index0,d2=index1);status=lib.scr_visibility_line(ctypes.byref(v),index0,index1)
                elif name=='characteristics':
                    progression=rng.randrange(4);call(name,d0=progression)
                    status=lib.scr_visibility_characteristics(ctypes.byref(v),progression)
                elif name=='interpolate_pair':
                    source=rng.randrange(12)*2;destination=rng.randrange(16)*2;blend=rng.randrange(65536)
                    call(name,d0=blend,d1=source,d2=destination)
                    status=lib.scr_visibility_interpolate_pair(ctypes.byref(v),source,destination,blend)
                elif name=='load_vertex':
                    index=rng.randrange(120)*2;pair=rng.randrange(16)*2
                    call(name,d1=index,d2=pair);status=lib.scr_visibility_load_vertex(ctypes.byref(v),index,pair)
                else:
                    call(name);status=getattr(lib,'scr_visibility_'+name)(ctypes.byref(v))
                if status:raise AssertionError(f'{name} case{case} native status{status}')
                compare(sample,v,name,case);counts[name]=counts.get(name,0)+1
            print(f'PASS visibility {name}: {counts.get(name,0)} full-state/BSS comparisons',flush=True)
    finally:machine.traps.free(trap);machine.cleanup()
    report={'oracle':'machine68k0.5.1 / Musashi68000; no patched instructions',
            'hunk_sha256':hashlib.sha256(hunk).hexdigest(),'game_data_sha256':hashlib.sha256(game).hexdigest(),
            'native_library_sha256':hashlib.sha256(a.native_library.read_bytes()).hexdigest(),
            'routine_addresses':{name:hex(address) for name,address in addresses.items()},
            'source_edge_base':hex(original_edge_base),'native_edge_base':hex(EDGE_BASE),
            'source_queue_address':hex(queue_address),'source_render_buffer_address':hex(render_buffer_address),
            'passed_cases':counts,'total_cases':sum(counts.values()),'rejected_native_domains':rejected,
            'comparison':'All game bytes plus full queue and used edge bytes after pointer-handle normalization',
            'limitations':['Whole-frame composition is validated separately by compare_68k_sourceframe.py; this script checks individual producers','No AROS PPC64 execution']}
    if a.output:a.output.write_text(json.dumps(report,indent=2)+'\n')


if __name__=='__main__':main()
