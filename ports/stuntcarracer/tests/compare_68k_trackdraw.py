"""Compare source edge raster/queue drawing with supplied original 68000 HUNK.

Requires machine68k0.5.1 and a shared native library containing trackdraw,
scene,render,data,track,physics. No original executable bytes are distributed.
"""
import argparse
import ctypes as C
import hashlib
import json
import random
import struct
from pathlib import Path
from compare_68k_physics import BASES,CODE_BASE,GAME_BASE,SIZE,load_hunks

P8=C.POINTER(C.c_uint8)
class Draw(C.Structure):
    _fields_=[('edges',P8),('edges_size',C.c_size_t),('edge_used',C.c_size_t),
              ('edge_base',C.c_uint32),('planar',P8),('planar_size',C.c_size_t),
              ('track_rendering_enable',C.c_uint8),('game',P8),('game_size',C.c_size_t),('pixels',C.c_size_t)]
class Edge(C.Structure):
    _fields_=[('top',C.c_uint16),('bottom',C.c_uint16),('x0',C.c_uint16),('x1',C.c_uint16),
              ('samples',C.c_uint16*128),('count',C.c_size_t),('flags',C.c_uint8)]
class Queue(C.Structure):
    _fields_=[('records',P8),('records_size',C.c_size_t)]+[(k,C.c_uint16) for k in
              ('queue_offset','minimum_offset','current_offset','barrier_offset','far_offset','opponent_offset','road_center')]+[
              (k,C.c_uint8) for k in ('order_mode','race_timer','opponent_relative')]

def unique(code,pattern):
    matches=[i for i in range(len(code)) if code.startswith(pattern,i)]
    if len(matches)!=1:raise ValueError(f'ambiguous prologue {pattern.hex()}: {matches}')
    return CODE_BASE+matches[0]

def main():
    from machine68k import Machine,CPUType
    p=argparse.ArgumentParser(description=__doc__)
    for name in ('hunk','game_data','native_library'):p.add_argument(name,type=Path)
    p.add_argument('--cases',type=int,default=1000);p.add_argument('--output',type=Path)
    args=p.parse_args()
    if not 1<=args.cases<=10000:p.error('--cases must be1..10000')
    hunk=args.hunk.read_bytes();original=args.game_data.read_bytes();segments=load_hunks(hunk);code=segments[0]
    if len(original)!=SIZE:raise ValueError('wrong recovered game-data size')
    routines={'quad':unique(code,bytes.fromhex('34123010b053')),
              'triangle':unique(code,bytes.fromhex('3010b052')),
              'edge':unique(code,bytes.fromhex('0c6b00800002'))}
    matches=[i for i in range(len(code)-20) if code[i:i+4]==bytes.fromhex('13fc0000') and code[i+8:i+10]==bytes.fromhex('23c9')]
    if len(matches)!=1:raise ValueError('polygon initializer ambiguous')
    routines['polygon']=CODE_BASE+matches[0]
    set_color=unique(code,bytes.fromhex('4880eb48544033c0'))
    rendering=struct.pack('>I',GAME_BASE+0x59da9)
    routines['right_barrier']=unique(code,bytes.fromhex('13fc0080')+rendering)
    routines['left_barrier']=unique(code,bytes.fromhex('13fc0002')+rendering)
    routines['surface']=unique(code,bytes.fromhex('13fc0000')+rendering+bytes.fromhex('13fc0000')+struct.pack('>I',GAME_BASE+0xd461))
    qp=routines['right_barrier']-CODE_BASE+8
    queue_address=struct.unpack_from('>I',code,qp+2)[0]
    queue_load=bytes.fromhex('287c')+struct.pack('>I',queue_address)+bytes.fromhex('3639')+struct.pack('>I',GAME_BASE+0x59a48)
    for name,slot in [('right_barrier_edges',16),('left_barrier_edges',20),('left_road_edge',0),('right_road_edge',4)]:
        candidates=[i for i in range(len(code)) if code.startswith(queue_load,i) and code[i+12:i+14]==bytes.fromhex('6000')]
        candidates=[i for i in candidates if bytes.fromhex('203430')+bytes([slot]) in code[i:i+90]]
        if len(candidates)!=1:raise ValueError(f'{name} prologue ambiguous:{candidates}')
        routines[name]=CODE_BASE+candidates[0]
    sides=[i for i in range(len(code)) if code.startswith(queue_load+bytes.fromhex('1e3c000f'),i)]
    if len(sides)!=2:raise ValueError('side-panel prologues ambiguous')
    routines['left_side_panel']=CODE_BASE+sides[0];routines['right_side_panel']=CODE_BASE+sides[1]
    lib=C.CDLL(str(args.native_library.resolve()))
    lib.scr_scene_build_source_edge.argtypes=[C.c_int32]*4+[C.c_uint8,C.POINTER(Edge)]
    for name in ('quad','triangle'):getattr(lib,'scr_trackdraw_'+name).argtypes=[C.POINTER(Draw),C.POINTER(C.c_uint32),C.c_uint]
    lib.scr_trackdraw_polygon.argtypes=[C.POINTER(Draw),C.POINTER(C.c_uint32),C.c_size_t,C.c_size_t,C.c_uint8,C.c_uint]
    lib.scr_trackdraw_edge.argtypes=[C.POINTER(Draw),C.c_uint32,C.c_uint]
    lib.scr_trackdraw_queue.argtypes=[C.POINTER(Queue),C.c_int,C.c_void_p]
    machine=Machine(CPUType.M68000,2048);mem,cpu=machine.mem,machine.cpu
    for base,data in zip(BASES,segments):mem.w_block(base,bytes(data))
    mem.w_block(GAME_BASE,original);mem.w32(0,0x1f0000);mem.w32(4,CODE_BASE);cpu.execute(cpu.pulse_reset())
    end=machine.create_execute_end('track raster returned');trap=machine.traps.alloc(lambda op,pc:end);mem.w16(0x1000,0xa000|trap)
    frame=0x150000;edge_address=BASES[5]+43310+3172+3200+4+864
    rng=random.Random(0x71ac64);counts={};pixel_writes=0;closure_bytes=0
    def reset():
        for reg in range(16):cpu.w_reg(reg,0)
        cpu.w_sr(0x2000);cpu.w_sp(0x1f0000);mem.w32(0x1f0000,0x1000)
    def execute(address):
        cpu.w_pc(address);result=machine.execute(10000000)
        if result.result is not end:raise RuntimeError(f'nonreturn at{cpu.r_pc():#x}')
    def make_edge(a,b):
        e=Edge()
        if lib.scr_scene_build_source_edge(*a,*b,0,C.byref(e)):raise RuntimeError('native source edge rejected')
        raw=struct.pack('>HHHH',e.top,e.bottom,e.x0,e.x1)+b''.join(struct.pack('>H',e.samples[i]) for i in range(e.count))+b'\x80\x00'
        return raw,e.flags
    def setup(blob,flag,color):
        before=rng.randbytes(32000);planar=bytearray(before);game=bytearray(original)
        game[0xd438]=flag
        pixels=(C.c_uint8*32000).from_buffer(planar);native_game=(C.c_uint8*SIZE).from_buffer(game)
        edge_data=(C.c_uint8*10272)();C.memmove(edge_data,blob,len(blob))
        d=Draw(edge_data,10272,len(blob),0x1000,pixels,32000,flag,native_game,SIZE,0)
        mem.w_block(GAME_BASE,bytes(game));mem.w_block(frame,before);mem.w_block(edge_address,blob)
        mem.w32(GAME_BASE+0x5be90,frame+644)
        mem.w8(GAME_BASE+0x57d75,color*16+2)
        reset();cpu.w_reg(0,color);execute(set_color);reset()
        cpu.w_reg(6,(0xffff0000 if color&1 else 0)|(0xffff if color&2 else 0))
        cpu.w_reg(7,(0xffff0000 if color&4 else 0)|(0xffff if color&8 else 0))
        return d,planar,game,(pixels,native_game,edge_data)
    def check(name,case,planar,details):
        expected=bytes(mem.r_block(frame,32000))
        if planar!=expected:
            differences=[i for i,(a,b) in enumerate(zip(planar,expected)) if a!=b]
            raise AssertionError(f'{name} case{case}: {len(differences)} bytes differ {differences[:16]}; {details}')
    try:
        for name in ('quad','triangle','edge','polygon'):
            for case in range(args.cases):
                if name=='edge':
                    boundaries=[[(0,100),(1,98)],[(256,100),(255,98)],[(20,100),(0,100)],
                                [(20,100),(256,100)],[(0,100),(256,100)],[(256,100),(0,100)],
                                [(0,128),(0,0)],[(256,128),(256,0)],[(30,128),(30,0)]]
                    points=boundaries[case] if case<len(boundaries) else [(rng.randrange(-200,456),rng.randrange(-150,278)) for _ in range(2)]
                elif name=='triangle':points=[(rng.randrange(-200,456),rng.randrange(-150,278)) for _ in range(3)]
                elif name=='polygon':
                    # Monotone and concave notched perimeter chains exercise source active-edge splits.
                    x,y=rng.randrange(-80,80),rng.randrange(-40,20)
                    points=[(x+220,y+110),(x+160,y+110),(x+155,y+30),(x+100,y+70),
                            (x+45,y+30),(x+40,y+110),(x,y+110),(x,y),(x+220,y)]
                    if case&1:points.reverse()
                    rot=case%len(points);points=points[rot:]+points[:rot]
                else:
                    points=[(rng.randrange(100,350),rng.randrange(64,190)),
                            (rng.randrange(-100,100),rng.randrange(64,190)),
                            (rng.randrange(-100,100),rng.randrange(-64,64)),
                            (rng.randrange(100,350),rng.randrange(-64,64))]
                    rot=case%4;points=points[rot:]+points[:rot]
                    if case%5==0:points.reverse()
                blob=b'';handles=[];flags=[];n=1 if name=='edge' else len(points)
                for i in range(n):
                    raw,f=make_edge(points[i],points[(i+1)%len(points)]);handles.append(0x1000+len(blob));flags.append(f);blob+=raw
                color=case%16;flag=128 if case&1 else 0
                d,planar,game,keep=setup(blob,flag,color)
                native_handles=(C.c_uint32*n)(*handles)
                if name=='edge':
                    cpu.w_reg(11,edge_address);execute(routines[name]);result=lib.scr_trackdraw_edge(C.byref(d),handles[0],color)
                elif name=='polygon':
                    pivot=case%n;array_address=GAME_BASE+0x5b484-pivot*4
                    for i,h in enumerate(handles):mem.w32(array_address+i*4,edge_address+h-0x1000)
                    mem.w8(GAME_BASE+0x5b3ea,flags[pivot]);mem.w8(GAME_BASE+0x5b3ec,color)
                    cpu.w_reg(9,array_address+n*4);cpu.w_reg(10,array_address)
                    execute(routines[name]);result=lib.scr_trackdraw_polygon(C.byref(d),native_handles,n,pivot,flags[pivot],color)
                else:
                    for i,h in enumerate(handles):cpu.w_reg(8+i,edge_address+h-0x1000)
                    execute(routines[name]);result=getattr(lib,'scr_trackdraw_'+name)(C.byref(d),native_handles,color)
                    if game[0xd558:0xd55a]!=mem.r_block(GAME_BASE+0xd558,2) or game[0x581a0]!=mem.r8(GAME_BASE+0x581a0):
                        raise AssertionError(f'{name} case{case} fill/budget scratch mismatch')
                if result:raise RuntimeError(f'native{name} rejected case{case}: {result}')
                check(name,case,planar,points)
                pixel_writes+=d.pixels
            counts[name]=args.cases;print(f'PASS {name}: {args.cases} whole planar comparisons',flush=True)
        operations=[('right_barrier',0),('right_barrier_edges',1),('left_barrier',2),('left_barrier_edges',3),
                    ('surface',4),('left_road_edge',5),('right_road_edge',6),('right_side_panel',8),('left_side_panel',9)]
        for name,operation in operations:
            for case in range(args.cases):
                n=rng.randrange(3,9);current=0 if case%3==0 or case%17 in (1,2) else 64;blob=b'';records=bytearray(0x670)
                def insert(slot,index,a,b):
                    nonlocal blob
                    raw,flags=make_edge(a,b);handle=0x1000+len(blob);blob+=raw
                    struct.pack_into('>I',records,index*32+slot,flags<<24|handle)
                left=[(rng.randrange(-50,80),15+i*14) for i in range(n+1)]
                right=[(rng.randrange(170,305),15+i*14+rng.randrange(-8,9)) for i in range(n+1)]
                if current==0:
                    left[0]=(rng.choice((-100,0,256,400)),rng.choice((-100,0,128,240)))
                    right[0]=(rng.choice((-100,0,256,400)),rng.choice((-100,0,128,240)))
                initial,append,prepend=(24,4,0) if operation==4 else ((16,0,8) if operation in (0,1) else (20,12,4))
                for index in range(1,n+1):
                    insert(initial,index,left[index],right[index])
                    insert(append,index,right[index],right[index-1])
                    insert(prepend,index,left[index-1],left[index])
                    records[index*32+28]=rng.randrange(2)
                    records[index*32+29]=rng.choice((1,2,3,15,128))
                    records[index*32+30]=rng.choice((0,1,32,33))
                if operation in (5,6):
                    slot=0 if operation==5 else 4
                    for index in range(1,n+1):insert(slot,index,left[index],right[index-1])
                if operation in (8,9):
                    points=[(220,110),(35,115),(30,10),(230,15)]
                    slots=[(8,n),(16,n),(0,n),(16,n-1)] if operation==8 else [(12,n),(20,n-1),(4,n),(20,n)]
                    for i,(slot,index) in enumerate(slots):insert(slot,index,points[i],points[(i+1)%4])
                # Missing-edge early exits, common clipping rejects, flat/clip transitions.
                if case%11==0:struct.pack_into('>I',records,n*32+initial,0)
                if case%17 in (1,2):blob+=bytes((10000 if case%17==1 else 10002)-len(blob))
                d,planar,game,keep=setup(blob,case%2*128,case%16)
                game[0x5aab2]=rng.randrange(16);game[0x5aab3]=rng.randrange(16);game[0xd466]=rng.randrange(2)
                game[0xd4d1]=rng.choice((0,2,128));struct.pack_into('>H',game,0xd55a,rng.randrange(65536))
                struct.pack_into('>HH',game,0x59a48,n*32,0)
                struct.pack_into('>HH',game,0x5b3e6,current,0x7777)
                original_records=bytearray(records)
                for offset in range(0,0x660,32):
                    for slot in range(0,28,4):
                        raw=struct.unpack_from('>I',records,offset+slot)[0]
                        if raw&0xffffff:struct.pack_into('>I',original_records,offset+slot,(raw&0xff000000)|(edge_address+(raw&0xffffff)-0x1000))
                mem.w_block(GAME_BASE,bytes(game));mem.w32(GAME_BASE+0x5be90,frame+644)
                mem.w32(GAME_BASE+0x59a44,edge_address+len(blob));mem.w_block(queue_address,bytes(original_records))
                execute(routines[name])
                record_data=(C.c_uint8*len(records)).from_buffer(records)
                q=Queue(record_data,len(records),n*32,0,current,0x7777,0,0,0,0,0,0)
                result=lib.scr_trackdraw_queue(C.byref(q),operation,C.byref(d))
                if result:raise RuntimeError(f'{name} case{case}: native rejected{result}')
                check(name,case,planar,{'n':n,'current':current})
                pixel_writes+=d.pixels
                if q.barrier_offset!=mem.r16(GAME_BASE+0x5b3e8):raise AssertionError(f'{name} case{case}: barrier offset')
                if operation==4 and (game[0xd461]!=mem.r8(GAME_BASE+0xd461) or game[0xd4d2]!=mem.r8(GAME_BASE+0xd4d2)):
                    raise AssertionError(f'{name} case{case}: segment property/active flags')
                if operation in (0,2,4):
                    used=mem.r32(GAME_BASE+0x59a44)-edge_address
                    if d.edge_used!=used:raise AssertionError(f'{name} case{case}: appended edge bytes {d.edge_used}!={used}')
                    if bytes(keep[2][:used])!=mem.r_block(edge_address,used):raise AssertionError(f'{name} case{case}: appended edge contents')
                    closure_bytes+=used-len(blob)
            counts[name]=args.cases;print(f'PASS {name}: {args.cases} whole planar/queue-state comparisons',flush=True)
    finally:machine.cleanup()
    report={'format':1,'status':'passed','oracle':'machine68k0.5.1/Musashi actual original68000 HUNK',
            'hunk_sha256':hashlib.sha256(hunk).hexdigest(),'game_data_sha256':hashlib.sha256(original).hexdigest(),
            'passed_cases':counts,'total_cases':sum(counts.values()),'code_addresses':{k:hex(v) for k,v in routines.items()},
            'pixel_writes':pixel_writes,'closure_edge_bytes':closure_bytes,
            'boundary':'Native source-validated edge generation supplies identical records to both raster implementations. Entire32000-byte framebuffer compared; no drawing leaf stubbed. Queue leaves additionally compare barrier offset, surface flags, exact appended edge bytes and source10000-byte pool limit. Renderer private pointer/sort scratch is native-owned and not compared as guest addresses.'}
    if args.output:args.output.parent.mkdir(parents=True,exist_ok=True);args.output.write_text(json.dumps(report,indent=2)+'\n')
    print(json.dumps(report,indent=2))
if __name__=='__main__':main()
