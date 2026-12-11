"""Compare native local league data paths with supplied original 68000 code.

No bytes of the original executable are embedded. Most jobs execute complete
callee closures. Season promotion stubs only explicit text/cursor UI leaves;
all pairing/configuration, standings, random and swapping bodies execute.
"""
import argparse,ctypes,hashlib,json,random,struct
from pathlib import Path
from compare_68k_physics import BASES,CODE_BASE,GAME_BASE,SIZE,load_hunks

def unique(code,pattern):
    sites=[i for i in range(len(code)) if code.startswith(pattern,i)]
    if len(sites)!=1:raise ValueError(f'nonunique {pattern.hex()}:{sites}')
    return CODE_BASE+sites[0]
def a(op,offset):return bytes.fromhex(op)+struct.pack('>I',GAME_BASE+offset)
def main():
    from machine68k import CPUType,Machine
    p=argparse.ArgumentParser(description=__doc__);p.add_argument('hunk',type=Path);p.add_argument('game_data',type=Path);p.add_argument('native_library',type=Path)
    p.add_argument('--cases',type=int,default=256);p.add_argument('--output',type=Path);args=p.parse_args()
    hunk,game=args.hunk.read_bytes(),args.game_data.read_bytes();segments=load_hunks(hunk);code=segments[0]
    if len(game)!=SIZE or args.cases<1:raise ValueError('invalid input')
    config=unique(code,a('1039',0x50476)+bytes.fromhex('6700001a0a0000ff0600000c'))
    addresses={
        'initialize_tables':unique(code,bytes.fromhex('303c0000')+a('13c0',0xe335)+a('13c0',0x49567)),
        'game_configuration':config,
        'configure_players':unique(code,bytes.fromhex('4eb9')+struct.pack('>I',config)+a('4a39',0x50476)),
        'handicap':unique(code,bytes.fromhex('323c00004eb9')+struct.pack('>I',unique(code,a('3039',0x53ea4)+bytes.fromhex('e848')))+bytes.fromhex('0c0000a0')),
        'sort':unique(code,bytes.fromhex('4eb9')+struct.pack('>I',config)+a('267c',0xe30e)),
        'random_results':unique(code,a('207c',0x4c3f4)+a('227c',0xe2d2)+bytes.fromhex('323c000b')),
        'finish_season':unique(code,a('13fc0080',0x4acf6)+bytes.fromhex('123c000b')+a('207c',0xe2c2)),
        'load_player':unique(code,a('207c',0xd3f8)+bytes.fromhex('10fc0000')+a('b1fc',0xd6d0)),
    }
    find_player=unique(code,bytes.fromhex('123c000b')+a('227c',0xe2c2))
    finish_end=find_player
    ui_calls={struct.unpack_from('>I',code,i+2)[0] for i in range(addresses['finish_season']-CODE_BASE,finish_end-CODE_BASE-5) if code[i:i+2]==bytes.fromhex('4eb9')}
    ui_calls-={config,find_player}
    ui_labels={0x16c06:'setTextPosition',0x1c266:'renderLeagueText',0x1c89a:'renderMenuCursorAndAdvance',0x13b00:'renderTextString',0x1c9a4:'renderPlayerName'}
    if ui_calls!=set(ui_labels):raise ValueError(f'unexpected finish-season UI callees {ui_calls}')
    lib=ctypes.CDLL(str(args.native_library.resolve()));ptr=ctypes.POINTER(ctypes.c_uint8)
    for name in addresses:
        fn=getattr(lib,'scr_league_'+name);fn.argtypes=[ptr,ctypes.c_size_t]+([ctypes.c_void_p] if name=='finish_season' else []);fn.restype=ctypes.c_int
    machine=Machine(CPUType.M68000,2048);mem,cpu=machine.mem,machine.cpu
    for base,segment in zip(BASES,segments):mem.w_block(base,bytes(segment))
    for address in ui_calls:mem.w16(address,0x4e75)
    mem.w32(0,0x1f0000);mem.w32(4,CODE_BASE);cpu.execute(cpu.pulse_reset())
    end=machine.create_execute_end('league job returned');trap=machine.traps.alloc(lambda opcode,pc:end);mem.w16(0x1000,0xa000|trap)
    viewport=unique(code,a('33fc0400',0xd542))
    if code[viewport-CODE_BASE-6:viewport-CODE_BASE-4]!=bytes.fromhex('4eb9'):raise ValueError('missing matrix call')
    matrix=struct.unpack_from('>I',code,viewport-CODE_BASE-4)[0]
    audio=struct.unpack_from('>I',code,viewport-CODE_BASE+10)[0]
    palette_call=unique(code,bytes.fromhex('363c270f103c000010c051cbfffc'))+14
    if code[palette_call-CODE_BASE:palette_call-CODE_BASE+2]!=bytes.fromhex('4eb9'):raise ValueError('palette boundary mismatch')
    palette=struct.unpack_from('>I',code,palette_call-CODE_BASE+2)[0]
    mem.w16(matrix,0x4e75);mem.w16(audio,0x4e75);mem.w16(palette,0xa000|trap)
    rng=random.Random(0x6c6561677565);counts={name:0 for name in addresses}
    def fixture(index):
        sample=bytearray(game);sample[0xd3f8:0xd6d0]=rng.randbytes(0xd6d0-0xd3f8)
        sample[0xe2b6:0xe342]=rng.randbytes(0xe342-0xe2b6)
        sample[0x4953c]=0;sample[0x50476]=0;sample[0x50479]=11
        sample[0xe2ce]=index%4;sample[0xd45f]=index%4;sample[0xe335]=index%6
        sample[0xe2d0]=11 if index&4 else 0;sample[0xe327]=index%12;sample[0xe328]=(index+1)%12
        sample[0xe32c]=10+index%90;sample[0xe32d]=99-index%90
        sample[0x53ea2:0x53ea7]=rng.randbytes(5)
        perm=list(range(12));rng.shuffle(perm);sample[0xe2c2:0xe2ce]=bytes(perm)
        rng.shuffle(perm);sample[0xe30e:0xe31a]=bytes(perm)
        # Source scores are signed bytes. Cover wrapping counters and ties.
        for i in range(36):sample[0xe2de+i]=rng.randrange(256) if index%4 else 0
        sample[0xd4b4]=[0,0x40,0x80,0xc0][index%4]
        return sample
    def case(name,sample):
        expected_input=bytes(sample);mem.w_block(GAME_BASE,expected_input)
        for register in range(16):cpu.w_reg(register,0)
        cpu.w_sr(0x2000);cpu.w_sp(0x1f0000);mem.w32(0x1f0000,0x1000);cpu.w_pc(addresses[name])
        result=machine.execute(10000000)
        if result.result is not end:raise RuntimeError(f'{name} did not return pc={cpu.r_pc():#x}')
        expected=bytes(mem.r_block(GAME_BASE,SIZE));native=(ctypes.c_uint8*SIZE).from_buffer(sample)
        params=[native,SIZE]+([None] if name=='finish_season' else [])
        status=getattr(lib,'scr_league_'+name)(*params)
        if status or sample!=expected:
            diff=[(hex(i),sample[i],expected[i]) for i in range(SIZE) if sample[i]!=expected[i]]
            raise AssertionError(f'{name} case{counts[name]} status{status}: {diff[:30]}')
        counts[name]+=1
    for name in addresses:
        for index in range(args.cases):
            sample=fixture(index)
            if name=='load_player':sample[0x50479]=index%12
            case(name,sample)
    report={'tool':'machine68k 0.5.1 supplied original M68000 vs native local league jobs','input_sha256':hashlib.sha256(hunk).hexdigest(),'game_data_sha256':hashlib.sha256(game).hexdigest(),'native_library_sha256':hashlib.sha256(args.native_library.read_bytes()).hexdigest(),'entries':{k:hex(v) for k,v in addresses.items()},'passed':counts,'total_passed':sum(counts.values()),'comparison':'all 408540 game-data bytes after every job','source':'Vesuri/stuntcarracer tag1.1 StuntCarRacer.s 4177..4420,6687..6753,13395..13518','ui_leaves_stubbed_only_for_season_promotion':{k:hex(a) for a,k in ui_labels.items()},'load_player_boundaries':{'calculateTransformMatrices_RTS':hex(matrix),'disableAudio_RTS':hex(audio),'stop_at_loadPaletteColors_before_palette_CIA_segment_flags':hex(palette),'lineDrawingBuffer':'original clears actual private emulator BSS, excluded from game-data comparison; native owner allocates its own render scratch','clearGameDataSlot':'complete original body executed, including all12 possible human IDs and low slots12..15'},'limitations':['Season text/cursor leaves replaced by RTS in emulator RAM; their game writes and pixels are not compared','load_player excludes matrix/audio effects, stops before palette/CIA/segment-flag initialization and compares game bytes only, not BSS line buffer','No original WHDLoad obfuscated save-format compatibility claimed','Native event-driven season coordinator tested separately; no whole original race trace','No network or target-device behavior is established by these CPU comparisons']}
    if args.output:args.output.write_text(json.dumps(report,indent=2)+'\n')
    print('PASS local league original CPU comparisons',counts,'total',sum(counts.values()))
if __name__=='__main__':main()
