"""Verify scene mesh vertices against isolated original 68k geometry routines.

The new painter/clipping/raster backend is not claimed equivalent to the game's
complete command queue. This checks the actual recovered shape coordinates and
full-resolution bank heights used to build that new backend's road mesh.
"""
import argparse
import ctypes
import hashlib
import json
import random
import struct
from pathlib import Path
from compare_68k_physics import BASES, CODE_BASE, GAME_BASE, SIZE, Physics, load_hunks
from compare_68k_track import Track, absolute, unique


class Point(ctypes.Structure):
    _fields_=[('x',ctypes.c_int32),('height',ctypes.c_int32),('z',ctypes.c_int32)]


class Segment(ctypes.Structure):
    _fields_=[(n,ctypes.c_uint8) for n in ('properties','grid_coordinate','geometry_index','alternate_geometry_index')]
    _fields_ += [(n,ctypes.c_uint16) for n in ('world_position','height_primary','height_alternate')]
    _fields_ += [(n,ctypes.c_uint32) for n in ('geometry_definition','primary_curve','alternate_curve')]
    _fields_ += [(n,ctypes.c_uint8) for n in ('point_limit','steering_flags')]


class Camera(ctypes.Structure):
    _fields_=[(n,ctypes.c_int32) for n in ('x','height','z')]
    _fields_ += [(n,ctypes.c_uint16) for n in ('pitch','yaw','roll')]


class Edge(ctypes.Structure):
    _fields_=[(n,ctypes.c_uint16) for n in ('top_y','bottom_y','start_x','end_x')]
    _fields_ += [('samples',ctypes.c_uint16*128),('count',ctypes.c_size_t),('flags',ctypes.c_uint8)]


class ScreenPoint(ctypes.Structure):
    _fields_=[('x',ctypes.c_int32),('y',ctypes.c_int32)]


class Queue(ctypes.Structure):
    _fields_=[('records',ctypes.POINTER(ctypes.c_uint8)),('records_size',ctypes.c_size_t)]
    _fields_ += [(n,ctypes.c_uint16) for n in ('queue_offset','minimum_offset','current_offset','barrier_offset','far_offset','opponent_offset','road_center')]
    _fields_ += [(n,ctypes.c_uint8) for n in ('order_mode','race_timer','opponent_relative')]


DrawCallback=ctypes.CFUNCTYPE(ctypes.c_int,ctypes.POINTER(Queue),ctypes.c_int,ctypes.c_void_p)


def signed16(value):return value if value<32768 else value-65536


def main():
    from machine68k import CPUType,Machine
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('hunk',type=Path);parser.add_argument('game_data',type=Path)
    parser.add_argument('native_library',type=Path);parser.add_argument('--output',type=Path)
    args=parser.parse_args();hunk=args.hunk.read_bytes();game=args.game_data.read_bytes()
    if len(game)!=SIZE:raise ValueError('unexpected game data size')
    segments=load_hunks(hunk);code=segments[0]
    translate_prefix=absolute('3039',0xd5bc)+bytes.fromhex('e1580440b10002800000ffff0680')+struct.pack('>I',GAME_BASE+0x10882)
    profile_prefix=absolute('3039',0xd58c)+bytes.fromhex('e1580440b10002800000ffff0680')+struct.pack('>I',GAME_BASE+0x10882)+bytes.fromhex('2840')
    profile_prefix+=absolute('3039',0xd590)+bytes.fromhex('e1580440b10002800000ffff0680')+struct.pack('>I',GAME_BASE+0x10882)+bytes.fromhex('2a40267c')+struct.pack('>I',GAME_BASE+0xd6d0)
    addresses={
        'horizontal':unique(code,translate_prefix+bytes.fromhex('2a40')+absolute('4a39',0xd4f2)),
        'profiles':unique(code,profile_prefix),
        'camera':unique(code,absolute('3039',0xd5e6)+bytes.fromhex('064020000240c00033c0')+struct.pack('>I',GAME_BASE+0xd530)),
    }
    addresses['clipped_edge']=unique(code,absolute('33fc0000',0x581a6)+absolute('33fcffff',0x581a2))-6
    addresses['quadrilateral']=unique(code,bytes.fromhex('34123010b05366000016b4516600'))
    addresses['horizon']=unique(code,bytes.fromhex('303c0500')+absolute('33c0',0xd8b6)+bytes.fromhex('4440')+absolute('33c0',0xd8b4))
    addresses['near_queue']=unique(code,absolute('04790020',0x59a48)+absolute('0c790040',0x59a48))
    addresses['far_queue']=unique(code,absolute('04790020',0x59a48)+absolute('3639',0x59a48))
    edge_start=addresses['clipped_edge']-CODE_BASE
    if code[edge_start:edge_start+2]!=bytes.fromhex('227c'):raise ValueError('drawClippedLine prefix changed')
    queue_base=struct.unpack_from('>I',code,edge_start+2)[0]
    lib=ctypes.CDLL(str(args.native_library.resolve()));p8=ctypes.POINTER(ctypes.c_uint8)
    lib.scr_track_init.argtypes=[ctypes.POINTER(Track),p8,ctypes.c_size_t]
    lib.scr_track_expand.argtypes=[ctypes.POINTER(Track),ctypes.c_uint]
    lib.scr_track_load_segment.argtypes=[ctypes.POINTER(Track),ctypes.c_uint8]
    lib.scr_track_get_segment.argtypes=[ctypes.POINTER(Track),ctypes.c_uint8,ctypes.POINTER(Segment)]
    lib.scr_scene_geometry_point.argtypes=[ctypes.POINTER(Track),ctypes.c_uint,ctypes.c_uint,ctypes.POINTER(Point)]
    lib.scr_scene_camera_from_game.argtypes=[p8,ctypes.c_size_t,ctypes.POINTER(Camera)]
    lib.scr_scene_build_source_edge.argtypes=[ctypes.c_int32]*4+[ctypes.c_uint8,ctypes.POINTER(Edge)]
    lib.scr_scene_fill_source_polygon.argtypes=[p8,ctypes.c_size_t,ctypes.POINTER(ScreenPoint),ctypes.c_size_t,
                                               ctypes.c_uint,ctypes.POINTER(ctypes.c_size_t)]
    lib.scr_scene_source_horizon.argtypes=[p8,ctypes.c_size_t,ctypes.c_uint16,ctypes.c_uint16,ctypes.c_uint16,ctypes.c_uint8]
    lib.scr_physics_trig.argtypes=[ctypes.POINTER(Physics),ctypes.c_uint16,ctypes.c_int,ctypes.POINTER(ctypes.c_uint16)]
    lib.scr_scene_source_near.argtypes=[ctypes.POINTER(Queue),DrawCallback,ctypes.c_void_p]
    lib.scr_scene_source_far.argtypes=[ctypes.POINTER(Queue),DrawCallback,ctypes.c_void_p]
    machine=Machine(CPUType.M68000,2048);mem,cpu=machine.mem,machine.cpu
    for base,segment in zip(BASES,segments):mem.w_block(base,bytes(segment))
    mem.w32(0,0x1f0000);mem.w32(4,CODE_BASE);cpu.execute(cpu.pulse_reset())
    end=machine.create_execute_end('scene helper returned');trap=machine.traps.alloc(lambda opcode,pc:end)
    mem.w16(0x1000,0xa000|trap)

    def call(name,d2=0,a6=0,registers=None):
        for r in range(16):cpu.w_reg(r,0)
        cpu.w_reg(2,d2);cpu.w_reg(14,a6);cpu.w_sr(0x2000)
        for register,value in (registers or {}).items():cpu.w_reg(register,value)
        cpu.w_sp(0x1f0000);mem.w32(0x1f0000,0x1000);cpu.w_pc(addresses[name])
        result=machine.execute(1000000)
        if result.result is not end:raise RuntimeError(f'{name} did not return at {cpu.r_pc():#x}')

    counts={'horizontal_vertices':0,'profile_vertices':0,'camera_eye_baseline':0}
    tracks=[]
    try:
        for track_index in range(8):
            sample=bytearray(game);sample[0xe333]=track_index
            native=(ctypes.c_uint8*SIZE).from_buffer(sample);track=Track()
            if lib.scr_track_init(ctypes.byref(track),native,SIZE) or lib.scr_track_expand(ctypes.byref(track),track_index):raise RuntimeError('track expansion failed')
            vertices=0
            for segment in range(sample[0xe31a]):
                descriptor=Segment()
                if lib.scr_track_load_segment(ctypes.byref(track),segment) or lib.scr_track_get_segment(ctypes.byref(track),segment,ctypes.byref(descriptor)):raise RuntimeError('segment configuration failed')
                # Run original full-resolution profile setup with no visibility
                # limit, so every pair has the raw 16-bit render-height value.
                mem.w_block(GAME_BASE,bytes(sample));mem.w16(GAME_BASE+0xd526,0)
                mem.w8(GAME_BASE+0xd4c5,0);mem.w8(GAME_BASE+0xd485,segment)
                mem.w_block(GAME_BASE+0xd770,bytes(240));mem.w_block(GAME_BASE+0xd6d0,bytes(160))
                call('profiles',a6=GAME_BASE+0xd770)
                heights=[mem.r16(GAME_BASE+0xd770+point*2) for point in range(descriptor.point_limit)]
                for point in range(descriptor.point_limit):
                    result=Point()
                    if lib.scr_scene_geometry_point(ctypes.byref(track),segment,point,ctypes.byref(result)):raise RuntimeError('native geometry rejected')
                    header=sample[descriptor.geometry_definition]+7
                    coord_index=descriptor.point_limit-1-point if descriptor.properties&0x10 else point
                    coord_offset=header+coord_index*4
                    mem.w16(GAME_BASE+0xd422,0);mem.w16(GAME_BASE+0xd426,0)
                    mem.w8(GAME_BASE+0xd4f2,(-(descriptor.properties&0xc0))&0xc0)
                    call('horizontal',d2=coord_offset)
                    expected_x=mem.r16(GAME_BASE+0xd4f6)
                    expected_z=mem.r16(GAME_BASE+0xd4f8)
                    native_x=result.x-(descriptor.grid_coordinate&15)*2048
                    native_z=result.z-(descriptor.grid_coordinate>>4)*2048
                    if (native_x,native_z)!=(signed16(expected_x),signed16(expected_z)):
                        raise AssertionError(f'XZ track{track_index} seg{segment} vertex{point}: native{native_x,native_z} CPU{expected_x,expected_z}')
                    if result.height!=signed16(heights[point]):
                        raise AssertionError(f'height track{track_index} seg{segment} vertex{point}: native{result.height} CPU{signed16(heights[point])}')
                    counts['horizontal_vertices']+=1;counts['profile_vertices']+=1;vertices+=1
            tracks.append({'track':track_index,'vertices':vertices})
            print(f'PASS track {track_index}: {vertices} original horizontal/profile vertex comparisons',flush=True)
        rng=random.Random(0x5ce68)
        for case in range(1000):
            sample=bytearray(game)
            for offset in (0xd5d8,0xd5dc,0xd5e0):struct.pack_into('>I',sample,offset,rng.randrange(1<<27))
            for offset in (0xd5e4,0xd5e6,0xd5e8,0xd638):struct.pack_into('>H',sample,offset,rng.randrange(65536))
            native=(ctypes.c_uint8*SIZE).from_buffer(sample);camera=Camera()
            mem.w_block(GAME_BASE,bytes(sample));call('camera')
            expected=signed16(mem.r16(GAME_BASE+0xd4fa))
            if lib.scr_scene_camera_from_game(native,SIZE,ctypes.byref(camera)) or camera.height!=expected:
                raise AssertionError(f'camera{case}: native{camera.height} CPU{expected}')
            counts['camera_eye_baseline']+=1
        print('PASS camera: 1000 original eye-height baseline comparisons',flush=True)
        edge_values=(-4096,-129,-1,0,1,127,128,129,255,256,257,4095)
        edge_cases=[(x,y,x1,y1) for x in edge_values for y in (0,1,64,127,128)
                    for x1,y1 in ((0,0),(256,128),(128,64),(x,128-y))]
        edge_cases += [tuple(rng.randrange(-4096,4096) for _ in range(4)) for _ in range(10000)]
        counts['clipped_edge_records']=0
        mem.w_block(GAME_BASE,game)
        for mode in (0,0x80):
            for index,(x0,y0,x1,y1) in enumerate(edge_cases):
                edge=Edge()
                status=lib.scr_scene_build_source_edge(x0,y0,x1,y1,mode,ctypes.byref(edge))
                if status:raise AssertionError(f'native edge rejected mode{mode} case{index} coords{(x0,y0,x1,y1)} status{status}')
                mem.w16(GAME_BASE+0xd8b0,x0&65535);mem.w16(GAME_BASE+0xd8b2,x1&65535)
                mem.w16(GAME_BASE+0xd9f0,y0&65535);mem.w16(GAME_BASE+0xd9f2,y1&65535)
                mem.w8(GAME_BASE+0xd477,mode);mem.w16(GAME_BASE+0x59a48,0)
                mem.w32(GAME_BASE+0x59a44,BASES[4]);mem.w_block(BASES[4],bytes(300))
                call('clipped_edge',d2=2)
                end_pointer=mem.r32(GAME_BASE+0x59a44);length=end_pointer-BASES[4]
                expected=bytes(mem.r_block(BASES[4],length));flags=mem.r8(queue_base)
                native_record=struct.pack('>4H',edge.top_y,edge.bottom_y,edge.start_x,edge.end_x)
                native_record+=struct.pack('>'+'H'*edge.count,*list(edge.samples)[:edge.count])+bytes.fromhex('8000')
                if native_record!=expected or edge.flags!=flags:
                    raise AssertionError(f'edge mode{mode} case{index} coords{(x0,y0,x1,y1)} nativeflags{edge.flags:#x}/cpu{flags:#x} native{native_record.hex()} cpu{expected.hex()}')
                counts['clipped_edge_records']+=1
        print(f'PASS clipped edge: {counts["clipped_edge_records"]} complete source records/flags',flush=True)
        counts['quadrilateral_framebuffers']=0
        for case in range(1000):
            center_x=rng.randrange(32,224);center_y=rng.randrange(16,112)
            points=[(center_x-rng.randrange(1,150),center_y-rng.randrange(1,80)),
                    (center_x+rng.randrange(1,150),center_y-rng.randrange(1,80)),
                    (center_x+rng.randrange(1,150),center_y+rng.randrange(1,80)),
                    (center_x-rng.randrange(1,150),center_y+rng.randrange(1,80))]
            edge_addresses=[]
            for index in range(4):
                a,b=points[index],points[(index+1)%4];address=BASES[4]+index*300
                mem.w16(GAME_BASE+0xd8b0,a[0]&65535);mem.w16(GAME_BASE+0xd8b2,b[0]&65535)
                mem.w16(GAME_BASE+0xd9f0,a[1]&65535);mem.w16(GAME_BASE+0xd9f2,b[1]&65535)
                mem.w8(GAME_BASE+0xd477,0);mem.w16(GAME_BASE+0x59a48,index*4)
                mem.w32(GAME_BASE+0x59a44,address);mem.w_block(address,bytes(300))
                call('clipped_edge',d2=2);edge_addresses.append(address)
            color=case%16;frame_address=0x140000
            mem.w_block(frame_address,bytes(32000));mem.w32(GAME_BASE+0x5be90,frame_address+0x284)
            mem.w8(GAME_BASE+0xd438,0);mem.w8(GAME_BASE+0x57d75,(color<<4)+2)
            mask6=(0xffff0000 if color&1 else 0)|(0xffff if color&2 else 0)
            mask7=(0xffff0000 if color&4 else 0)|(0xffff if color&8 else 0)
            call('quadrilateral',registers={8:edge_addresses[0],9:edge_addresses[1],10:edge_addresses[2],11:edge_addresses[3],6:mask6,7:mask7})
            expected=bytes(mem.r_block(frame_address,32000))
            native=(ctypes.c_uint8*32000)();poly=(ScreenPoint*4)(*(ScreenPoint(*p) for p in points));pixels=ctypes.c_size_t()
            status=lib.scr_scene_fill_source_polygon(native,32000,poly,4,color,ctypes.byref(pixels))
            if status or bytes(native)!=expected:
                differences=[i for i,(a,b) in enumerate(zip(native,expected)) if a!=b]
                raise AssertionError(f'quad{case} points{points} color{color} status{status}: {len(differences)} framebuffer byte differences {[(i,native[i],expected[i]) for i in differences[:12]]}')
            counts['quadrilateral_framebuffers']+=1
        print('PASS source quadrilateral: 1000 complete four-plane framebuffer comparisons',flush=True)
        counts['horizon_framebuffers']=0
        native_game=(ctypes.c_uint8*SIZE).from_buffer_copy(game)
        physics=Physics(native_game,SIZE,6,39)
        for case in range(1000):
            center=rng.randrange(65536);roll=rng.randrange(65536);preview=0x80 if case&1 else 0
            sine,cosine=ctypes.c_uint16(),ctypes.c_uint16()
            if lib.scr_physics_trig(ctypes.byref(physics),roll,0,ctypes.byref(sine)) or lib.scr_physics_trig(ctypes.byref(physics),roll,1,ctypes.byref(cosine)):raise RuntimeError('trig failed')
            mem.w_block(frame_address,bytes(32000));mem.w32(GAME_BASE+0x5be90,frame_address+0x284)
            mem.w16(GAME_BASE+0xd542,center);mem.w8(GAME_BASE+0xd468,preview)
            mem.w16(GAME_BASE+0xdb50,sine.value);mem.w16(GAME_BASE+0xdb52,cosine.value)
            mem.w32(GAME_BASE+0x59a44,BASES[4]);call('horizon')
            expected=bytes(mem.r_block(frame_address,32000));native=(ctypes.c_uint8*32000)()
            status=lib.scr_scene_source_horizon(native,32000,center,sine,cosine,preview)
            if status or bytes(native)!=expected:
                differences=[i for i,(a,b) in enumerate(zip(native,expected)) if a!=b]
                raise AssertionError(f'horizon{case} center{center:#x} roll{roll:#x} preview{preview:#x} status{status}: {len(differences)} differences {[(i,native[i],expected[i]) for i in differences[:8]]}')
            counts['horizon_framebuffers']+=1
        print('PASS source horizon: 1000 complete four-plane framebuffer comparisons',flush=True)
        # Controlled leaf stubs let the original near/far traversal execute
        # without running the incomplete full visibility/drawing pipeline.
        # Only in-memory leaf entry instructions are replaced with RTS; the
        # caller-supplied executable file remains untouched. Callback traces
        # and queue state are compared under identical declared leaf effects.
        def calls_in(address,length):
            start=address-CODE_BASE
            return [struct.unpack_from('>I',code,i+2)[0] for i in range(start,start+length)
                    if code.startswith(bytes.fromhex('4eb9'),i)]
        near_calls=calls_in(addresses['near_queue'],0x90)
        far_calls=calls_in(addresses['far_queue'],0x50)
        opponent_calls=calls_in(near_calls[9],0x30)
        if len(near_calls)<10 or len(far_calls)<2 or not opponent_calls:raise ValueError('queue call pattern changed')
        leaves={near_calls[0]:0,near_calls[1]:1,near_calls[2]:2,near_calls[3]:3,
                near_calls[6]:4,near_calls[7]:5,near_calls[8]:6,opponent_calls[0]:7,
                far_calls[0]:8,far_calls[1]:9}
        for address in leaves:mem.w16(address,0x4e75)
        cpu_trace=[];surface_to_current=False
        def instruction(pc):
            if pc in leaves:
                operation=leaves[pc]
                cpu_trace.append((operation,mem.r16(GAME_BASE+0x59a48),mem.r16(GAME_BASE+0x5b3e6),
                                  mem.r16(GAME_BASE+0x5b3e8),mem.r16(GAME_BASE+0xd512)))
                if operation==4:
                    mem.w16(GAME_BASE+0x5b3e8,mem.r16(GAME_BASE+(0x5b3e6 if surface_to_current else 0x59a48)))
        machine.cpu.set_instr_hook_callback(instruction)
        counts['near_queue_controlled_traces']=0;counts['far_queue_controlled_traces']=0
        for far in (False,True):
            for case in range(1000):
                record_data=bytearray(640)
                for offset in range(0,640,32):record_data[offset+30]=rng.choice((0,0x80))
                records=(ctypes.c_uint8*640).from_buffer(record_data)
                q=Queue(records,640,rng.randrange(3,21)*32,0,0,0,32,0,0,0,0,0)
                q.minimum_offset=rng.randrange(q.queue_offset//32-1)*32
                q.far_offset=rng.randrange(1,q.queue_offset//32)*32
                q.opponent_offset=rng.choice((0xffff,rng.randrange(20)*32))
                q.road_center=rng.randrange(65536);q.order_mode=rng.choice((0,1,0x80))
                q.race_timer=rng.choice((0,0x80));q.opponent_relative=rng.choice((0,1,0x80,0xff))
                surface_to_current=bool(case&1);cpu_trace.clear();native_trace=[]
                for offset,value in ((0x59a48,q.queue_offset),(0xd51e,q.minimum_offset),
                    (0x5b3e6,q.current_offset),(0x5b3e8,q.barrier_offset),(0x5ac2c,q.far_offset),
                    (0xd512,q.opponent_offset),(0xd55a,q.road_center)):mem.w16(GAME_BASE+offset,value)
                for offset,value in ((0xd49a,q.order_mode),(0xd4df,q.race_timer),(0x49569,q.opponent_relative)):mem.w8(GAME_BASE+offset,value)
                mem.w_block(queue_base,bytes(record_data));call('far_queue' if far else 'near_queue')
                def callback(queue,operation,user):
                    state=queue.contents
                    native_trace.append((operation,state.queue_offset,state.current_offset,state.barrier_offset,state.opponent_offset))
                    if operation==4:state.barrier_offset=state.current_offset if surface_to_current else state.queue_offset
                    return 0
                native_callback=DrawCallback(callback)
                status=(lib.scr_scene_source_far if far else lib.scr_scene_source_near)(ctypes.byref(q),native_callback,None)
                expected=(mem.r16(GAME_BASE+0x59a48),mem.r16(GAME_BASE+0x5b3e6),mem.r16(GAME_BASE+0x5b3e8),mem.r16(GAME_BASE+0xd512))
                actual=(q.queue_offset,q.current_offset,q.barrier_offset,q.opponent_offset)
                if status or native_trace!=cpu_trace or actual!=expected:
                    raise AssertionError(f'queue far={far} case={case} status{status} native{actual} CPU{expected} trace{native_trace[:12]} CPUtrace{cpu_trace[:12]}')
                counts['far_queue_controlled_traces' if far else 'near_queue_controlled_traces']+=1
        machine.cpu.set_instr_hook_callback(None)
        print('PASS near/far queues: 2000 controlled leaf-call traces and final states',flush=True)
    finally:machine.traps.free(trap);machine.cleanup()
    report={'oracle':'machine68k 0.5.1 / Musashi68000; recovered supplied PAL executable',
            'hunk_sha256':hashlib.sha256(hunk).hexdigest(),'game_data_sha256':hashlib.sha256(game).hexdigest(),
            'native_library_sha256':hashlib.sha256(args.native_library.read_bytes()).hexdigest(),
            'routine_addresses':{name:hex(value) for name,value in addresses.items()},
            'passed_cases':counts,'total_cases':sum(counts.values()),'tracks':tracks,
            'comparison':'All original road vertices/heights, eye baseline, clipped edge records/flags, isolated quadrilateral and horizon framebuffers; controlled queue traces',
            'queue_validation_scope':'In-memory RTS stubs replace drawing leaves; original near/far dispatcher and opponent gates execute under matching declared leaf effects. Input HUNK file unchanged.',
            'queue_stub_addresses':{hex(address):operation for address,operation in leaves.items()},
            'limitations':['Native near-plane and coarse mesh painter ordering remain replacements; full source visibility/edge-list assembly and some drawing leaves are missing',
                           'Queue traces use controlled leaf stubs, not complete original rendering',
                           'No complete gameplay frame comparison','No AROS PPC64 execution']}
    if args.output:args.output.write_text(json.dumps(report,indent=2)+'\n')


if __name__=='__main__':main()
