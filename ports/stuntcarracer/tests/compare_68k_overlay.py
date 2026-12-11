"""Compare native overlay asset conversion/blits with original 68000 execution.

Caller supplies recovered HUNK/data and a host library containing scr_overlay,
scr_data and scr_render. Sprite RGB presentation is not a hardware CPU oracle.
"""
import argparse
import ctypes
import hashlib
import json
import random
import struct
from pathlib import Path
from compare_68k_physics import BASES,CODE_BASE,GAME_BASE,SIZE,load_hunks,locate


class Object(ctypes.Structure):
    _fields_=[('offset',ctypes.c_uint32),('bytes',ctypes.c_uint32),('bitmap',ctypes.c_uint8)]


class Overlay(ctypes.Structure):
    _fields_=[('cache',ctypes.c_uint8*31400),('object',Object*52),
              ('sprites',ctypes.c_uint8*864),('used',ctypes.c_uint32),('ready',ctypes.c_uint32)]


def unique(code,pattern):
    positions=[i for i in range(len(code)) if code.startswith(pattern,i)]
    if len(positions)!=1:raise ValueError(f'nonunique pattern {pattern.hex()}: {positions}')
    return CODE_BASE+positions[0]


def main():
    from machine68k import CPUType,Machine
    p=argparse.ArgumentParser(description=__doc__)
    for name in ('hunk','game_data','native_library'):p.add_argument(name,type=Path)
    p.add_argument('--cases',type=int,default=1000)
    p.add_argument('--output',type=Path)
    args=p.parse_args()
    if not 1<=args.cases<=10000:p.error('--cases must be1..10000')
    hunk=args.hunk.read_bytes();game=args.game_data.read_bytes()
    if len(game)!=SIZE:raise ValueError('wrong game-data size')
    segments=load_hunks(hunk);code=segments[0]
    positions=[i for i in range(len(code)-12) if code[i:i+2]==bytes.fromhex('227c')
               and code[i+6:i+12]==bytes.fromhex('383c00004eb9')]
    if len(positions)!=1:raise ValueError(f'graphics init prologue candidates {positions}')
    init=CODE_BASE+positions[0]
    cache_address,=struct.unpack_from('>I',code,positions[0]+2)
    masked=locate(code,'2f053f0148e7000e024000ff3a00e540227c',0x5bdac)
    positioned=locate(code,'3f013f02024000ffe540227c',0x5bdac)
    # The positioned prologue contains exactly one LEA absolute fastRenderBuffer.
    start=positioned-CODE_BASE
    leas=[i for i in range(start,start+64) if code.startswith(bytes.fromhex('41f9'),i)]
    if len(leas)!=1:raise ValueError('fast render buffer operand is ambiguous')
    frame_address,=struct.unpack_from('>I',code,leas[0]+2)
    wheels=locate(code,'1039',0xd560,bytes.fromhex('d139')+struct.pack('>I',GAME_BASE+0xd4e3))
    sprite_table=locate(code,'227c',0x5bdac,bytes.fromhex('024000ffe540'))
    cockpit=unique(code,bytes.fromhex('103c000d4eb9')+struct.pack('>I',masked)+bytes.fromhex('103c000e'))
    suspension=locate(code,'123c0000363c0030247c',0x5ba6c)
    lib=ctypes.CDLL(str(args.native_library.resolve()))
    ptr8=ctypes.POINTER(ctypes.c_uint8)
    lib.scr_overlay_init.argtypes=[ctypes.POINTER(Overlay),ptr8,ctypes.c_size_t]
    signature=[ctypes.POINTER(Overlay),ptr8,ctypes.c_size_t,ptr8,ctypes.c_size_t,
               ctypes.c_uint,ctypes.c_uint16,ctypes.c_uint16]
    lib.scr_overlay_draw_masked.argtypes=signature
    lib.scr_overlay_draw_position.argtypes=signature
    lib.scr_overlay_update_wheels.argtypes=[ptr8,ctypes.c_size_t,ptr8]
    lib.scr_overlay_draw_gameplay_cockpit.argtypes=signature[:5]
    overlay=Overlay();native_original=(ctypes.c_uint8*SIZE).from_buffer_copy(game)
    if lib.scr_overlay_init(ctypes.byref(overlay),native_original,SIZE)!=0:raise RuntimeError('native graphics init')
    machine=Machine(CPUType.M68000,2048);mem,cpu=machine.mem,machine.cpu
    for base,data in zip(BASES,segments):mem.w_block(base,bytes(data))
    mem.w_block(GAME_BASE,game)
    mem.w32(0,0x1f0000);mem.w32(4,CODE_BASE);cpu.execute(cpu.pulse_reset())
    end=machine.create_execute_end('overlay routine returned')
    trap=machine.traps.alloc(lambda op,pc:end);mem.w16(0x1000,0xa000|trap)
    def reset():
        for reg in range(16):cpu.w_reg(reg,0)
        cpu.w_sr(0x2000);cpu.w_sp(0x1f0000);mem.w32(0x1f0000,0x1000)
    def execute(address,cycles=1000000):
        cpu.w_pc(address);result=machine.execute(cycles)
        if result.result is not end:raise RuntimeError(f'overlay routine did not return pc={cpu.r_pc():#x}')
    rng=random.Random(0x0be12a64);counts={};cockpit_boundary=None
    try:
        reset();execute(init,100000000)
        if bytes(overlay.cache)!=bytes(mem.r_block(cache_address,31400)):
            original=bytes(mem.r_block(cache_address,31400))
            differences=[i for i,(a,b) in enumerate(zip(overlay.cache,original)) if a!=b]
            raise AssertionError(f'bitmap cache: {len(differences)} differences {differences[:12]}')
        for object_id in range(52):
            if 37<=object_id<49:continue
            original_pointer=mem.r32(GAME_BASE+0x5bdac+object_id*4)
            if original_pointer!=cache_address+overlay.object[object_id].offset:
                raise AssertionError(f'bitmap object{object_id} cache pointer mismatch')
        sprite_address=mem.r32(GAME_BASE+0x5bdac+37*4)
        if bytes(overlay.sprites)!=bytes(mem.r_block(sprite_address,864)):
            raise AssertionError('hardware sprite headers/data/terminators differ')
        initialized=bytes(mem.r_block(GAME_BASE,SIZE))
        asset_validation={'bitmap_bytes':31400,'sprite_bytes':864,'bitmap_pointers':40,'cpu_calls':1}
        print('PASS graphics initialization: all31400 bitmap bytes +864 sprite bytes and40 bitmap pointers',flush=True)
        ids=[i for i in range(52) if not 37<=i<49]
        for name,address,method in [('masked',masked,lib.scr_overlay_draw_masked),
                                    ('positioned',positioned,lib.scr_overlay_draw_position)]:
            for case in range(args.cases):
                object_id=ids[case%len(ids)] if name=='masked' else 29+case%8
                sample=bytearray(initialized)
                width=struct.unpack_from('>H',sample,0x5ba6c+object_id*16+4)[0]+1
                full_height=struct.unpack_from('>H',sample,0x5ba6c+object_id*16+6)[0]+1
                height=rng.randrange(1,full_height+1)
                struct.pack_into('>H',sample,0x5ba6c+object_id*16+6,height-1)
                if name=='masked':x,y=rng.randrange(21-width),rng.randrange(201-height)
                else:x,y=rng.choice((-32,-1,0,15,16,24,31,32,33,47,253,254,255,272,287,288,319)),rng.choice((-16,-1,0,15,16,17,120,127,143,144,160))
                struct.pack_into('>HH',sample,0x5ba6c+object_id*16+8,x&65535,y&65535)
                struct.pack_into('>I',sample,0x5be8c,frame_address)
                before=rng.randbytes(32000);planar=bytearray(before)
                native=(ctypes.c_uint8*SIZE).from_buffer(sample);pixels=(ctypes.c_uint8*32000).from_buffer(planar)
                mem.w_block(GAME_BASE,bytes(sample));mem.w_block(frame_address,before)
                reset();cpu.w_reg(0,object_id);cpu.w_reg(4,x&65535);cpu.w_reg(5,y&65535);execute(address)
                expected=bytes(mem.r_block(frame_address,32000));state=bytes(mem.r_block(GAME_BASE,SIZE))
                if method(ctypes.byref(overlay),native,SIZE,pixels,32000,object_id,x&65535,y&65535)!=0:
                    raise RuntimeError(f'native{name} rejected case{case}')
                if planar!=expected:
                    differences=[i for i,(a,b) in enumerate(zip(planar,expected)) if a!=b]
                    raise AssertionError(f'{name} case{case} object{object_id} x{x} y{y}: '
                                         f'{len(differences)} planar differences {differences[:12]}')
                if sample!=state:
                    differences=[i for i,(a,b) in enumerate(zip(sample,state)) if a!=b]
                    raise AssertionError(f'{name} case{case}: state differences {differences[:12]}')
            counts[name]=args.cases
            print(f'PASS {name}: {args.cases} complete planar-buffer and game-state comparisons',flush=True)
        selected=[]
        def hook(pc):
            if pc==sprite_table:selected.append((cpu.r_reg(1)&65535,cpu.r_reg(0)&255))
        cpu.set_instr_hook_callback(hook)
        for case in range(args.cases):
            sample=bytearray(initialized)
            sample[0xd4db]=case%3;sample[0xd560]=rng.randrange(256);sample[0xd4e3]=rng.randrange(256)
            struct.pack_into('>H',sample,0xd630,rng.randrange(65536))
            struct.pack_into('>H',sample,0x5ba76,rng.randrange(65536))
            struct.pack_into('>H',sample,0x5baa6,rng.randrange(65536))
            native=(ctypes.c_uint8*SIZE).from_buffer(sample);indices=(ctypes.c_uint8*2)()
            mem.w_block(GAME_BASE,bytes(sample));selected.clear();reset();execute(wheels)
            expected=bytes(mem.r_block(GAME_BASE,SIZE))
            if lib.scr_overlay_update_wheels(native,SIZE,indices)!=0:raise RuntimeError('native wheel update')
            if sample!=expected or selected!=list(enumerate(indices)):
                raise AssertionError(f'wheel update case{case}: state/selected IDs mismatch')
        cpu.set_instr_hook_callback(None)
        counts['wheel_animation']=args.cases
        print(f'PASS wheel animation: {args.cases} complete game-state and selected sprite ID comparisons',flush=True)
        # Stop at the original message-update call, before that separate HUD
        # system executes. Suspension is an explicit caller-prepared boundary.
        original_suspension=bytes(mem.r_block(suspension,2)).hex();mem.w16(suspension,0x4e75)
        # The cockpit tail ends with JSR message, JSR copyFastRenderBuffer, RTS.
        tail_candidates=[]
        for pos in range(cockpit-CODE_BASE,min(len(code)-14,cockpit-CODE_BASE+256)):
            if code[pos:pos+2]==bytes.fromhex('4eb9') and code[pos+6:pos+8]==bytes.fromhex('4eb9') and code[pos+12:pos+14]==bytes.fromhex('4e75'):
                tail_candidates.append(pos)
        if len(tail_candidates)!=1:raise ValueError(f'cockpit tail candidates{tail_candidates}')
        message_address,=struct.unpack_from('>I',code,tail_candidates[0]+2)
        original_message=bytes(mem.r_block(message_address,2)).hex();mem.w16(message_address,0xa000|trap)
        cockpit_boundary={'suspension':{'address':hex(suspension),'original_word':original_suspension,'emulator_word':'4e75'},
                          'message_entry_stop':{'address':hex(message_address),'original_word':original_message,'emulator_word':hex(0xa000|trap)}}
        for case in range(args.cases):
            sample=bytearray(initialized);sample[0xd4db]=case%3;sample[0xd462]=case&1;sample[0xd469]=case%3
            struct.pack_into('>I',sample,0x5be8c,frame_address)
            before=rng.randbytes(32000);planar=bytearray(before)
            native=(ctypes.c_uint8*SIZE).from_buffer(sample);pixels=(ctypes.c_uint8*32000).from_buffer(planar)
            mem.w_block(GAME_BASE,bytes(sample));mem.w_block(frame_address,before);reset();execute(cockpit,2000000)
            expected=bytes(mem.r_block(frame_address,32000));state=bytes(mem.r_block(GAME_BASE,SIZE))
            if lib.scr_overlay_draw_gameplay_cockpit(ctypes.byref(overlay),native,SIZE,pixels,32000)!=0:raise RuntimeError('native cockpit tail')
            if planar!=expected or sample!=state:raise AssertionError(f'cockpit case{case}: framebuffer/state differs')
        counts['cockpit_tail']=args.cases
        print(f'PASS cockpit tail: {args.cases} complete planar and game-state comparisons',flush=True)
    finally:
        cpu.set_instr_hook_callback(None);machine.traps.free(trap);machine.cleanup()
    report={'oracle':'machine68k0.5.1 / supplied recovered68000 executable',
            'hunk_sha256':hashlib.sha256(hunk).hexdigest(),'game_data_sha256':hashlib.sha256(game).hexdigest(),
            'native_library_sha256':hashlib.sha256(args.native_library.read_bytes()).hexdigest(),
            'routine_addresses':{'initialize_graphics':hex(init),'masked':hex(masked),'positioned':hex(positioned),
                                 'wheel_animation':hex(wheels),'cockpit_tail':hex(cockpit)},
            'original_bitmap_cache':hex(cache_address),'original_fast_buffer':hex(frame_address),
            'original_sprite_buffer':hex(sprite_address),'native_bitmap_cache_used':overlay.used,
            'passed_cases':counts,'total_cases':sum(counts.values()),'asset_validation':asset_validation,
            'total_cpu_invocations':sum(counts.values())+1,'cockpit_boundaries':cockpit_boundary,
            'limits':['Isolated bitmap writes alias source fast/chip destinations to one buffer',
                      'Complete32000 planar bytes and408540 game bytes compared per blit/tail',
                      'Cockpit caller-prepared suspension and subsequent message HUD excluded at recorded boundaries',
                      'RGB sprite compositor is separate software interpretation, not hardware DMA/beam/copper execution',
                      'No AROS/PPC64 runtime validation']}
    if args.output:
        args.output.parent.mkdir(parents=True,exist_ok=True);args.output.write_text(json.dumps(report,indent=2)+'\n')


if __name__=='__main__':main()
