"""Run recovered 68k race/timer jobs and compare native game-state bytes.
Graphics/font/sample calls and pixel-dependent damage HUD are explicit RAM-only
RTS boundaries. This does not validate their rendering or damage pixel feedback.
"""
import argparse,ctypes,hashlib,json,random,struct
from pathlib import Path
from compare_68k_physics import BASES,CODE_BASE,GAME_BASE,SIZE,load_hunks
class Race(ctypes.Structure):
    _fields_=[('data',ctypes.POINTER(ctypes.c_uint8)),('size',ctypes.c_size_t),
              ('frame_multiplier',ctypes.c_uint8),('timestep',ctypes.c_uint8),('fault',ctypes.c_int)]
class Event(ctypes.Structure):
    _fields_=[('kind',ctypes.c_int)]+[(name,ctypes.c_uint8) for name in ('d0','d1','d2','horizontal_offset','y_offset','cursor_column','cursor_row','transparency','rendering_index','text_control_state')]
class Events(ctypes.Structure):_fields_=[('count',ctypes.c_uint),('gaps',ctypes.c_uint),('event',Event*64)]
def unique(code,pattern):
    sites=[i for i in range(len(code)) if code.startswith(pattern,i)]
    if len(sites)!=1:raise ValueError(f'nonunique {pattern.hex()}:{sites}')
    return CODE_BASE+sites[0]
def a(op,o):return bytes.fromhex(op)+struct.pack('>I',GAME_BASE+o)
def main():
    from machine68k import CPUType,Machine
    p=argparse.ArgumentParser(description=__doc__);p.add_argument('hunk',type=Path);p.add_argument('game_data',type=Path);p.add_argument('native_library',type=Path)
    p.add_argument('--cases',type=int,default=2000);p.add_argument('--output',type=Path);args=p.parse_args()
    hunk,game=args.hunk.read_bytes(),args.game_data.read_bytes()
    if len(game)!=SIZE:raise ValueError('wrong data size')
    segments=load_hunks(hunk);code=segments[0]
    addresses={
        'frame':unique(code,a('5239',0xd4c9)+bytes.fromhex('143c0000103c0027')),
        'lap':unique(code,a('4a39',0xd4cd)+bytes.fromhex('66000094103c0014')),
        'increment':unique(code,a('207c',0xe238)+a('227c',0xe220)+a('247c',0xe208)+bytes.fromhex('023c000f16301000c103')),
        'damage':unique(code,a('1039',0xd454)+bytes.fromhex('67000024')+a('1039',0xd44f)),
        'blink':unique(code,a('1039',0xd46c)+bytes.fromhex('670000586b000044')),
        'check_lap':unique(code,bytes.fromhex('4a016600000e')+bytes.fromhex('08390006')+struct.pack('>I',GAME_BASE+0xd49c)),
        'completion':unique(code,bytes.fromhex('323c0001')+a('4a39',0xd4af)),
    }
    stubs={
        'lap_time_display':unique(code,a('13c2',0xd4e8)+a('13c0',0xd489)),
        'car_icon':unique(code,bytes.fromhex('3f022f39')+struct.pack('>I',GAME_BASE+0x5be8c)),
        'digit_advance':unique(code,a('5239',0xd46d)+bytes.fromhex('60000002')),
        'existing_hole':unique(code,bytes.fromhex('123c00176000000e')),
        'new_hole':unique(code,bytes.fromhex('123c001960000006')),
        'damage_bar_pixel_feedback':unique(code,a('1039',0xd4b6)+a('b039',0xd455)),
    }
    destinations={struct.unpack_from('>I',code,i+6)[0] for i in range(len(code)-12)
                  if code.startswith(bytes.fromhex('103c001f4eb9'),i) and code[i+10:i+14]==bytes.fromhex('103c0006')}
    if len(destinations)!=1:raise ValueError('character destination not unique')
    stubs['character']=destinations.pop()
    result_icon=unique(code,bytes.fromhex('143c000b')+a('1039',0xd4b2))
    calls={struct.unpack_from('>I',code,i+2)[0] for i in range(addresses['damage']-CODE_BASE,result_icon-CODE_BASE-5)
           if code[i:i+2]==bytes.fromhex('4eb9')}
    calls-=set(stubs.values())
    if len(calls)!=1:raise ValueError(f'sample destination mismatch {calls}')
    stubs['sample']=calls.pop()
    lib=ctypes.CDLL(str(args.native_library.resolve()));rp=ctypes.POINTER(Race);ep=ctypes.POINTER(Events)
    lib.scr_race_init.argtypes=[rp,ctypes.POINTER(ctypes.c_uint8),ctypes.c_size_t,ctypes.c_int]
    for name in ('frame','damage','blink','check_completion'):getattr(lib,'scr_race_'+name).argtypes=[rp,ep]
    lib.scr_race_update_lap.argtypes=[rp,ctypes.c_uint,ep]
    lib.scr_race_increment_timer.argtypes=[rp,ctypes.c_uint,ctypes.c_uint8,ep]
    lib.scr_race_check_lap.argtypes=[rp,ctypes.c_uint,ep]
    machine=Machine(CPUType.M68000,2048);mem,cpu=machine.mem,machine.cpu
    for base,segment in zip(BASES,segments):mem.w_block(base,bytes(segment))
    for address in stubs.values():mem.w16(address,0x4e75)
    mem.w32(0,0x1f0000);mem.w32(4,CODE_BASE);cpu.execute(cpu.pulse_reset())
    end=machine.create_execute_end('race job returned');trap=machine.traps.alloc(lambda opcode,pc:end);mem.w16(0x1000,0xa000|trap)
    rng=random.Random(0x72616365);counts={name:0 for name in addresses}
    def case(name,sample,player=0,delta=0):
        native=(ctypes.c_uint8*SIZE).from_buffer(sample);race=Race();events=Events()
        if lib.scr_race_init(ctypes.byref(race),native,SIZE,0):raise RuntimeError('init failed')
        mem.w_block(GAME_BASE,bytes(sample))
        for reg in range(16):cpu.w_reg(reg,0)
        cpu.w_reg(0,delta);cpu.w_reg(1,player);cpu.w_sr(0x2000);cpu.w_sp(0x1f0000);mem.w32(0x1f0000,0x1000);cpu.w_pc(addresses[name])
        result=machine.execute(1000000)
        if result.result is not end:raise RuntimeError(f'{name} did not return pc{cpu.r_pc():#x}')
        expected=bytes(mem.r_block(GAME_BASE,SIZE))
        if name=='increment':status=lib.scr_race_increment_timer(ctypes.byref(race),player,delta,ctypes.byref(events))
        elif name=='lap':status=lib.scr_race_update_lap(ctypes.byref(race),player,ctypes.byref(events))
        elif name=='check_lap':status=lib.scr_race_check_lap(ctypes.byref(race),player,ctypes.byref(events))
        else:status=getattr(lib,'scr_race_'+('check_completion' if name=='completion' else name))(ctypes.byref(race),ctypes.byref(events))
        if status or sample!=expected:
            differences=[(hex(i),v,expected[i]) for i,v in enumerate(sample) if v!=expected[i]]
            raise AssertionError(f'{name} case{counts[name]} player{player} delta{delta:#x} status{status}: {differences[:20]}')
        counts[name]+=1
    def fixture(index):
        sample=bytearray(game);sample[0xd400:0xd600]=rng.randbytes(512)
        sample[0x50479]=rng.randrange(12);sample[0xe329]=rng.randrange(12)
        sample[0xe31a]=78;sample[0xe332]=rng.randrange(78);sample[0xe31d]=rng.randrange(78)
        sample[0xd41c]=rng.randrange(78);sample[0xd41d]=rng.randrange(78)
        sample[0xd420]=rng.randrange(5);sample[0xd421]=rng.randrange(5)
        sample[0xd499]=4;sample[0xd4af]=0
        for i in range(24):
            sample[0xe208+i]=rng.randrange(10)
            n=rng.randrange(60);sample[0xe220+i]=(n//10)*16+n%10
            n=rng.randrange(100);sample[0xe238+i]=(n//10)*16+n%10
        if index%3==0:
            sample[0xd41c]=sample[0xe332];sample[0xd41d]=sample[0xe332]
            sample[0xd41e]=0;sample[0xd41f]=0;sample[0xd49c]&=0xbf
        sample[0xd4a9]=index%256
        return sample
    try:
        for name in ('frame','lap','increment','damage','blink','check_lap','completion'):
            for i in range(args.cases):
                sample=fixture(i)
                if name=='lap':sample[0xd4cd]=0
                if name=='damage':sample[0xd473]=[0,1,255,128][i%4]
                case(name,sample,player=i%2,delta=rng.randrange(256))
            print(f'PASS {name}: {counts[name]} original-CPU/native full-state cases',flush=True)
    finally:machine.traps.free(trap);machine.cleanup()
    report={'oracle':'machine68k0.5.1/Musashi68000; recovered supplied PAL HUNK',
            'hunk_sha256':hashlib.sha256(hunk).hexdigest(),'game_data_sha256':hashlib.sha256(game).hexdigest(),
            'native_library_sha256':hashlib.sha256(args.native_library.read_bytes()).hexdigest(),
            'routine_addresses':{name:hex(value) for name,value in addresses.items()},
            'ram_only_leaf_stubs':{name:hex(value) for name,value in stubs.items()},
            'passed_cases':counts,'total_cases':sum(counts.values()),'comparison':'all408540game-state bytes perjob with explicit leaf stubs',
            'limitations':['No AROS/PPC64 execution','Font/car/hole pixel writes and sample playback excluded by RAM-only RTS stubs',
                           'DamageBarHUD pixel/RNG feedback is explicitly unimplemented, not merely graphics',
                           'PAL timestep39;NTSC timestep-specific binary notexecuted']}
    if args.output:args.output.write_text(json.dumps(report,indent=2)+'\n')
if __name__=='__main__':main()
