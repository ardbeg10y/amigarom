"""Original 68k boost/control state comparisons. Font rendering callees are
replaced with RTS in emulator RAM; graphics side effects are an explicit event
boundary. No original executable bytes are bundled or modified on disk.
"""
import argparse,ctypes,hashlib,json,random,struct
from pathlib import Path
from compare_68k_physics import BASES,CODE_BASE,GAME_BASE,SIZE,load_hunks

class Events(ctypes.Structure):
    _fields_=[('input_flags',ctypes.c_uint8),('redraw_fuel',ctypes.c_uint8),('fuel_bcd',ctypes.c_uint8),
              ('hud_controls',ctypes.c_uint8*3),('hud_digits',ctypes.c_uint8*2),
              ('hud_horizontal_offset',ctypes.c_uint8),('hud_y_offset',ctypes.c_uint8)]
def unique(code,pattern):
    sites=[i for i in range(len(code)) if code.startswith(pattern,i)]
    if len(sites)!=1:raise ValueError(f'nonunique signature {sites}')
    return CODE_BASE+sites[0]
def absolute(opcode,offset):return bytes.fromhex(opcode)+struct.pack('>I',GAME_BASE+offset)
def main():
    from machine68k import CPUType,Machine
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('hunk',type=Path);p.add_argument('game_data',type=Path);p.add_argument('native_library',type=Path)
    p.add_argument('--output',type=Path);args=p.parse_args()
    hunk,game=args.hunk.read_bytes(),args.game_data.read_bytes()
    if len(game)!=SIZE:raise ValueError('wrong data size')
    segments=load_hunks(hunk);code=segments[0]
    addresses={'fuel':unique(code,bytes.fromhex('4ab9')+struct.pack('>I',GAME_BASE+SIZE+8)),
               'turbo':unique(code,absolute('1039',0xd470)+absolute('8039',0xd5a2)),
               'player':unique(code,absolute('1039',0xd47e)+bytes.fromhex('6700002e')+absolute('1039',0xd4df))}
    graphics=[]
    for offset in range(addresses['fuel']-CODE_BASE,addresses['turbo']-CODE_BASE-5):
        if code[offset:offset+2]==bytes.fromhex('4eb9'):
            destination,=struct.unpack_from('>I',code,offset+2)
            graphics.append(destination)
    graphics=sorted(set(graphics))
    if len(graphics)!=2:raise ValueError('expected character/digit callees')
    lib=ctypes.CDLL(str(args.native_library.resolve()))
    arg=[ctypes.POINTER(ctypes.c_uint8),ctypes.c_size_t,ctypes.c_uint32,ctypes.POINTER(Events)]
    lib.scr_controls_turbo.argtypes=arg
    lib.scr_controls_fuel.argtypes=arg[:2]+[ctypes.c_uint8]+arg[2:]
    lib.scr_controls_player.argtypes=arg[:2]+[ctypes.c_uint8]+arg[2:]
    machine=Machine(CPUType.M68000,2048);mem,cpu=machine.mem,machine.cpu
    for base,segment in zip(BASES,segments):mem.w_block(base,bytes(segment))
    for destination in graphics:mem.w16(destination,0x4e75)
    mem.w32(0,0x1f0000);mem.w32(4,CODE_BASE);cpu.execute(cpu.pulse_reset())
    end=machine.create_execute_end('control returned');trap=machine.traps.alloc(lambda opcode,pc:end)
    mem.w16(0x1000,0xa000|trap)
    rng=random.Random(0x686f6f7374);counts={'fuel':0,'turbo':0,'player':0}
    def check(name,sample,infinite=0,delta=0,flags=0):
        native=(ctypes.c_uint8*SIZE).from_buffer(sample);events=Events()
        mem.w_block(GAME_BASE,bytes(sample));mem.w32(GAME_BASE+SIZE+8,infinite)
        for reg in range(16):cpu.w_reg(reg,0)
        cpu.w_reg(0,delta);cpu.w_sr(0x2000);cpu.w_sp(0x1f0000);mem.w32(0x1f0000,0x1000)
        cpu.w_pc(addresses[name]);result=machine.execute(100000)
        if result.result is not end:raise RuntimeError(f'{name} did not return')
        expected=bytes(mem.r_block(GAME_BASE,SIZE))
        if name=='fuel':status=lib.scr_controls_fuel(native,SIZE,delta,infinite,ctypes.byref(events))
        elif name=='turbo':status=lib.scr_controls_turbo(native,SIZE,infinite,ctypes.byref(events))
        else:status=lib.scr_controls_player(native,SIZE,flags,infinite,ctypes.byref(events))
        if status or sample!=expected:
            diff=[(hex(i),a,b) for i,(a,b) in enumerate(zip(sample,expected)) if a!=b]
            raise AssertionError(f'{name} case{counts[name]} delta{delta:#x} infinite{infinite:#x}: {diff[:15]}')
        if events.redraw_fuel:
            if events.fuel_bcd!=sample[0xe320] or list(events.hud_controls)!=[31,9,22] or list(events.hud_digits)!=[sample[0xe320]>>4,sample[0xe320]&15]:
                raise AssertionError('incorrect declared HUD arguments')
        counts[name]+=1
    try:
        # Every possible byte combination exercises ABCD's decimal adjustment,
        # including non-BCD inputs; original unsigned maximum comparison follows.
        for fuel in range(256):
            for delta in range(256):
                sample=bytearray(game);sample[0xe320]=fuel;sample[0xd495]=0xff
                sample[0xd46d]=0x5a;sample[0xd46e]=0xa5
                check('fuel',sample,delta=delta)
        for _ in range(1000):
            sample=bytearray(game);sample[0xe320]=rng.randrange(256);sample[0xd495]=rng.randrange(256)
            check('fuel',sample,infinite=rng.choice((0,1,0x10000,0xffffffff)),delta=rng.randrange(256))
        print(f'PASS fuel BCD/state: {counts["fuel"]}',flush=True)
        for index in range(8192):
            sample=bytearray(game)
            fields=(0xd470,0xd5a2,0xd4a8,0xd447,0xe320,0xd4cd,0xd43d,0xd3fe,0xd62a,0xd62b,0xd495)
            for offset in fields:sample[offset]=rng.randrange(256)
            # Most cases deliberately open gating branches; remaining cases test denial.
            if index%4:
                sample[0xd470]=0;sample[0xd5a2]=0;sample[0xd4a8]|=0x80
                sample[0xe320]=[1,0x10,0x99,0xff][index%4]
            if index<256:sample[0xd43d]=index
            check('turbo',sample,infinite=rng.choice((0,0,1,0x80000000)))
        print(f'PASS turbo state: {counts["turbo"]}',flush=True)
        for index in range(4096):
            sample=bytearray(game)
            for offset in (0xd47e,0xd4df,0xd630,0xd5a2,0xd4a8,0xd3fa,0xd3fb,0xd4c6,0xd470,0xd62a,0xd62b,0xd4cd,0xd43d,0xd3fe,0xe320,0xd495):sample[offset]=rng.randrange(256)
            flags=rng.randrange(32);sample[0xd447]=flags
            if index%2:sample[0xd4df]=0;sample[0xd5a2]=0;sample[0xd630]=0
            check('player',sample,infinite=rng.choice((0,0,1)),flags=flags)
        print(f'PASS player+turbo state: {counts["player"]}',flush=True)
    finally:machine.traps.free(trap);machine.cleanup()
    report={'oracle':'machine68k0.5.1/Musashi68000; recovered supplied PAL HUNK',
            'hunk_sha256':hashlib.sha256(hunk).hexdigest(),'game_data_sha256':hashlib.sha256(game).hexdigest(),
            'native_library_sha256':hashlib.sha256(args.native_library.read_bytes()).hexdigest(),
            'routine_addresses':{name:hex(address) for name,address in addresses.items()},
            'ram_only_graphics_stubs':[hex(address) for address in graphics],
            'passed_cases':counts,'total_cases':sum(counts.values()),
            'comparison':'all408540game-state bytes with font rendering calls explicitly stubbed; declared HUD event args checked',
            'limitations':['No nativeAROS/PPC64 execution','Font-renderer scratch/pixels excluded by two RAM-only RTS substitutions',
                           'Player starts after readControllerInput; local polling/RNG bridge separately source-semantics tested']}
    if args.output:args.output.write_text(json.dumps(report,indent=2)+'\n')
if __name__=='__main__':main()
