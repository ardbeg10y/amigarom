"""Execute complete original local opponent jobs; compare every game byte.

No called leaf is patched/stubbed. Expanded-track fixtures come from the
separately validated native track loader. PAL executable constants are used;
NTSC constants have native tests only. No copyrighted code bytes embedded.
"""
import argparse,ctypes,hashlib,json,random,struct
from pathlib import Path
from compare_68k_physics import BASES,CODE_BASE,GAME_BASE,SIZE,Physics,load_hunks
from compare_68k_contact import Track
from compare_68k_visibility import Visibility

def address(code,pattern):
    found=[i for i in range(len(code)) if code.startswith(pattern,i)]
    if len(found)!=1:raise ValueError(f'expected unique {pattern.hex()}: {found}')
    return CODE_BASE+found[0]
def absop(op,offset):return bytes.fromhex(op)+struct.pack('>I',GAME_BASE+offset)
def put16(g,p,n):struct.pack_into('>H',g,p,n&65535)

def main():
    from machine68k import CPUType,Machine
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('hunk',type=Path);p.add_argument('game_data',type=Path);p.add_argument('native_library',type=Path)
    p.add_argument('--cases',type=int,default=1000);p.add_argument('--output',type=Path)
    args=p.parse_args();hunk=args.hunk.read_bytes();game=args.game_data.read_bytes();segments=load_hunks(hunk);code=segments[0]
    if len(game)!=SIZE or not 1<=args.cases<=100000:raise ValueError('invalid input size/count')
    op={
        'ai':address(code,absop('1039',0xd444)+bytes.fromhex('6700010c')+absop('4a39',0x4953c)),
        'target':address(code,absop('1039',0xd3fc)+absop('1439',0xd3fd)),
        'avoidance':address(code,absop('4a39',0xd444)+bytes.fromhex('660000044e75')),
        'acceleration':address(code,absop('33fc0000',0xd418)+absop('1039',0xd4ef)),
        'wheels':address(code,absop('33fc8000',0x557de)+bytes.fromhex('303c0028')),
        'collision':address(code,absop('1039',0xd4c4)+bytes.fromhex('6600000e4e75')),
        'positioning':address(code,absop('1239',0xe329)+bytes.fromhex('143c0000')+absop('13c2',0xd4c7)),
        'logic':address(code,absop('1039',0xd4c4)+bytes.fromhex('670000b8')+absop('1039',0xd474)),
        'distance':address(code,absop('3039',0xd40c)+absop('9079',0xd40a)),
        'footprint':address(code,absop('33f9',0xd666)+struct.pack('>I',GAME_BASE+0xd864)),
    }
    behind=address(code,absop('1239',0xd41d)+absop('13c1',0xd485)+absop('3639',0xd40c))
    op['setup']=address(code,bytes.fromhex('303c00404eb9')+struct.pack('>I',behind))
    op['initialize']=address(code,bytes.fromhex('4eb9')+struct.pack('>I',op['setup'])+bytes.fromhex('4eb9'))
    op['visibility']=address(code,absop('13fc0000',0x49569)+absop('4a39',0x4953c))
    lib=ctypes.CDLL(str(args.native_library.resolve()));pp=ctypes.POINTER(Physics);tp=ctypes.POINTER(Track);vp=ctypes.POINTER(Visibility);bp=ctypes.POINTER(ctypes.c_uint8)
    lib.scr_physics_init.argtypes=[pp,bp,ctypes.c_size_t,ctypes.c_int]
    lib.scr_track_init.argtypes=[tp,bp,ctypes.c_size_t];lib.scr_track_expand.argtypes=[tp,ctypes.c_uint];lib.scr_track_load_segment.argtypes=[tp,ctypes.c_uint8]
    lib.scr_visibility_init.argtypes=[vp,bp,ctypes.c_size_t]
    lib.scr_opponent_run.argtypes=[pp,tp,ctypes.c_int];lib.scr_opponent_setup.argtypes=[tp,vp]
    lib.scr_opponent_initialize.argtypes=[pp,tp,vp];lib.scr_opponent_visibility.argtypes=[bp,ctypes.c_size_t]
    fixture_tracks=[]
    for track in range(8):
        fixture=bytearray(game);fixture[0xe333]=track;fixture[0xe322]=0;fixture[0x4953c]=0;fixture[0x50476]=0
        native=(ctypes.c_uint8*SIZE).from_buffer(fixture);t=Track();assert not lib.scr_track_init(ctypes.byref(t),native,SIZE);assert not lib.scr_track_expand(ctypes.byref(t),track)
        fixture_tracks.append(bytes(fixture))
    machine=Machine(CPUType.M68000,2048);mem,cpu=machine.mem,machine.cpu
    for base,segment in zip(BASES,segments):mem.w_block(base,bytes(segment))
    mem.w32(0,0x1f0000);mem.w32(4,CODE_BASE);cpu.execute(cpu.pulse_reset())
    end=machine.create_execute_end('opponent job returned');trap=machine.traps.alloc(lambda opcode,pc:end);mem.w16(0x1000,0xa000|trap)
    rng=random.Random(0x6f70706f);counts={name:0 for name in op}
    def case(name,sample):
        native=(ctypes.c_uint8*SIZE).from_buffer(sample);p=Physics();t=Track();v=Visibility()
        assert not lib.scr_physics_init(ctypes.byref(p),native,SIZE,0)
        assert not lib.scr_track_init(ctypes.byref(t),native,SIZE)
        assert not lib.scr_visibility_init(ctypes.byref(v),native,SIZE)
        mem.w_block(GAME_BASE,bytes(sample))
        for reg in range(16):cpu.w_reg(reg,0)
        cpu.w_sr(0x2000);cpu.w_sp(0x1f0000);mem.w32(0x1f0000,0x1000);cpu.w_pc(op[name]);result=machine.execute(5000000)
        if result.result is not end:raise RuntimeError(f'{name} failed to return: {cpu.r_pc():#x}')
        expected=bytes(mem.r_block(GAME_BASE,SIZE))
        if name=='setup':status=lib.scr_opponent_setup(ctypes.byref(t),ctypes.byref(v))
        elif name=='initialize':status=lib.scr_opponent_initialize(ctypes.byref(p),ctypes.byref(t),ctypes.byref(v))
        elif name=='visibility':status=lib.scr_opponent_visibility(native,SIZE)
        else:status=lib.scr_opponent_run(ctypes.byref(p),ctypes.byref(t),list(op).index(name))
        if status or sample!=expected:
            diffs=[(hex(i),a,b) for i,(a,b) in enumerate(zip(sample,expected)) if a!=b]
            Path('/home/jsopanen/.cache/amigarom/scr-opponent-agent/failing-fixture.bin').write_bytes(bytes(mem.r_block(GAME_BASE,SIZE)))
            raise AssertionError(f'{name} case{counts[name]} status{status}: {diffs[:30]}')
        counts[name]+=1
    try:
        for name in op:
            for number in range(args.cases):
                sample=bytearray(fixture_tracks[number%8]);sample[0xd3f8:0xd6ce]=rng.randbytes(0x2d6)
                sample[0x4953c]=0;sample[0xe329]=number%32;count=sample[0xe31a]
                sample[0xd41c]=rng.randrange(count);sample[0xd41d]=rng.randrange(count);sample[0xd485]=sample[0xd41c]
                sample[0xd4c4]=0x80 if number%7 else 0;sample[0xd474]=0 if number%5 else 8
                sample[0xd444]=0 if number%4==0 else 0x80;sample[0x4f024]=0x80 if number%2 else 0
                sample[0xd4c0]=number%17;sample[0xd4c2]=rng.randrange(32);sample[0xd4bd]=rng.randrange(256)
                sample[0xd538]=0 if number%3 else rng.randrange(1,256);sample[0xd539]=number%256
                for i in range(0,6,2):
                    put16(sample,0xd666+i,rng.randrange(-300,800));put16(sample,0xd66e+i,rng.randrange(-100,300));put16(sample,0xd676+i,rng.randrange(-250,250));put16(sample,0xd686+i,rng.randrange(-100,600))
                put16(sample,0xd40c,rng.randrange(0x100,0x600));put16(sample,0xd4ee,rng.randrange(0x6000))
                if name in ('setup','initialize'):
                    native=(ctypes.c_uint8*SIZE).from_buffer(sample);t=Track();assert not lib.scr_track_init(ctypes.byref(t),native,SIZE);assert not lib.scr_track_load_segment(ctypes.byref(t),sample[0xd41d])
                    mode=sample[0xd46a];put16(sample,0xd40c,rng.randrange(max(1,mode<<8)));sample[0xd4be]=rng.randrange(32);sample[0xd4bf]=rng.randrange(32)
                case(name,sample)
            print('PASS',name,counts[name],flush=True)
    finally:machine.cleanup()
    report={'target':'PAL supplied embedded HUNK','hunk_sha256':hashlib.sha256(hunk).hexdigest(),'game_data_sha256':hashlib.sha256(game).hexdigest(),'native_library_sha256':hashlib.sha256(args.native_library.read_bytes()).hexdigest(),'addresses':{k:hex(v) for k,v in op.items()},'passed':counts,'total_passed':sum(counts.values()),'comparison':'all 408540 game-state bytes','called_leaf_stubs':[],'limitations':['Expanded track fixtures use separately validated native track module','PAL original executable; native NTSC constants separately tested','Isolated calls and bounded fixtures; not a whole race trace','Not PPC64 runtime evidence']}
    if args.output:args.output.write_text(json.dumps(report,indent=2)+'\n')
    print('PASS complete local opponent comparisons:',report['total_passed'])
if __name__=='__main__':main()
