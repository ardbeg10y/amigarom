"""Execute recovered damage-bar/hole routines under machine68k, comparing all
game bytes and both planar buffers. Standalone routines have no leaf stubs;
the additional complete damage/timer job stubs only sample playback.
"""
import argparse,ctypes,hashlib,json,random,struct
from pathlib import Path
from compare_68k_physics import BASES,CODE_BASE,GAME_BASE,SIZE,Physics,load_hunks
from compare_68k_overlay import Overlay,unique
from compare_68k_race import Race,Events
class Report(ctypes.Structure):
    _fields_=[('iterations',ctypes.c_uint32),('random_calls',ctypes.c_uint32),('pixel_writes',ctypes.c_uint32),
              ('plot_pixel_offset',ctypes.c_uint16),('plot_offset_written',ctypes.c_uint8),('wreck_requested',ctypes.c_uint8)]
def a(op,o):return bytes.fromhex(op)+struct.pack('>I',GAME_BASE+o)
def main():
    from machine68k import CPUType,Machine
    p=argparse.ArgumentParser(description=__doc__)
    for name in ('hunk','game_data','native_library'):p.add_argument(name,type=Path)
    p.add_argument('--cases',type=int,default=1000);p.add_argument('--output',type=Path);args=p.parse_args()
    hunk,game=args.hunk.read_bytes(),args.game_data.read_bytes()
    if len(game)!=SIZE:raise ValueError('wrong data size')
    segments=load_hunks(hunk);code=segments[0]
    addresses={'bar':unique(code,a('1039',0xd4b6)+a('b039',0xd455)),
               'existing_hole':unique(code,bytes.fromhex('123c00176000000e')),
               'new_hole':unique(code,bytes.fromhex('123c001960000006')),
               'undamaged':unique(code,bytes.fromhex('123c001b3f01207c')+struct.pack('>I',GAME_BASE+0x5ba6c+8)),
               'all_holes':unique(code,bytes.fromhex('143c0009')+a('b439',0xe2cf))}
    color=unique(code,bytes.fromhex('4880eb48544033c0'))
    plot_offset,=struct.unpack_from('>I',code,color-CODE_BASE+8)
    damage_job=unique(code,a('1039',0xd454)+bytes.fromhex('67000024')+a('1039',0xd44f))
    result_icon=unique(code,bytes.fromhex('143c000b')+a('1039',0xd4b2))
    calls={struct.unpack_from('>I',code,i+2)[0] for i in range(damage_job-CODE_BASE,result_icon-CODE_BASE-5)
           if code[i:i+2]==bytes.fromhex('4eb9')}-set(addresses.values())
    if len(calls)!=1:raise ValueError(f'sample destination mismatch {calls}')
    sample_playback=calls.pop()
    init_sites=[i for i in range(len(code)-12) if code[i:i+2]==bytes.fromhex('227c') and code[i+6:i+12]==bytes.fromhex('383c00004eb9')]
    if len(init_sites)!=1:raise ValueError('graphics init ambiguous')
    init=CODE_BASE+init_sites[0]
    lib=ctypes.CDLL(str(args.native_library.resolve()));p8=ctypes.POINTER(ctypes.c_uint8)
    lib.scr_physics_init.argtypes=[ctypes.POINTER(Physics),p8,ctypes.c_size_t,ctypes.c_int]
    lib.scr_damage_update.argtypes=[ctypes.POINTER(Physics),p8,p8,ctypes.c_size_t,ctypes.POINTER(Report)]
    lib.scr_overlay_init.argtypes=[ctypes.POINTER(Overlay),p8,ctypes.c_size_t]
    lib.scr_damage_hole.argtypes=[ctypes.POINTER(Overlay),p8,ctypes.c_size_t,p8,p8,ctypes.c_size_t,ctypes.c_int,ctypes.c_uint]
    lib.scr_damage_all_holes.argtypes=[ctypes.POINTER(Overlay),p8,ctypes.c_size_t,p8,p8,ctypes.c_size_t]
    feedback_type=ctypes.CFUNCTYPE(ctypes.c_int,ctypes.c_void_p)
    lib.scr_race_init.argtypes=[ctypes.POINTER(Race),p8,ctypes.c_size_t,ctypes.c_int]
    lib.scr_race_damage_rendered.argtypes=[ctypes.POINTER(Race),ctypes.POINTER(Events),feedback_type,ctypes.c_void_p]
    overlay=Overlay();original=(ctypes.c_uint8*SIZE).from_buffer_copy(game)
    if lib.scr_overlay_init(ctypes.byref(overlay),original,SIZE):raise RuntimeError('native overlay init')
    machine=Machine(CPUType.M68000,2048);mem,cpu=machine.mem,machine.cpu
    for base,segment in zip(BASES,segments):mem.w_block(base,bytes(segment))
    mem.w_block(GAME_BASE,game);mem.w32(0,0x1f0000);mem.w32(4,CODE_BASE);cpu.execute(cpu.pulse_reset())
    end=machine.create_execute_end('damage routine returned');trap=machine.traps.alloc(lambda op,pc:end);mem.w16(0x1000,0xa000|trap)
    def call(address,d2=0,cycles=5000000):
        for reg in range(16):cpu.w_reg(reg,0)
        cpu.w_reg(2,d2);cpu.w_sr(0x2000);cpu.w_sp(0x1f0000);mem.w32(0x1f0000,0x1000)
        cpu.w_pc(address);result=machine.execute(cycles)
        if result.result is not end:raise RuntimeError(f'original did not return pc{cpu.r_pc():#x}')
    rng=random.Random(0xda6a6e);counts={name:0 for name in addresses};random_calls=0;wrecks=0;sample_events=0
    try:
        call(init,cycles=100000000);initialized=bytes(mem.r_block(GAME_BASE,SIZE))
        for name in addresses:
            for index in range(args.cases):
                sample=bytearray(initialized)
                struct.pack_into('>I',sample,0x5be84,0x100000)
                struct.pack_into('>I',sample,0x5be8c,0x110000)
                before=(bytes(32000) if index%4==0 else bytes([255])*32000 if index%4==1 else rng.randbytes(32000))
                first=bytearray(before);second=bytearray(rng.randbytes(32000))
                native=(ctypes.c_uint8*SIZE).from_buffer(sample);f=(ctypes.c_uint8*32000).from_buffer(first);m=(ctypes.c_uint8*32000).from_buffer(second)
                if name=='bar':
                    sample[0xd455]=rng.randrange(240);sample[0xd4b6]=rng.randrange(256)
                    if index%3==0:sample[0xd455]=0;sample[0xd4b6]=rng.randrange(1,256)
                    sample[0x57baa]=rng.randrange(2,8);sample[0x57bab]=rng.randrange(256)
                    sample[0xd46c]=rng.choice((0,0,1,0x80));sample[0xd4e2]=rng.randrange(256);sample[0x4953c]=rng.randrange(256)
                    sample[0x53ea2:0x53ea7]=rng.randbytes(5)
                else:sample[0xe2cf]=index%11
                mem.w_block(GAME_BASE,bytes(sample));mem.w_block(0x100000,bytes(first));mem.w_block(0x100000+32000,bytes(second))
                if name=='bar':
                    physics=Physics();report=Report();lib.scr_physics_init(ctypes.byref(physics),native,SIZE,0)
                    call(addresses[name]);status=lib.scr_damage_update(ctypes.byref(physics),f,m,32000,ctypes.byref(report))
                    random_calls+=report.random_calls;wrecks+=report.wreck_requested
                    if report.plot_offset_written and report.plot_pixel_offset!=mem.r16(plot_offset):raise AssertionError('plot control differs')
                elif name=='all_holes':
                    call(addresses[name]);status=lib.scr_damage_all_holes(ctypes.byref(overlay),native,SIZE,f,m,32000)
                else:
                    kind=('existing_hole','new_hole','undamaged').index(name);slot=index%10
                    call(addresses[name],d2=slot);status=lib.scr_damage_hole(ctypes.byref(overlay),native,SIZE,f,m,32000,kind,slot)
                expected=bytes(mem.r_block(GAME_BASE,SIZE));ef=bytes(mem.r_block(0x100000,32000));em=bytes(mem.r_block(0x100000+32000,32000))
                if status or sample!=expected or first!=ef or second!=em:
                    diff=[(hex(i),v,expected[i]) for i,v in enumerate(sample) if v!=expected[i]]
                    fd=[i for i,(v,w) in enumerate(zip(first,ef)) if v!=w];md=[i for i,(v,w) in enumerate(zip(second,em)) if v!=w]
                    raise AssertionError(f'{name}case{index}status{status}: state{diff[:12]} first{fd[:12]} mirror{md[:12]}')
                counts[name]+=1
            print(f'PASS {name}: {counts[name]} complete game +both32000-byte frame comparisons',flush=True)
        # Keep all original graphics, pixel tests and RNG active. Only the audio
        # device leaf is RTS; its ordered sample identifiers are checked too.
        mem.w16(sample_playback,0x4e75);samples=[]
        def hook(pc):
            if pc==sample_playback:samples.append(cpu.r_reg(0)&255)
        cpu.set_instr_hook_callback(hook)
        counts['complete_damage_job']=0
        for index in range(args.cases):
            sample=bytearray(initialized)
            struct.pack_into('>I',sample,0x5be84,0x100000);struct.pack_into('>I',sample,0x5be8c,0x110000)
            sample[0xd454]=index%3!=0;sample[0xd455]=rng.randrange(240)
            sample[0xd44f:0xd452]=rng.randbytes(3)
            sample[0xd473]=(0,1,255,128)[index%4];sample[0xd4a9]=rng.randrange(256)
            sample[0x52fdb]=(0,0,1,20)[index%4];sample[0xe2cf]=index%10
            sample[0x57baa]=rng.randrange(2,8);sample[0x57bab]=rng.randrange(256)
            sample[0xd46c]=rng.choice((0,0,1,0x80));sample[0xd4e2]=rng.randrange(256);sample[0x4953c]=rng.randrange(256)
            sample[0x53ea2:0x53ea7]=rng.randbytes(5)
            struct.pack_into('>H',sample,0xd53a,rng.randrange(65536))
            first=bytearray(bytes(32000) if index%3==0 else bytes([255])*32000 if index%3==1 else rng.randbytes(32000))
            second=bytearray(rng.randbytes(32000))
            native=(ctypes.c_uint8*SIZE).from_buffer(sample);f=(ctypes.c_uint8*32000).from_buffer(first);m=(ctypes.c_uint8*32000).from_buffer(second)
            physics=Physics();race=Race();events=Events();report=Report()
            lib.scr_physics_init(ctypes.byref(physics),native,SIZE,0);lib.scr_race_init(ctypes.byref(race),native,SIZE,0)
            @feedback_type
            def feedback(context):
                return lib.scr_damage_update(ctypes.byref(physics),f,m,32000,ctypes.byref(report))
            mem.w_block(GAME_BASE,bytes(sample));mem.w_block(0x100000,bytes(first));mem.w_block(0x100000+32000,bytes(second));samples.clear()
            call(damage_job)
            status=lib.scr_race_damage_rendered(ctypes.byref(race),ctypes.byref(events),feedback,None)
            native_samples=[]
            for event in events.event[:events.count]:
                if event.kind in (5,6):
                    hole_status=lib.scr_damage_hole(ctypes.byref(overlay),native,SIZE,f,m,32000,event.kind-5,event.d2)
                    if hole_status:raise AssertionError(f'hole status {hole_status}')
                elif event.kind==7:native_samples.append(event.d0)
                else:raise AssertionError(f'unexpected event {event.kind}')
            expected=bytes(mem.r_block(GAME_BASE,SIZE));ef=bytes(mem.r_block(0x100000,32000));em=bytes(mem.r_block(0x100000+32000,32000))
            if status or events.gaps or sample!=expected or first!=ef or second!=em or samples!=native_samples:
                diff=[(hex(i),v,expected[i]) for i,v in enumerate(sample) if v!=expected[i]]
                fd=[i for i,(v,w) in enumerate(zip(first,ef)) if v!=w];md=[i for i,(v,w) in enumerate(zip(second,em)) if v!=w]
                raise AssertionError(f'complete job case{index} status{status} gaps{events.gaps}: state{diff[:12]} first{fd[:12]} mirror{md[:12]} audio{samples}/{native_samples}')
            random_calls+=report.random_calls;wrecks+=report.wreck_requested;sample_events+=len(samples)
            counts['complete_damage_job']+=1
        print(f"PASS complete damage/timer job: {counts['complete_damage_job']} full-state/both-frame/ordered sample comparisons",flush=True)
    finally:cpu.set_instr_hook_callback(None);machine.traps.free(trap);machine.cleanup()
    report={'oracle':'machine68k0.5.1/Musashi68000; unmodified recovered PAL routines',
            'hunk_sha256':hashlib.sha256(hunk).hexdigest(),'game_data_sha256':hashlib.sha256(game).hexdigest(),
            'native_library_sha256':hashlib.sha256(args.native_library.read_bytes()).hexdigest(),
            'routine_addresses':{name:hex(value) for name,value in dict(addresses,complete_damage_job=damage_job).items()},
            'standalone_leaf_stubs':[],'complete_job_leaf_stubs':{'sample_playback':hex(sample_playback)},
            'plot_pixel_offset_bss_address':hex(plot_offset),'passed_cases':counts,'total_cases':sum(counts.values()),
            'shared_rng_calls':random_calls,'wreck_requests':wrecks,'ordered_sample_events':sample_events,
            'comparison':'all408540game bytes plus both complete32000-byte planar buffers; transient plot-control word wherewritten',
            'limitations':['No AROS/PPC64 execution','Input vertical offsets2..7; invalid out-of-frame source positions rejected natively',
                           'Audio leaf execution excluded only for complete damage/timer job; ordered sample requests checked',
                           'PAL damage/timer job; not complete gameplay or NTSC execution']}
    if args.output:args.output.write_text(json.dumps(report,indent=2)+'\n')
if __name__=='__main__':main()
