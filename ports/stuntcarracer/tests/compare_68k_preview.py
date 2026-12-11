"""Compare complete original four-view track preview frames without drawing stubs.

Only the original palette fade/wait leaf is replaced by RTS. Prepared expanded
track state is supplied identically to both implementations. The palette,
background/header preparation and host input are separate constructor tests.
"""
import argparse,ctypes as C,hashlib,json,struct
from pathlib import Path
from compare_68k_physics import BASES,CODE_BASE,GAME_BASE,SIZE,load_hunks
from compare_68k_track import Track,absolute,unique
from compare_68k_visibility import Visibility,EDGE_BASE,EDGE_STORAGE,QUEUE_SIZE

def main():
    from machine68k import Machine,CPUType
    p=argparse.ArgumentParser(description=__doc__)
    for name in ('hunk','game_data','native_library'):p.add_argument(name,type=Path)
    p.add_argument('--output',type=Path);args=p.parse_args()
    hunk=args.hunk.read_bytes();game=args.game_data.read_bytes();segments=load_hunks(hunk);code=segments[0]
    entry=unique(code,absolute('33fc0060',0xd51e)+absolute('13fc0080',0xd468))
    start=entry-CODE_BASE;end=start+code[start:start+180].index(bytes.fromhex('4e75'))+2
    calls=[struct.unpack_from('>I',code,i+2)[0] for i in range(start,end-5,2) if code[i:i+2]==bytes.fromhex('4eb9')]
    if len(calls)!=4:raise ValueError(f'preview callee layout changed {calls}')
    palette=calls[2]
    clipped=unique(code,absolute('33fc0000',0x581a6)+absolute('33fcffff',0x581a2))-6
    queue_address=struct.unpack_from('>I',code,clipped-CODE_BASE+2)[0]
    clear=unique(code,bytes.fromhex('227c')+struct.pack('>I',queue_address)+bytes.fromhex('2649203c80000000')+bytes.fromhex('26c0')*7)-6
    edge_address=struct.unpack_from('>I',code,clear-CODE_BASE+2)[0]
    sites=[i for i in range(len(code)-10) if code[i:i+2]==bytes.fromhex('23fc') and code[i+6:i+10]==struct.pack('>I',GAME_BASE+0x57a02)]
    if len(sites)!=1:raise ValueError('geometry signature changed')
    geometry_address=struct.unpack_from('>I',code,sites[0]+2)[0]
    ptrsite=next(i for i in range(sites[0],sites[0]+100) if code[i:i+2]==bytes.fromhex('207c'))
    pointers_address=struct.unpack_from('>I',code,ptrsite+2)[0];render_address=pointers_address+0x140
    lib=C.CDLL(str(args.native_library.resolve()));p8=C.POINTER(C.c_uint8)
    lib.scr_preview_create.argtypes=[p8,C.c_size_t,C.c_uint,C.POINTER(C.c_int)];lib.scr_preview_create.restype=C.c_void_p
    lib.scr_preview_destroy.argtypes=[C.c_void_p]
    for name in ['state','planar','background']:
        getattr(lib,'scr_preview_'+name).argtypes=[C.c_void_p];getattr(lib,'scr_preview_'+name).restype=p8
    lib.scr_preview_visibility.argtypes=[C.c_void_p];lib.scr_preview_visibility.restype=C.POINTER(Visibility)
    lib.scr_preview_frame.argtypes=[C.POINTER(Visibility),C.POINTER(Track),p8,C.c_size_t,p8,C.c_size_t]
    lib.scr_track_init.argtypes=[C.POINTER(Track),p8,C.c_size_t]
    machine=Machine(CPUType.M68000,2048);mem,cpu=machine.mem,machine.cpu
    for base,data in zip(BASES,segments):mem.w_block(base,bytes(data))
    mem.w16(palette,0x4e75);mem.w32(0,0x1f0000);mem.w32(4,CODE_BASE);cpu.execute(cpu.pulse_reset())
    returned=machine.create_execute_end('original preview returned');trap=machine.traps.alloc(lambda op,pc:returned);mem.w16(0x1000,0xa000|trap)
    original=(C.c_uint8*SIZE).from_buffer_copy(game);original[0x50479]=11
    frames=[];differences=set();count=0
    try:
        for fixture in range(16):
            track_id=fixture%8;context=0 if fixture<8 else 11;original[0xe2d0]=context
            status=C.c_int();preview=lib.scr_preview_create(original,SIZE,track_id,C.byref(status))
            if not preview:raise RuntimeError(f'preview constructor track{track_id}: {status.value}')
            try:
                baseline=bytes(C.string_at(lib.scr_preview_state(preview),SIZE))
                vbase=bytes(C.string_at(lib.scr_preview_visibility(preview),C.sizeof(Visibility)))
                background=bytes(C.string_at(lib.scr_preview_background(preview),32000))
                initial=bytes(C.string_at(lib.scr_preview_planar(preview),32000))
            finally:lib.scr_preview_destroy(preview)
            for angle in range(4):
                sample=bytearray(baseline);sample[0xd457]=angle
                v=Visibility.from_buffer_copy(vbase);native=(C.c_uint8*SIZE).from_buffer(sample);v.data=native
                track=Track();lib.scr_track_init(C.byref(track),native,SIZE)
                picture=bytearray(initial);pixels=(C.c_uint8*32000).from_buffer(picture);bg=(C.c_uint8*32000).from_buffer_copy(background)
                struct.pack_into('>I',sample,0x5be84,0x130000);struct.pack_into('>I',sample,0x5be88,0x140000)
                struct.pack_into('>I',sample,0x5be8c,0x140000);struct.pack_into('>I',sample,0x5be90,0x140284)
                source=bytearray(sample)
                struct.pack_into('>I',source,0x59a44,edge_address+v.edge_used)
                struct.pack_into('>I',source,0x57a02,geometry_address+struct.unpack_from('>I',sample,0x57a02)[0]-0x20000)
                mem.w_block(GAME_BASE,bytes(source));mem.w_block(0x130000,background);mem.w_block(0x140000,initial)
                mem.w_block(geometry_address,bytes(v.segment_geometry));mem.w_block(render_address,bytes(v.render_buffer));mem.w_block(edge_address,bytes(v.edges))
                for i,value in enumerate(v.segment_data):mem.w32(pointers_address+i*4,geometry_address+value)
                queue=bytearray(v.queue)
                for offset in range(0,QUEUE_SIZE,4):
                    raw=struct.unpack_from('>I',queue,offset)[0];ptr=raw&0xffffff
                    if EDGE_BASE<=ptr<EDGE_BASE+EDGE_STORAGE:struct.pack_into('>I',queue,offset,raw&0xff000000|edge_address+ptr-EDGE_BASE)
                mem.w_block(queue_address,bytes(queue))
                for register in range(16):cpu.w_reg(register,0)
                cpu.w_sr(0x2000);cpu.w_sp(0x1f0000);mem.w32(0x1f0000,0x1000);cpu.w_pc(entry)
                result=machine.execute(200000000)
                if result.result is not returned:raise RuntimeError(f'original preview track{track_id} angle{angle} did not return pc{cpu.r_pc():#x}')
                status=lib.scr_preview_frame(C.byref(v),C.byref(track),bg,32000,pixels,32000)
                if status:raise RuntimeError(f'native preview track{track_id} angle{angle}: {status}')
                expected_pixels=mem.r_block(0x140000,32000)
                if picture!=expected_pixels:
                    diff=[(hex(i),x,y) for i,(x,y) in enumerate(zip(picture,expected_pixels)) if x!=y]
                    raise AssertionError(f'preview track{track_id} angle{angle}: {len(diff)} pixel bytes {diff[:15]}')
                expected=bytearray(mem.r_block(GAME_BASE,SIZE));used=mem.r32(GAME_BASE+0x59a44)-edge_address
                struct.pack_into('>I',expected,0x59a44,EDGE_BASE+used)
                struct.pack_into('>I',expected,0x57a02,0x20000+mem.r32(GAME_BASE+0x57a02)-geometry_address)
                differences.update(i for i,(x,y) in enumerate(zip(sample,expected)) if x!=y)
                cpu_queue=bytearray(mem.r_block(queue_address,QUEUE_SIZE))
                for offset in range(0,QUEUE_SIZE,4):
                    raw=struct.unpack_from('>I',cpu_queue,offset)[0];ptr=raw&0xffffff
                    if edge_address<=ptr<edge_address+EDGE_STORAGE:struct.pack_into('>I',cpu_queue,offset,raw&0xff000000|EDGE_BASE+ptr-edge_address)
                if bytes(v.queue)!=cpu_queue:raise AssertionError(f'preview track{track_id} angle{angle}: queue differs')
                if v.edge_used!=used or bytes(v.edges[:used])!=mem.r_block(edge_address,used):raise AssertionError(f'preview track{track_id} angle{angle}: edge pool differs {v.edge_used}/{used}')
                frames.append({'track':track_id,'context':context,'angle':angle,'planar_sha256':hashlib.sha256(picture).hexdigest(),'edge_bytes':used});count+=1
            print(f'PASS preview track{track_id} context{context}: all four full original/native frames, queue and used edge pool',flush=True)
    finally:machine.traps.free(trap);machine.cleanup()
    report={'oracle':'machine68k/Musashi original PAL renderTrackPreview through full grid and all scene drawing leaves',
        'hunk_sha256':hashlib.sha256(hunk).hexdigest(),'game_data_sha256':hashlib.sha256(game).hexdigest(),
        'native_library_sha256':hashlib.sha256(args.native_library.read_bytes()).hexdigest(),'entry':hex(entry),'palette_wait_stub':hex(palette),
        'passed_frames':count,'frames':frames,'comparison':'All 32000 planar bytes, full normalized queue, complete used edge pool',
        'final_raster_private_game_offsets_not_asserted':[hex(i) for i in sorted(differences)],
        'limitations':['Identical native-prepared expanded track/camera fixture supplied to both implementations',
                       'Original palette/wait leaf replaced by RTS; no drawing, projection, grid, segment or raster leaf stubs',
                       'Original constructor/header/image decoding and host key edges have separate native tests',
                       'Final raster-private game scratch representation differs; full final game-state equality not claimed',
                       'No AROS/PPC64 execution by this oracle']}
    if args.output:args.output.write_text(json.dumps(report,indent=2)+'\n')
if __name__=='__main__':main()
