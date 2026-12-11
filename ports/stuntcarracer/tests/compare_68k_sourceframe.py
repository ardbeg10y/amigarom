"""Compare complete source gameplay queues and rendered planar scene.

Only traps at the declared end boundaries are inserted; no called source
drawing, projection, visibility, horizon or mountain routine is substituted.
The comparison stops before collision/cockpit/UI tail and networking is off.
"""
import argparse,ctypes as C,hashlib,json,random,struct
from pathlib import Path
from compare_68k_physics import BASES,CODE_BASE,GAME_BASE,SIZE,Physics,load_hunks
from compare_68k_track import Track,absolute,unique
from compare_68k_visibility import Visibility,EDGE_BASE,EDGE_STORAGE,QUEUE_SIZE

def main():
    from machine68k import Machine,CPUType
    p=argparse.ArgumentParser(description=__doc__)
    for name in ('hunk','game_data','native_library'):p.add_argument(name,type=Path)
    p.add_argument('--cases',type=int,default=32);p.add_argument('--output',type=Path)
    a=p.parse_args();hunk=a.hunk.read_bytes();game=a.game_data.read_bytes();segments=load_hunks(hunk);code=segments[0]
    entry=unique(code,bytes.fromhex('103c0080')+absolute('13c0',0xd514)+absolute('13c0',0xd516)+absolute('13f9',0xd41c)+struct.pack('>I',GAME_BASE+0xd485))
    horizon=unique(code,bytes.fromhex('303c0500')+absolute('33c0',0xd8b6))
    horizon_call=code.index(bytes.fromhex('4eb9')+struct.pack('>I',horizon),entry-CODE_BASE)
    producer_boundary=CODE_BASE+code.rfind(absolute('4a39',0x4953c),entry-CODE_BASE,horizon_call)
    # The next raceStartTimer check follows renderTrackNear and begins the
    # collision/overlay tail excluded by the native scene API.
    frame_boundary=CODE_BASE+code.index(absolute('4a39',0xd4df),horizon_call)
    clipped=unique(code,absolute('33fc0000',0x581a6)+absolute('33fcffff',0x581a2))-6
    queue_address=struct.unpack_from('>I',code,clipped-CODE_BASE+2)[0]
    clear=unique(code,bytes.fromhex('227c')+struct.pack('>I',queue_address)+bytes.fromhex('2649203c80000000')+bytes.fromhex('26c0')*7)-6
    edge_address=struct.unpack_from('>I',code,clear-CODE_BASE+2)[0]
    opponent_sites=[i for i in range(len(code)) if code.startswith(absolute('4a39',0xd4b8),i) and code[i+10:i+16]==absolute('3039',0xd538)]
    if len(opponent_sites)!=1:raise ValueError('opponent signature changed')
    opponent_entry=CODE_BASE+opponent_sites[0]
    sites=[i for i in range(len(code)-10) if code[i:i+2]==bytes.fromhex('23fc') and code[i+6:i+10]==struct.pack('>I',GAME_BASE+0x57a02)]
    if len(sites)!=1:raise ValueError('geometry signature changed')
    geometry_address=struct.unpack_from('>I',code,sites[0]+2)[0]
    ptrsite=next(i for i in range(sites[0],sites[0]+100) if code[i:i+2]==bytes.fromhex('207c'))
    pointers_address=struct.unpack_from('>I',code,ptrsite+2)[0];render_address=pointers_address+0x140
    lib=C.CDLL(str(a.native_library.resolve()));p8=C.POINTER(C.c_uint8);vp=C.POINTER(Visibility);tp=C.POINTER(Track)
    lib.scr_practice_create.argtypes=[p8,C.c_size_t,C.c_uint,C.c_int,C.POINTER(C.c_int)];lib.scr_practice_create.restype=C.c_void_p
    lib.scr_practice_state.argtypes=[C.c_void_p];lib.scr_practice_state.restype=p8;lib.scr_practice_destroy.argtypes=[C.c_void_p]
    lib.scr_track_init.argtypes=[tp,p8,C.c_size_t];lib.scr_visibility_init.argtypes=[vp,p8,C.c_size_t]
    lib.scr_farview_generate.argtypes=[vp,tp];lib.scr_visibility_prepare.argtypes=[vp]
    lib.scr_physics_trig.argtypes=[C.POINTER(Physics),C.c_uint16,C.c_int,C.POINTER(C.c_uint16)]
    lib.scr_sourceframe_produce.argtypes=[vp,tp];lib.scr_sourceframe_render.argtypes=[vp,tp,p8,C.c_size_t,C.POINTER(C.c_size_t)]
    m=Machine(CPUType.M68000,2048);mem,cpu=m.mem,m.cpu
    for base,data in zip(BASES,segments):mem.w_block(base,bytes(data))
    mem.w32(0,0x1f0000);mem.w32(4,CODE_BASE);cpu.execute(cpu.pulse_reset())
    end=m.create_execute_end('declared source frame boundary');trap=m.traps.alloc(lambda op,pc:end)
    rng=random.Random(0x50f64);counts={'producer':0,'complete_scene_pixels':0};summaries=[];fixtures=[];fixture_hashes=[];final_differences=set();opponent_calls=[0]
    def instruction(pc):
        if pc==opponent_entry:opponent_calls[0]+=1
    cpu.set_instr_hook_callback(instruction)
    original=(C.c_uint8*SIZE).from_buffer_copy(game)
    try:
        for track_id in range(8):
            status=C.c_int();loop=lib.scr_practice_create(original,SIZE,track_id,0,C.byref(status))
            if not loop:raise RuntimeError(f'practice fixture track{track_id} status{status.value}')
            snapshot=bytes(C.string_at(lib.scr_practice_state(loop),SIZE));lib.scr_practice_destroy(loop)
            fixture_hashes.append(hashlib.sha256(snapshot).hexdigest())
            sample=bytearray(snapshot);native=(C.c_uint8*SIZE).from_buffer(sample);v=Visibility();track=Track()
            lib.scr_track_init(C.byref(track),native,SIZE);lib.scr_visibility_init(C.byref(v),native,SIZE)
            if lib.scr_farview_generate(C.byref(v),C.byref(track)):raise RuntimeError('geometry fixture')
            sample[0xd3f8:0xd6d0]=snapshot[0xd3f8:0xd6d0]
            fixtures.append((bytes(sample),bytes(v.segment_geometry),list(v.segment_data)))
        for stage,boundary in [('producer',producer_boundary),('complete_scene_pixels',frame_boundary)]:
            source_instruction=bytes(mem.r_block(boundary,2));mem.w16(boundary,0xa000|trap)
            for case in range(a.cases):
                track_id=case%8;baseline,geometry,pointers=fixtures[track_id];sample=bytearray(baseline)
                native=(C.c_uint8*SIZE).from_buffer(sample);v=Visibility();track=Track()
                lib.scr_track_init(C.byref(track),native,SIZE);lib.scr_visibility_init(C.byref(v),native,SIZE)
                v.segment_geometry[:]=geometry;v.segment_data[:]=pointers
                # Fixed real spawn states for the first eight cases; subsequent
                # cases vary camera yaw/roll through their original preparation.
                if case>=8:
                    yaw=(struct.unpack_from('>H',sample,0xd5e6)[0]+rng.randrange(-8192,8193))&65535
                    struct.pack_into('>H',sample,0xd5e6,yaw)
                    struct.pack_into('>H',sample,0xd542,rng.randrange(-4096,4097)&65535)
                    physics=Physics(native,SIZE,6,39);roll=rng.randrange(-2048,2049)&65535
                    sine,cosine=C.c_uint16(),C.c_uint16()
                    lib.scr_physics_trig(C.byref(physics),roll,0,C.byref(sine));lib.scr_physics_trig(C.byref(physics),roll,1,C.byref(cosine))
                    struct.pack_into('>H',sample,0xdb50,sine.value);struct.pack_into('>H',sample,0xdb52,cosine.value)
                    if case%3==0:
                        sample[0xe322]=0x80;sample[0xd4a6]=sample[0xd41c];sample[0xd4b8]=0
                        struct.pack_into('>H',sample,0xd538,1000);struct.pack_into('>H',sample,0xd4ec,128)
                        for offset in (0xd864,0xd866,0xd868,0xd86a):struct.pack_into('>H',sample,offset,100)
                        struct.pack_into('>hhh',sample,0xd686,20,40,60)
                        for pair,dx,dz in ((10,-20,-30),(14,20,-30),(16,-20,30),(20,20,30)):
                            struct.pack_into('>h',sample,0xd68e+pair,dx);struct.pack_into('>H',sample,0xd6ae+pair,1500+dz)
                if lib.scr_visibility_prepare(C.byref(v)):raise RuntimeError('camera prepare')
                struct.pack_into('>I',sample,0x5be90,0x140284)
                before=bytearray(sample);mem.w_block(GAME_BASE,bytes(before))
                mem.w32(GAME_BASE+0x59a44,edge_address)
                mem.w32(GAME_BASE+0x57a02,geometry_address+struct.unpack_from('>I',sample,0x57a02)[0]-0x20000)
                mem.w_block(geometry_address,geometry);mem.w_block(render_address,bytes(v.render_buffer))
                for i,value in enumerate(pointers):mem.w32(pointers_address+i*4,geometry_address+value)
                mem.w_block(queue_address,bytes(v.queue));mem.w_block(edge_address,bytes(v.edges))
                picture=bytearray(rng.randbytes(32000));frame=(C.c_uint8*32000).from_buffer(picture);mem.w_block(0x140000,bytes(picture))
                for reg in range(16):cpu.w_reg(reg,0)
                cpu.w_sr(0x2000);cpu.w_sp(0x1f0000);cpu.w_pc(entry)
                result=m.execute(100000000)
                if result.result is not end:raise RuntimeError(f'{stage} case{case} did not reach boundary pc{cpu.r_pc():#x}')
                if stage=='producer':status=lib.scr_sourceframe_produce(C.byref(v),C.byref(track))
                else:status=lib.scr_sourceframe_render(C.byref(v),C.byref(track),frame,32000,None)
                if status:raise RuntimeError(f'{stage} case{case} native status{status}')
                expected=bytearray(mem.r_block(GAME_BASE,SIZE));used=mem.r32(GAME_BASE+0x59a44)-edge_address
                struct.pack_into('>I',expected,0x59a44,EDGE_BASE+used)
                struct.pack_into('>I',expected,0x57a02,0x20000+mem.r32(GAME_BASE+0x57a02)-geometry_address)
                cpu_queue=bytearray(mem.r_block(queue_address,QUEUE_SIZE))
                for offset in range(0,QUEUE_SIZE,4):
                    raw=struct.unpack_from('>I',cpu_queue,offset)[0];ptr=raw&0xffffff
                    if edge_address<=ptr<edge_address+EDGE_STORAGE:struct.pack_into('>I',cpu_queue,offset,raw&0xff000000|EDGE_BASE+ptr-edge_address)
                if bytes(v.queue)!=cpu_queue:raise AssertionError(f'{stage} case{case} queue')
                if stage=='producer':
                    differences=[(hex(i),x,y) for i,(x,y) in enumerate(zip(sample,expected)) if x!=y]
                    if differences:raise AssertionError(f'producer case{case} game{differences[:20]}')
                    if v.edge_used!=used or bytes(v.edges[:used])!=mem.r_block(edge_address,used):raise AssertionError(f'producer case{case} edges{v.edge_used}/{used}')
                    if bytes(v.render_buffer)!=mem.r_block(render_address,128):raise AssertionError('producer render metadata')
                else:
                    final_differences.update(i for i,(x,y) in enumerate(zip(sample,expected)) if x!=y)
                    expected_picture=mem.r_block(0x140000,32000)
                    if picture!=expected_picture:
                        differences=[(i,x,y) for i,(x,y) in enumerate(zip(picture,expected_picture)) if x!=y]
                        raise AssertionError(f'frame case{case} track{track_id} used{v.edge_used}/{used}: {len(differences)} pixelbytes {differences[:20]}')
                    if v.edge_used!=used or bytes(v.edges[:used])!=mem.r_block(edge_address,used):
                        differences=[(i,x,y) for i,(x,y) in enumerate(zip(v.edges,mem.r_block(edge_address,EDGE_STORAGE))) if x!=y]
                        raise AssertionError(f'frame case{case}: source edgepool {v.edge_used}/{used} differences{differences[:12]}')
                    if case<8:summaries.append({'track':track_id,'frame_sha256':hashlib.sha256(picture).hexdigest(),'native_edge_bytes':v.edge_used,'original_edge_bytes':used})
                counts[stage]+=1
            mem.w_block(boundary,source_instruction)
            print(f'PASS sourceframe {stage}: {a.cases} complete calls',flush=True)
    finally:cpu.set_instr_hook_callback(None);m.traps.free(trap);m.cleanup()
    report={'oracle':'supplied recovered68000 code / machine68k0.5.1; end-boundary traps only; no called leaf stubs',
        'hunk_sha256':hashlib.sha256(hunk).hexdigest(),'game_data_sha256':hashlib.sha256(game).hexdigest(),
        'native_library_sha256':hashlib.sha256(a.native_library.read_bytes()).hexdigest(),
        'spawn_fixture_origin':'current native practice constructor; identical bytes supplied to original CPU and native calls',
        'spawn_fixture_sha256_by_track':fixture_hashes,
        'entry':hex(entry),'producer_boundary':hex(producer_boundary),'frame_boundary':hex(frame_boundary),
        'passed_cases':counts,'total_cases':sum(counts.values()),'frames':summaries,
        'original_opponent_render_calls':opponent_calls[0],
        'final_scene_game_offsets_not_asserted':[hex(i) for i in sorted(final_differences)],
        'comparison':'All game/queue/usededge/render metadata bytes at producer boundary; all32000 planarbytes plus fullqueue and usededge bytes at scene boundary',
        'limitations':['Native prepared spawn state supplied identically to both implementations','Collision, cockpit/UI tail and networking excluded','No AROS PPC64 execution']}
    if a.output:a.output.write_text(json.dumps(report,indent=2)+'\n')

if __name__=='__main__':main()
