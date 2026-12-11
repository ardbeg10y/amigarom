"""Compare the composed native 17-stage updateGamePhysics with original CPU.

The only excluded callee is playSample, replaced in emulator RAM by RTS and
recorded as ordered native audio events. Contact inputs use all8 real tracks.
"""
import argparse
import ctypes
import hashlib
import json
import random
import struct
from pathlib import Path
from compare_68k_physics import BASES,CODE_BASE,GAME_BASE,SIZE,Physics,load_hunks,locate
from compare_68k_track import Track,unique
from compare_68k_dynamics import Events


class Simulation(ctypes.Structure):
    _fields_=[('physics',Physics),('track',Track),('last_stage',ctypes.c_uint)]


def main():
    from machine68k import CPUType,Machine
    p=argparse.ArgumentParser(description=__doc__)
    for name in ('hunk','game_data','native_library'):p.add_argument(name,type=Path)
    p.add_argument('--cases',type=int,default=1000);p.add_argument('--output',type=Path)
    args=p.parse_args()
    if args.cases<1:p.error('--cases must be positive')
    hunk=args.hunk.read_bytes();game=args.game_data.read_bytes();segments=load_hunks(hunk);code=segments[0]
    if len(game)!=SIZE:raise ValueError('bad data size')
    matrices=locate(code,'2a7c',0xdb30);corners=locate(code,'3839',0xdb6e)
    heights=locate(code,'1239',0xd41c,bytes.fromhex('13c1')+struct.pack('>I',GAME_BASE+0xd485),
                   after=(18,bytes.fromhex('13fc0000')+struct.pack('>I',GAME_BASE+0xd49a)))
    entry=unique(code,b''.join(bytes.fromhex('4eb9')+struct.pack('>I',a) for a in (matrices,corners,heights)))
    sound=locate(code,'48e798c002400007e94041f9',0xcfca)
    lib=ctypes.CDLL(str(args.native_library.resolve()))
    lib.scr_simulation_init.argtypes=[ctypes.POINTER(Simulation),ctypes.POINTER(ctypes.c_uint8),ctypes.c_size_t,ctypes.c_int]
    lib.scr_simulation_physics.argtypes=[ctypes.POINTER(Simulation),ctypes.POINTER(Events)]
    lib.scr_simulation_spawn.argtypes=[ctypes.POINTER(Simulation),ctypes.c_uint8,ctypes.POINTER(Events)]
    lib.scr_simulation_prepare_frame.argtypes=[ctypes.POINTER(Simulation)]
    lib.scr_track_expand.argtypes=[ctypes.POINTER(Track),ctypes.c_uint]
    lib.scr_track_build_grid.argtypes=[ctypes.POINTER(Track)]
    lib.scr_track_load_segment.argtypes=[ctypes.POINTER(Track),ctypes.c_uint8]
    bases=[]
    for index in range(8):
        sample=bytearray(game);sample[0xd400:0xe338]=bytes(0xe338-0xd400);sample[0xe333]=index
        native=(ctypes.c_uint8*SIZE).from_buffer(sample);sim=Simulation()
        if lib.scr_simulation_init(ctypes.byref(sim),native,SIZE,0) or lib.scr_track_expand(ctypes.byref(sim.track),index):
            raise RuntimeError('native track init')
        if lib.scr_track_build_grid(ctypes.byref(sim.track)):raise RuntimeError('native grid init')
        bases.append(bytes(sample))
    m=Machine(CPUType.M68000,2048);mem,cpu=m.mem,m.cpu
    for base,segment in zip(BASES,segments):mem.w_block(base,bytes(segment))
    mem.w16(sound,0x4e75);mem.w32(0,0x1f0000);mem.w32(4,CODE_BASE);cpu.execute(cpu.pulse_reset())
    end=m.create_execute_end('full physics returned');trap=m.traps.alloc(lambda op,pc:end);mem.w16(0x1000,0xa000|trap)
    calls=[]
    def hook(pc):
        if pc==sound:calls.append(cpu.r_reg(0)&255)
    cpu.set_instr_hook_callback(hook)
    rng=random.Random(0x17a6e64);per_track=[0]*8;gated=[0,0]
    put16=lambda data,offset,value:struct.pack_into('>H',data,offset,value&65535)
    counts={}
    def execute(address,sample,d1=0):
        mem.w_block(GAME_BASE,bytes(sample));calls.clear()
        for reg in range(16):cpu.w_reg(reg,0)
        cpu.w_reg(1,d1);cpu.w_sr(0x2000);cpu.w_sp(0x1f0000);mem.w32(0x1f0000,0x1000);cpu.w_pc(address)
        result=m.execute(1000000)
        if result.result is not end:raise RuntimeError(f'did not return at {cpu.r_pc():#x}')
        return bytes(mem.r_block(GAME_BASE,SIZE))
    def check(sample,expected,label):
        if sample!=expected:
            diffs=[(hex(i),a,b) for i,(a,b) in enumerate(zip(sample,expected)) if a!=b]
            raise AssertionError(f'{label}: {len(diffs)} differences {diffs[:15]}')
    try:
        for case in range(args.cases):
            index=case%8;sample=bytearray(bases[index]);sample[0xd400:0xdc00]=rng.randbytes(0x800)
            native=(ctypes.c_uint8*SIZE).from_buffer(sample);sim=Simulation();events=Events()
            if lib.scr_simulation_init(ctypes.byref(sim),native,SIZE,0):raise RuntimeError('init')
            segment=(case//8)%sample[0xe31a];sample[0xd41c]=segment
            if lib.scr_track_load_segment(ctypes.byref(sim.track),segment):raise RuntimeError('segment')
            mode=sample[0xd46a]
            put16(sample,0xd55c,rng.choice((0,64,192,320,383)))
            put16(sample,0xd410,rng.choice((0,128,max(0,mode*256-128))))
            put16(sample,0xd5e4,rng.choice((-0x600,-0x100,0,0x100,0x600)))
            put16(sample,0xd5e8,rng.choice((-0x600,-0x100,0,0x100,0x600)))
            put16(sample,0xd5e6,rng.randrange(65536));sample[0xd472]=0x80 if case&1 else 0
            sample[0xd4df]=case&255;sample[0x557e0]=case%37;sample[0x539b6]=case%37
            mem.w_block(GAME_BASE,bytes(sample));calls.clear()
            for reg in range(16):cpu.w_reg(reg,0)
            cpu.w_sr(0x2000);cpu.w_sp(0x1f0000);mem.w32(0x1f0000,0x1000);cpu.w_pc(entry)
            execution=m.execute(1000000)
            if execution.result is not end:raise RuntimeError(f'full physics did not return pc={cpu.r_pc():#x}')
            expected=bytes(mem.r_block(GAME_BASE,SIZE))
            status=lib.scr_simulation_physics(ctypes.byref(sim),ctypes.byref(events))
            if status:raise RuntimeError(f'case{case} stage{sim.last_stage} native status{status}')
            if sample!=expected:
                diffs=[(hex(i),a,b) for i,(a,b) in enumerate(zip(sample,expected)) if a!=b]
                raise AssertionError(f'case{case} track{index}: {len(diffs)} differences {diffs[:15]}')
            if list(events.sample)[:events.count]!=calls:raise AssertionError(f'sound event case{case}')
            per_track[index]+=1;gated[case&1]+=1
        counts['complete_physics']=args.cases
        spawn_address=locate(code,'13c1',0xd485,bytes.fromhex('13c1')+struct.pack('>I',GAME_BASE+0xd41c)+bytes.fromhex('227c'))
        for case in range(args.cases):
            index=case%8;sample=bytearray(bases[index]);sample[0xd400:0xdb30]=rng.randbytes(0x730)
            native=(ctypes.c_uint8*SIZE).from_buffer(sample);sim=Simulation();events=Events()
            if lib.scr_simulation_init(ctypes.byref(sim),native,SIZE,0):raise RuntimeError('init')
            sample[0x4953c]=0;sample[0xe322]=0;sample[0xd4c4]=0x80 if case&1 else 0
            sample[0xd472]=0x80 if case&2 else 0
            segment=(case//8)%sample[0xe31a]
            expected=execute(spawn_address,sample,segment)
            status=lib.scr_simulation_spawn(ctypes.byref(sim),segment,ctypes.byref(events))
            if status:raise RuntimeError(f'spawn case{case} native status{status} stage{sim.last_stage}')
            check(sample,expected,f'spawn case{case}')
            if list(events.sample)[:events.count]!=calls:raise AssertionError('spawn sound events')
        counts['complete_spawn']=args.cases
        print(f'PASS complete initializePlayerAtSegment: {args.cases} full-state comparisons',flush=True)
        frame_address=locate(code,'103c000013c0',0xd4d5,bytes.fromhex('13c0')+struct.pack('>I',GAME_BASE+0xd4d6))-6
        clear_address=unique(code,bytes.fromhex('2649203c80000000')+bytes.fromhex('26c0')*7)-12
        clear_original=bytes(mem.r_block(clear_address,2));mem.w16(clear_address,0x4e75)
        for case in range(args.cases):
            index=case%8;sample=bytearray(bases[index]);native=(ctypes.c_uint8*SIZE).from_buffer(sample)
            sim=Simulation();events=Events()
            if lib.scr_simulation_init(ctypes.byref(sim),native,SIZE,0):raise RuntimeError('init')
            sample[0x4953c]=0;sample[0xe322]=0
            if lib.scr_simulation_spawn(ctypes.byref(sim),(case//8)%sample[0xe31a],ctypes.byref(events)):
                raise RuntimeError('frame spawn prep')
            for pos in (0xd5d8,0xd5e0):
                raw=int.from_bytes(sample[pos:pos+4],'big')
                struct.pack_into('>I',sample,pos,(raw+rng.randrange(-0x800000,0x800001))&0xffffffff)
            if case%10==0:struct.pack_into('>I',sample,0xd5d8,0xffffffff)
            sample[0xd442]=1
            expected=execute(frame_address,sample)
            status=lib.scr_simulation_prepare_frame(ctypes.byref(sim))
            if status:raise RuntimeError(f'frame prep native status{status}')
            check(sample,expected,f'practice frame prep case{case}')
        counts['practice_frame_preparation']=args.cases
        print(f'PASS practice processGameFrame state preparation: {args.cases} full-state comparisons',flush=True)
    finally:
        cpu.set_instr_hook_callback(None);m.traps.free(trap);m.cleanup()
    report={'oracle':'machine68k0.5.1 / original composed updateGamePhysics',
            'hunk_sha256':hashlib.sha256(hunk).hexdigest(),'game_data_sha256':hashlib.sha256(game).hexdigest(),
            'native_library_sha256':hashlib.sha256(args.native_library.read_bytes()).hexdigest(),
            'entry_address':hex(entry),'passed_cases':counts,'total_cases':sum(counts.values()),'cases_per_track':per_track,
            'spawn_address':hex(spawn_address),'practice_frame_address':hex(frame_address),
            'render_clear_boundary':{'address':hex(clear_address),'original_word':clear_original.hex()},
            'frame_processing_false_true':gated,
            'comparison':'all408540 statebytes and ordered soundevents after complete composed call',
            'limitations':['playSample DMA internals excluded; calls become native soundevents',
                           'Frame prep is practice-mode early-return path; clearRenderBuffers replaced by RTS in emulator RAM',
                           'No graphics queue, opponent AI or network-frame comparison',
                           'Isolated full physics calls from valid expanded track/contact states, not a race replay',
                           'No AROS/PPC64 runtime; PAL timestep39']}
    if args.output:args.output.write_text(json.dumps(report,indent=2)+'\n')
    print(f'PASS complete updateGamePhysics: {args.cases} full-state comparisons across8 tracks and both gates')


if __name__=='__main__':main()
