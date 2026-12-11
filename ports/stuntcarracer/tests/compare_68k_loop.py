"""Compare the source mainGameLoop catch-up byte counter and call order.

The four per-substep callees are replaced with RTS only in emulator RAM. This
validates scheduling, not an entire original race loop with all game jobs.
"""
import argparse
import ctypes
import hashlib
import json
import struct
from pathlib import Path
from compare_68k_physics import BASES,CODE_BASE,GAME_BASE,SIZE,load_hunks,locate


def main():
    from machine68k import CPUType,Machine
    p=argparse.ArgumentParser(description=__doc__)
    for name in ('hunk','game_data','native_library'):p.add_argument(name,type=Path)
    p.add_argument('--output',type=Path)
    args=p.parse_args();hunk=args.hunk.read_bytes();game=args.game_data.read_bytes()
    if len(game)!=SIZE:raise ValueError('bad recovered data length')
    segments=load_hunks(hunk);code=segments[0]
    entry=locate(code,'5339',0xd4ac,bytes.fromhex('13f9')+struct.pack('>II',GAME_BASE+0xd4a9,GAME_BASE+0xd442))
    start=entry-CODE_BASE
    callees=[]
    for index in range(4):
        pos=start+24+index*6
        if code[pos:pos+2]!=bytes.fromhex('4eb9'):raise ValueError('source catch-up call layout differs')
        callees.append(struct.unpack_from('>I',code,pos+2)[0])
    branch=start+56
    if code[branch]!=0x6a:raise ValueError('source catch-up BPL differs')
    boundary=CODE_BASE+branch+(4 if code[branch+1]==0 else 2)
    lib=ctypes.CDLL(str(args.native_library.resolve()))
    lib.scr_loop_source_step_count.argtypes=[ctypes.c_uint8];lib.scr_loop_source_step_count.restype=ctypes.c_uint
    m=Machine(CPUType.M68000,2048);mem,cpu=m.mem,m.cpu
    for base,segment in zip(BASES,segments):mem.w_block(base,bytes(segment))
    for target in callees:mem.w16(target,0x4e75)
    mem.w32(0,0x1f0000);mem.w32(4,CODE_BASE);cpu.execute(cpu.pulse_reset())
    end=m.create_execute_end('catch-up loop complete');trap=m.traps.alloc(lambda op,pc:end)
    original_boundary=bytes(mem.r_block(boundary,2));mem.w16(boundary,0xa000|trap)
    calls=[]
    def hook(pc):
        if pc in callees:calls.append(callees.index(pc))
    cpu.set_instr_hook_callback(hook)
    total_steps=0
    try:
        for frames in range(256):
            mem.w_block(GAME_BASE,game);mem.w8(GAME_BASE+0xd4a9,frames);mem.w8(GAME_BASE+0xd4ac,0)
            calls.clear()
            for reg in range(16):cpu.w_reg(reg,0)
            cpu.w_sr(0x2000);cpu.w_sp(0x1f0000);cpu.w_pc(entry)
            result=m.execute(1000000)
            if result.result is not end:raise RuntimeError('source catch-up did not reach boundary')
            count=lib.scr_loop_source_step_count(frames)
            if calls!=list(range(4))*count:raise AssertionError(f'frames{frames}: native{count} source calls{len(calls)}')
            if mem.r8(GAME_BASE+0xd4ac)!=255:raise AssertionError('source frame counter decrement')
            total_steps+=count
    finally:
        cpu.set_instr_hook_callback(None);m.traps.free(trap);m.cleanup()
    report={'oracle':'machine68k0.5.1 / supplied mainGameLoop catch-up section',
            'hunk_sha256':hashlib.sha256(hunk).hexdigest(),'game_data_sha256':hashlib.sha256(game).hexdigest(),
            'native_library_sha256':hashlib.sha256(args.native_library.read_bytes()).hexdigest(),
            'entry':hex(entry),'stop_boundary':hex(boundary),'original_boundary_word':original_boundary.hex(),
            'stubbed_callees':[hex(a) for a in callees],
            'call_order':['processPlayerInput','updateGamePhysics','updateEngineAudioPitch','processGameFrame'],
            'total_cases':256,'observed_substeps':total_steps,'observed_callee_invocations':total_steps*4,
            'comparison':'native stepcount vs original signed-byte catch-up count and four-callee order',
            'limitations':['Per-substep callees replaced by RTS only in emulator RAM',
                           'Stops before once-per-display jobs; not a complete original mainloop/race trace',
                           'No AROS/PPC64 execution']}
    if args.output:args.output.write_text(json.dumps(report,indent=2)+'\n')
    print(f'PASS original mainGameLoop catch-up: all256 bytecounts, {total_steps} substeps, exact four-callee order')


if __name__=='__main__':main()
