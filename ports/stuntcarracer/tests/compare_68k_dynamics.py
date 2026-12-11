"""Compare complete suspension/countdown/collision state with the supplied CPU.

playSample is replaced only in emulator RAM by RTS; its calls are recorded as
ordered events. The native module emits those events instead of accessing DMA.
This boundary excludes audio hardware, not suspension or countdown calculations.
"""
import argparse
import ctypes
import hashlib
import json
import random
import struct
from pathlib import Path
from compare_68k_physics import BASES,CODE_BASE,GAME_BASE,SIZE,Physics,load_hunks,locate
from compare_68k_track import Track


class Events(ctypes.Structure):
    _fields_=[('sample',ctypes.c_uint8*2),('count',ctypes.c_uint8)]


def main():
    from machine68k import CPUType,Machine
    p=argparse.ArgumentParser(description=__doc__)
    for name in ('hunk','game_data','native_library'):p.add_argument(name,type=Path)
    p.add_argument('--cases',type=int,default=1000)
    p.add_argument('--output',type=Path)
    args=p.parse_args()
    if args.cases<1:p.error('--cases must be positive')
    hunk=args.hunk.read_bytes();game=args.game_data.read_bytes()
    if len(game)!=SIZE:raise ValueError('bad recovered data size')
    segments=load_hunks(hunk);code=segments[0]
    addr=lambda n:struct.pack('>I',GAME_BASE+n)
    addresses={
        'countdown':locate(code,'1239',0xd4df,after=(10,bytes.fromhex('0c0100e6'))),
        'opponent_collision':locate(code,'4a39',0x557e0,after=(10,bytes.fromhex('5339')+addr(0x557e0))),
        'suspension':locate(code,'13fc0000',0xd47d,bytes.fromhex('13fc0000')+addr(0xd53a)),
        'steering':locate(code,'1239',0xd41c,bytes.fromhex('13c1')+addr(0xd485),
                          after=(18,bytes.fromhex('3839')+addr(0xd65a))),
    }
    sound=locate(code,'48e798c002400007e94041f9',0xcfca)
    lib=ctypes.CDLL(str(args.native_library.resolve()))
    lib.scr_physics_init.argtypes=[ctypes.POINTER(Physics),ctypes.POINTER(ctypes.c_uint8),ctypes.c_size_t,ctypes.c_int]
    lib.scr_dynamics_run.argtypes=[ctypes.POINTER(Physics),ctypes.c_int,ctypes.POINTER(Events)]
    lib.scr_dynamics_steering.argtypes=[ctypes.POINTER(Physics),ctypes.POINTER(Track)]
    lib.scr_track_init.argtypes=[ctypes.POINTER(Track),ctypes.POINTER(ctypes.c_uint8),ctypes.c_size_t]
    lib.scr_track_expand.argtypes=[ctypes.POINTER(Track),ctypes.c_uint]
    m=Machine(CPUType.M68000,2048);mem,cpu=m.mem,m.cpu
    for base,segment in zip(BASES,segments):mem.w_block(base,bytes(segment))
    original_sound=bytes(mem.r_block(sound,2));mem.w16(sound,0x4e75)
    mem.w32(0,0x1f0000);mem.w32(4,CODE_BASE);cpu.execute(cpu.pulse_reset())
    end=m.create_execute_end('returned');trap=m.traps.alloc(lambda op,pc:end);mem.w16(0x1000,0xa000|trap)
    calls=[]
    def hook(pc):
        if pc==sound:calls.append(cpu.r_reg(0)&255)
    cpu.set_instr_hook_callback(hook)
    rng=random.Random(0xd1a64);counts={};event_cases=0
    try:
        for operation,(name,entry) in enumerate(addresses.items()):
            for case in range(args.cases):
                sample=bytearray(game)
                track=None
                if name=='steering':
                    sample[0xd400:0xe338]=bytes(0xe338-0xd400);sample[0xe333]=case%8
                    native=(ctypes.c_uint8*SIZE).from_buffer(sample);track=Track()
                    if lib.scr_track_init(ctypes.byref(track),native,SIZE) or lib.scr_track_expand(ctypes.byref(track),case%8):
                        raise RuntimeError('real track expansion failed')
                sample[0xd400:0xdc00]=rng.randbytes(0x800)
                if name=='steering':sample[0xd41c]=case%sample[0xe31a]
                sample[0x53ea2:0x53ea7]=rng.randbytes(5)
                sample[0x539b6]=case%37;sample[0x557e0]=case%37
                # Exercise every countdown phase, not only random high timers.
                sample[0xd4df]=case&255
                sample[0xd500]=[0x0c,0xf4,0x28,0xd8][case%4]
                sample[0x555e2]=case&127
                sample[0x4953c]=case&1;sample[0xe322]=0x80 if case&2 else 0
                sample[0xe333]=case%8
                native=(ctypes.c_uint8*SIZE).from_buffer(sample);physics=Physics();events=Events()
                if lib.scr_physics_init(ctypes.byref(physics),native,SIZE,0)!=0:raise RuntimeError('init')
                mem.w_block(GAME_BASE,bytes(sample));calls.clear()
                for reg in range(16):cpu.w_reg(reg,0)
                cpu.w_sr(0x2000);cpu.w_sp(0x1f0000);mem.w32(0x1f0000,0x1000);cpu.w_pc(entry)
                execution=m.execute(100000)
                if execution.result is not end:raise RuntimeError(f'{name}: did not return pc={cpu.r_pc():#x}')
                expected=bytes(mem.r_block(GAME_BASE,SIZE))
                if name=='steering':
                    status=lib.scr_dynamics_steering(ctypes.byref(physics),ctypes.byref(track))
                else:status=lib.scr_dynamics_run(ctypes.byref(physics),operation,ctypes.byref(events))
                if status!=0:raise RuntimeError('native')
                if sample!=expected:
                    diffs=[(hex(i),a,b) for i,(a,b) in enumerate(zip(sample,expected)) if a!=b]
                    raise AssertionError(f'{name} case{case}: {len(diffs)} differences {diffs[:15]}')
                if list(events.sample)[:events.count]!=calls:raise AssertionError(f'{name} events case{case}')
                event_cases+=bool(calls)
            counts[name]=args.cases
            print(f'PASS {name}: {args.cases} complete-state and ordered-sound-event comparisons',flush=True)
    finally:
        cpu.set_instr_hook_callback(None);m.traps.free(trap);m.cleanup()
    result={'oracle':'machine68k0.5.1 / recovered PAL executable',
            'hunk_sha256':hashlib.sha256(hunk).hexdigest(),
            'game_data_sha256':hashlib.sha256(game).hexdigest(),
            'native_library_sha256':hashlib.sha256(args.native_library.read_bytes()).hexdigest(),
            'routine_addresses':{n:hex(a) for n,a in addresses.items()},
            'sound_boundary':{'address':hex(sound),'original_word':original_sound.hex(),'emulator_word':'4e75'},
            'passed_cases':counts,'total_cases':sum(counts.values()),'cases_emitting_audio':event_cases,
            'comparison':'all408540 data bytes and ordered playSample events after every call',
            'limitations':['playSample hardware/state internals excluded at recorded call boundary',
                           'No complete race trace or AROS/PPC64 runtime','PAL timestep39; zeroed entry registers']}
    if args.output:args.output.write_text(json.dumps(result,indent=2)+'\n')


if __name__=='__main__':main()
