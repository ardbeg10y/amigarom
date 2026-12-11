"""Compare complete original far-geometry generation and perspective producer.
All recovered instructions execute; BSS pointers normalize to explicit offsets.
"""
import argparse,ctypes,hashlib,json,random,struct
from pathlib import Path
from compare_68k_physics import BASES,CODE_BASE,GAME_BASE,SIZE,Physics,load_hunks
from compare_68k_track import Track,absolute,unique
from compare_68k_visibility import Visibility

GEOMETRY_BASE=0x20000
def main():
    from machine68k import CPUType,Machine
    p=argparse.ArgumentParser(description=__doc__)
    for name in ('hunk','game_data','native_library'):p.add_argument(name,type=Path)
    p.add_argument('--cases',type=int,default=1000);p.add_argument('--output',type=Path);args=p.parse_args()
    hunk,game=args.hunk.read_bytes(),args.game_data.read_bytes()
    if len(game)!=SIZE:raise ValueError('wrong game size')
    segments=load_hunks(hunk);code=segments[0]
    sites=[i for i in range(len(code)-10) if code[i:i+2]==bytes.fromhex('23fc') and code[i+6:i+10]==struct.pack('>I',GAME_BASE+0x57a02)]
    if len(sites)!=1:raise ValueError(f'generator signature mismatch {sites}')
    offset=sites[0];generate=CODE_BASE+offset-6;geometry_address,=struct.unpack_from('>I',code,offset+2)
    initialize_depth,=struct.unpack_from('>I',code,offset-4)
    ptrsite=next(i for i in range(offset,offset+100) if code[i:i+2]==bytes.fromhex('207c'))
    pointers_address,=struct.unpack_from('>I',code,ptrsite+2)
    render_address=pointers_address+0x140
    transform=unique(code,bytes.fromhex('4240')+absolute('1039',0xd485)+bytes.fromhex('207c')+struct.pack('>I',pointers_address)+bytes.fromhex('e5402c700000323c0004'))
    lib=ctypes.CDLL(str(args.native_library.resolve()));p8=ctypes.POINTER(ctypes.c_uint8);vp=ctypes.POINTER(Visibility);tp=ctypes.POINTER(Track)
    lib.scr_track_init.argtypes=[tp,p8,ctypes.c_size_t];lib.scr_track_expand.argtypes=[tp,ctypes.c_uint]
    lib.scr_visibility_init.argtypes=[vp,p8,ctypes.c_size_t];lib.scr_visibility_camera.argtypes=[vp]
    lib.scr_farview_generate.argtypes=[vp,tp];lib.scr_farview_transform.argtypes=[vp]
    lib.scr_farview_initialize_depth.argtypes=[vp]
    lib.scr_physics_init.argtypes=[ctypes.POINTER(Physics),p8,ctypes.c_size_t,ctypes.c_int];lib.scr_physics_run.argtypes=[ctypes.POINTER(Physics),ctypes.c_int]
    machine=Machine(CPUType.M68000,2048);mem,cpu=machine.mem,machine.cpu
    for base,segment in zip(BASES,segments):mem.w_block(base,bytes(segment))
    mem.w32(0,0x1f0000);mem.w32(4,CODE_BASE);cpu.execute(cpu.pulse_reset())
    end=machine.create_execute_end('far producer returned');trap=machine.traps.alloc(lambda op,pc:end);mem.w16(0x1000,0xa000|trap)
    mem.w32(GAME_BASE+SIZE+16,GAME_BASE+0x109a2);mem.w32(GAME_BASE+SIZE+20,GAME_BASE+0x10882)
    def call(address,cycles=10000000):
        for reg in range(16):cpu.w_reg(reg,0)
        cpu.w_sr(0x2000);cpu.w_sp(0x1f0000);mem.w32(0x1f0000,0x1000);cpu.w_pc(address)
        result=machine.execute(cycles)
        if result.result is not end:raise RuntimeError(f'original did not return {cpu.r_pc():#x}')
    def check_game(sample,description,pointer=True):
        expected=bytearray(mem.r_block(GAME_BASE,SIZE))
        if pointer:
            value,=struct.unpack_from('>I',expected,0x57a02)
            struct.pack_into('>I',expected,0x57a02,GEOMETRY_BASE+value-geometry_address)
        if sample!=expected:
            diff=[(hex(i),v,expected[i]) for i,v in enumerate(sample) if v!=expected[i]]
            raise AssertionError(f'{description}: game{diff[:16]}')
    def source_geometry(v):
        mem.w_block(geometry_address,bytes(v.segment_geometry));mem.w_block(render_address,bytes(v.render_buffer))
        for i,value in enumerate(v.segment_data):mem.w32(pointers_address+i*4,geometry_address+value)
    rng=random.Random(0xfa6a64);baselines=[];counts={'initialize_depth':0,'generate':0,'transform':0};summary=[]
    try:
        for track_id in range(8):
            for mode in range(4):
                sample=bytearray(game);sample[0xd3f8:0xe338]=bytes(0xe338-0xd3f8)
                sample[0xe333]=track_id;sample[0xe2d0]=0x80 if mode&1 else 0;sample[0x50476]=mode>>1;sample[0xe335]=mode>>1
                native=(ctypes.c_uint8*SIZE).from_buffer(sample);track=Track();v=Visibility()
                if lib.scr_track_init(ctypes.byref(track),native,SIZE) or lib.scr_track_expand(ctypes.byref(track),track_id):raise RuntimeError('track expand')
                if lib.scr_visibility_init(ctypes.byref(v),native,SIZE):raise RuntimeError('visibility init')
                mem.w_block(GAME_BASE,bytes(sample));call(initialize_depth)
                if lib.scr_farview_initialize_depth(ctypes.byref(v)):raise RuntimeError('depth init')
                check_game(sample,'depth',pointer=False);counts['initialize_depth']+=1
                mem.w_block(GAME_BASE,bytes(sample));mem.w_block(geometry_address,bytes(0x4b0));mem.w_block(pointers_address,bytes(0x140))
                call(generate)
                status=lib.scr_farview_generate(ctypes.byref(v),ctypes.byref(track))
                if status:raise AssertionError(f'generate track{track_id}mode{mode} status{status}')
                check_game(sample,f'generate track{track_id}mode{mode}')
                used=mem.r32(GAME_BASE+0x57a02)-geometry_address
                if bytes(v.segment_geometry)!=mem.r_block(geometry_address,0x4b0):
                    differences=[(i,value,mem.r8(geometry_address+i)) for i,value in enumerate(v.segment_geometry) if value!=mem.r8(geometry_address+i)]
                    raise AssertionError(f'geometry track{track_id}mode{mode}: {differences[:12]}')
                for i in range(sample[0xe31a]):
                    if v.segment_data[i]!=mem.r32(pointers_address+i*4)-geometry_address:raise AssertionError(f'pointer{i}')
                counts['generate']+=1
                if mode==0:
                    baselines.append((bytes(sample),bytes(v.segment_geometry),list(v.segment_data)))
                    summary.append({'track':track_id,'segments':sample[0xe31a],'bytes':used,'records':used//14})
            print(f'PASS generator track{track_id}: all4 modes full game/geometry/pointers',flush=True)
        for index in range(args.cases):
            baseline,geometry,pointers=baselines[index%8];sample=bytearray(baseline)
            native=(ctypes.c_uint8*SIZE).from_buffer(sample);v=Visibility();physics=Physics()
            lib.scr_visibility_init(ctypes.byref(v),native,SIZE);v.segment_geometry[:]=geometry;v.segment_data[:]=pointers
            segment=index%sample[0xe31a];sample[0xd485]=segment
            coordinate=sample[0xde88+segment]
            struct.pack_into('>I',sample,0xd5d8,((coordinate&15)*2048+1024)<<12)
            struct.pack_into('>I',sample,0xd5e0,((coordinate>>4)*2048+1024)<<12)
            struct.pack_into('>I',sample,0xd5dc,rng.randrange(0x100000,0x400001))
            for offset,value in ((0xd5e4,(index*17)%2048-1024),(0xd5e6,index*997&65535),(0xd5e8,(index*31)%1024-512)):
                struct.pack_into('>H',sample,offset,value&65535)
            if lib.scr_physics_init(ctypes.byref(physics),native,SIZE,0) or lib.scr_physics_run(ctypes.byref(physics),5):raise RuntimeError('matrix')
            if lib.scr_visibility_camera(ctypes.byref(v)):raise RuntimeError('camera')
            sample[0xd4d1]=(0,2,128,130)[index%4]
            struct.pack_into('>HH',sample,0x579fc,rng.randrange(65536),rng.randrange(65536))
            source=bytearray(sample);used,=struct.unpack_from('>I',sample,0x57a02)
            struct.pack_into('>I',source,0x57a02,geometry_address+used-GEOMETRY_BASE)
            mem.w_block(GAME_BASE,bytes(source));source_geometry(v);call(transform)
            status=lib.scr_farview_transform(ctypes.byref(v))
            if status:raise AssertionError(f'transform case{index}track{index%8}seg{segment} status{status}')
            check_game(sample,f'transform case{index}track{index%8}seg{segment}')
            if bytes(v.render_buffer)!=mem.r_block(render_address,128):raise AssertionError('render buffer differs')
            if bytes(v.segment_geometry)!=geometry:raise AssertionError('immutable geometry modified')
            counts['transform']+=1
        print(f"PASS transform: {counts['transform']} no-stub complete game/render-buffer comparisons",flush=True)
    finally:machine.traps.free(trap);machine.cleanup()
    report={'oracle':'machine68k0.5.1/Musashi68000; supplied PAL HUNK; no leaf stubs',
            'hunk_sha256':hashlib.sha256(hunk).hexdigest(),'game_data_sha256':hashlib.sha256(game).hexdigest(),
            'native_library_sha256':hashlib.sha256(args.native_library.read_bytes()).hexdigest(),
            'routine_addresses':{'initialize_depth':hex(initialize_depth),'generate':hex(generate),'transform':hex(transform)},
            'source_bss':{'geometry':hex(geometry_address),'pointers':hex(pointers_address),'render_buffer':hex(render_address)},
            'passed_cases':counts,'total_cases':sum(counts.values()),'tracks':summary,
            'comparison':'all408540 game bytes with geometry-write pointer relocated; full1200 geometry bytes, all active segment offsets, full128 render bytes',
            'limitations':['No AROS/PPC64 execution','Real all8 expanded tracks; bounded camera states rather than complete frame trace']}
    if args.output:args.output.write_text(json.dumps(report,indent=2)+'\n')
if __name__=='__main__':main()
