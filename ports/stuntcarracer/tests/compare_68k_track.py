"""Compare complete track expansion and geometry helpers against the supplied
68k game under machine68k 0.5.1. Requires an unsanitized host shared library
with scr_track.c and scr_physics.c. Caller supplies HUNK and recovered game data.
"""
import argparse
import ctypes
import hashlib
import json
import random
import struct
from pathlib import Path
from compare_68k_physics import BASES, CODE_BASE, GAME_BASE, SIZE, load_hunks


class Track(ctypes.Structure):
    _fields_ = [('data', ctypes.POINTER(ctypes.c_uint8)), ('size', ctypes.c_size_t),
                ('geometry_base', ctypes.c_uint32), ('track_offsets_offset', ctypes.c_uint32),
                ('fault', ctypes.c_int)]


def unique(code, pattern):
    sites=[i for i in range(len(code)) if code.startswith(pattern,i)]
    if len(sites)!=1: raise ValueError(f'nonunique signature {pattern.hex()}: {sites}')
    return CODE_BASE+sites[0]


def absolute(opcode, offset):
    return bytes.fromhex(opcode)+struct.pack('>I',GAME_BASE+offset)


def main():
    from machine68k import CPUType, Machine
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('hunk',type=Path);parser.add_argument('game_data',type=Path)
    parser.add_argument('native_library',type=Path);parser.add_argument('--output',type=Path)
    args=parser.parse_args()
    hunk,game=args.hunk.read_bytes(),args.game_data.read_bytes()
    if len(game)!=SIZE: raise ValueError('unexpected data size')
    segments=load_hunks(hunk);code=segments[0]
    addresses={
        'expand':unique(code,bytes.fromhex('1001e30014002479')+struct.pack('>I',GAME_BASE+SIZE+16)),
        'load_segment':unique(code,absolute('227c',0xddc0)+bytes.fromhex('1431100013c2')+struct.pack('>I',GAME_BASE+0xd479)),
        'get_point':unique(code,bytes.fromhex('14014a39')+struct.pack('>I',GAME_BASE+0xd479)),
        'interpolation':unique(code,absolute('3039',0xd58c)+bytes.fromhex('e1580440b10002800000ffff0680')+struct.pack('>I',GAME_BASE+0x10882)+bytes.fromhex('20401039')+struct.pack('>I',GAME_BASE+0xd479)),
        'advance':unique(code,absolute('1239',0xd485)+bytes.fromhex('5201')+absolute('b239',0xe31a)+bytes.fromhex('6d000006123c0000')),
        'retreat':unique(code,absolute('1239',0xd485)+bytes.fromhex('53016a00000a')),
        'build_grid':unique(code,bytes.fromhex('103c00ff')+absolute('207c',0xdb80)+bytes.fromhex('323c0000')),
        'lookup_grid':unique(code,absolute('1039',0xd406)+absolute('d039',0xd4d6)),
        'adjust_grid':unique(code,absolute('13c0',0xd41b)+absolute('13c2',0xd41a)),
        'position':unique(code,absolute('3039',0xd410)+absolute('1839',0xd46a)),
    }
    addresses['alternate_interpolation']=addresses['interpolation']-10
    if code[addresses['alternate_interpolation']-CODE_BASE:addresses['interpolation']-CODE_BASE] != absolute('33f9',0xd590)+struct.pack('>I',GAME_BASE+0xd58c):
        raise ValueError('alternate interpolation prefix differs')
    lib=ctypes.CDLL(str(args.native_library.resolve()))
    p8,p16=ctypes.POINTER(ctypes.c_uint8),ctypes.POINTER(ctypes.c_uint16)
    lib.scr_track_init.argtypes=[ctypes.POINTER(Track),p8,ctypes.c_size_t]
    lib.scr_track_expand.argtypes=[ctypes.POINTER(Track),ctypes.c_uint]
    lib.scr_track_load_segment.argtypes=[ctypes.POINTER(Track),ctypes.c_uint8]
    lib.scr_track_get_point.argtypes=[ctypes.POINTER(Track),ctypes.c_uint8,p16]
    lib.scr_track_read_interpolation.argtypes=[ctypes.POINTER(Track),ctypes.c_uint8,ctypes.c_int,p8]
    lib.scr_track_advance.argtypes=[ctypes.POINTER(Track),ctypes.c_int,p8]
    lib.scr_track_build_grid.argtypes=[ctypes.POINTER(Track)]
    lib.scr_track_lookup_grid.argtypes=[ctypes.POINTER(Track),p8,p8,ctypes.POINTER(ctypes.c_int)]
    lib.scr_track_adjust_grid.argtypes=[ctypes.POINTER(Track),ctypes.c_uint8,ctypes.c_uint8,ctypes.c_uint8,p8,p8]
    lib.scr_track_position.argtypes=[ctypes.POINTER(Track)]
    machine=Machine(CPUType.M68000,2048);mem,cpu=machine.mem,machine.cpu
    for base,segment in zip(BASES,segments):mem.w_block(base,bytes(segment))
    mem.w32(0,0x1f0000);mem.w32(4,CODE_BASE);cpu.execute(cpu.pulse_reset())
    end=machine.create_execute_end('track helper returned')
    trap=machine.traps.alloc(lambda opcode,pc:end);mem.w16(0x1000,0xa000|trap)
    mem.w32(GAME_BASE+SIZE+16,GAME_BASE+0x109a2)
    mem.w32(GAME_BASE+SIZE+20,GAME_BASE+0x10882)

    def call(name,d1=0,d2=0,a4=0,a5=0,d0=0):
        for reg in range(16):cpu.w_reg(reg,0)
        cpu.w_reg(0,d0);cpu.w_reg(1,d1);cpu.w_reg(2,d2);cpu.w_reg(12,a4);cpu.w_reg(13,a5)
        cpu.w_sr(0x2000);cpu.w_sp(0x1f0000);mem.w32(0x1f0000,0x1000)
        cpu.w_pc(addresses[name]);result=machine.execute(1000000)
        if result.result is not end:raise RuntimeError(f'{name} did not return at {cpu.r_pc():#x}')

    def compare(sample,description):
        expected=bytes(mem.r_block(GAME_BASE,SIZE))
        if sample!=expected:
            differences=[(hex(i),a,b) for i,(a,b) in enumerate(zip(sample,expected)) if a!=b]
            raise AssertionError(f'{description}: {len(differences)} differences {differences[:20]}')

    counts={name:0 for name in addresses}
    summaries=[]
    try:
        for track_index in range(8):
            for mode in range(4):
                sample=bytearray(game)
                sample[0xd400:0xe338]=bytes(0xe338-0xd400)
                sample[0xe333]=track_index;sample[0xe2d0]=0x80 if mode&1 else 0
                sample[0x50476]=1 if mode&2 else 0;sample[0xe335]=1 if mode&2 else 0
                sample[0x555e1]=0x64
                native=(ctypes.c_uint8*SIZE).from_buffer(sample);track=Track()
                if lib.scr_track_init(ctypes.byref(track),native,SIZE)!=0:raise RuntimeError('init failed')
                mem.w_block(GAME_BASE,bytes(sample));call('expand',track_index)
                status=lib.scr_track_expand(ctypes.byref(track),track_index)
                if status:raise AssertionError(f'expand track{track_index} mode{mode} native status{status}')
                compare(sample,f'expand track{track_index} mode{mode}');counts['expand']+=1
                n=sample[0xe31a]
                if mode==0:
                    summaries.append({'track':track_index,'segments':n,'expanded_state_sha256':hashlib.sha256(sample).hexdigest()})
                    mem.w_block(GAME_BASE,bytes(sample));call('build_grid')
                    if lib.scr_track_build_grid(ctypes.byref(track)):raise RuntimeError('grid init failed')
                    compare(sample,'build_grid');counts['build_grid']+=1
                    baseline=bytes(sample)
                    for vx,vy in ((0,0),(5,9),(255,255),(128,127)):
                        for x in range(16):
                            for y in range(16):
                                sample[:]=baseline
                                sample[0xd404]=vx;sample[0xd406]=vy
                                sample[0xd4d5]=x;sample[0xd4d6]=y
                                mem.w_block(GAME_BASE,bytes(sample));call('lookup_grid')
                                expected=(cpu.r_reg(1)&255,cpu.r_reg(0)&255,cpu.r_sr()&1)
                                coordinate,segment,outside=ctypes.c_uint8(),ctypes.c_uint8(),ctypes.c_int()
                                status=lib.scr_track_lookup_grid(ctypes.byref(track),ctypes.byref(coordinate),ctypes.byref(segment),ctypes.byref(outside))
                                if status or (coordinate.value,segment.value,outside.value)!=expected:
                                    raise AssertionError(f'lookup expected{expected} native{coordinate.value,segment.value,outside.value}')
                                compare(sample,'lookup_grid');counts['lookup_grid']+=1
                    for coordinate_value in range(256):
                        for x,z in ((0,0),(1,0),(0,1),(127,128),(128,127),(255,0),(0,255),(255,255),(128,128)):
                            sample[:]=baseline;mem.w_block(GAME_BASE,bytes(sample))
                            call('adjust_grid',d0=x,d1=coordinate_value,d2=z)
                            expected=(cpu.r_reg(1)&255,cpu.r_reg(0)&255)
                            coordinate,segment=ctypes.c_uint8(),ctypes.c_uint8()
                            status=lib.scr_track_adjust_grid(ctypes.byref(track),coordinate_value,x,z,ctypes.byref(coordinate),ctypes.byref(segment))
                            if status or (coordinate.value,segment.value)!=expected:
                                raise AssertionError(f'adjust expected{expected} native{coordinate.value,segment.value}')
                            compare(sample,'adjust_grid');counts['adjust_grid']+=1
                    if track_index==0:
                        rng=random.Random(0x68000abc)
                        position_cases=[(word,mode_value,reverse) for word in (0,1,63,64,255,256,32767,32768,65535)
                                        for mode_value in (0,1,2,127,128,255) for reverse in (0,0x7f,0x80,0xff)]
                        position_cases += [(rng.randrange(65536),rng.randrange(256),rng.randrange(256)) for _ in range(4096)]
                        for word,mode_value,reverse in position_cases:
                            sample[:]=baseline;struct.pack_into('>H',sample,0xd410,word)
                            sample[0xd46a]=mode_value;sample[0xd532]=reverse
                            mem.w_block(GAME_BASE,bytes(sample));call('position')
                            if lib.scr_track_position(ctypes.byref(track)):raise RuntimeError('position failed')
                            compare(sample,'position');counts['position']+=1
                    sample[:]=baseline
                for segment in range(n):
                    mem.w_block(GAME_BASE,bytes(sample));call('load_segment',segment)
                    if lib.scr_track_load_segment(ctypes.byref(track),segment)!=0:raise RuntimeError('load config failed')
                    compare(sample,f'config track{track_index} mode{mode} segment{segment}');counts['load_segment']+=1
                    # Primary/alternate geometry pointers are actual CPU test
                    # addresses; the native interface resolves data offsets.
                    def curve(word):return 0x10882+((int.from_bytes(word,'little')-0xb100)&65535)
                    primary=curve(sample[0xd58c:0xd58e]);alternate=curve(sample[0xd590:0xd592])
                    for index in range(sample[0xd497]):
                        mem.w_block(GAME_BASE,bytes(sample));call('get_point',index,a4=GAME_BASE+primary,a5=GAME_BASE+alternate)
                        expected=cpu.r_reg(0)&65535;out=ctypes.c_uint16()
                        if lib.scr_track_get_point(ctypes.byref(track),index,ctypes.byref(out)) or out.value!=expected:
                            raise AssertionError(f'point track{track_index} segment{segment} index{index}: native{out.value} CPU{expected}')
                        compare(sample,'get point');counts['get_point']+=1
                    for alternate_flag in (0,1):
                        for index in (0,sample[0xd46a]):
                            mem.w_block(GAME_BASE,bytes(sample));name='alternate_interpolation' if alternate_flag else 'interpolation'
                            call(name,d2=index);expected=cpu.r_reg(0)&255;out=ctypes.c_uint8()
                            if lib.scr_track_read_interpolation(ctypes.byref(track),index,alternate_flag,ctypes.byref(out)) or out.value!=expected:
                                raise AssertionError(f'interpolation track{track_index} segment{segment}: native{out.value} CPU{expected}')
                            compare(sample,'interpolation');counts[name]+=1
                    for previous in (0,1):
                        sample[0xd485]=segment;mem.w_block(GAME_BASE,bytes(sample))
                        name='retreat' if previous else 'advance';call(name)
                        out=ctypes.c_uint8()
                        if lib.scr_track_advance(ctypes.byref(track),previous,ctypes.byref(out)) or out.value!=(cpu.r_reg(1)&255):
                            raise AssertionError('advance mismatch')
                        compare(sample,name);counts[name]+=1
            print(f'PASS original track {track_index}: all 4 state/difficulty modes and {n} segment configurations',flush=True)
    finally:
        machine.traps.free(trap);machine.cleanup()
    report={'oracle':'machine68k 0.5.1 / Musashi 68000; supplied recovered PAL HUNK',
            'hunk_sha256':hashlib.sha256(hunk).hexdigest(),'game_data_sha256':hashlib.sha256(game).hexdigest(),
            'native_library_sha256':hashlib.sha256(args.native_library.read_bytes()).hexdigest(),
            'routine_addresses':{name:hex(address) for name,address in addresses.items()},
            'passed_cases':counts,'total_cases':sum(counts.values()),'tracks':summaries,
            'comparison':'all 408540 game-state bytes plus get-point/interpolation return values',
            'limitations':['No native AROS/PPC64 execution','Original8 track tables only; TNT is not covered',
                           'Isolated helper calls; not a complete gameplay trace']}
    if args.output:args.output.write_text(json.dumps(report,indent=2)+'\n')


if __name__=='__main__':main()
