"""Compare original transferLapRecords against native tables and all game bytes.

No called leaf is stubbed. The optional WHDLoad save callback stays null in
the original zero-initialized BSS. No executable bytes are embedded here.
"""
import argparse
import ctypes as C
import hashlib
import json
import random
import struct
from pathlib import Path
from compare_68k_physics import BASES,CODE_BASE,GAME_BASE,SIZE,load_hunks

class Records(C.Structure):
    _fields_=[('lap',C.c_uint8*256),('race',C.c_uint8*256)]

def main():
    from machine68k import Machine,CPUType
    p=argparse.ArgumentParser(description=__doc__)
    for name in ('hunk','game_data','native_library'):p.add_argument(name,type=Path)
    p.add_argument('--cases',type=int,default=2000);p.add_argument('--output',type=Path)
    args=p.parse_args();hunk=args.hunk.read_bytes();game=args.game_data.read_bytes()
    if len(game)!=SIZE:raise ValueError('wrong game data size')
    segments=load_hunks(hunk);code=segments[0]
    def absolute(op,offset):return bytes.fromhex(op)+struct.pack('>I',GAME_BASE+offset)
    pattern=absolute('13c0',0xd41b)+absolute('1239',0xe333)+absolute('227c',0x561c2)
    sites=[i for i in range(len(code)) if code.startswith(pattern,i)]
    if len(sites)!=1:raise ValueError('record entry signature changed')
    entry=sites[0]
    tables=[]
    for i in range(entry,entry+200):
        if code[i:i+2]==bytes.fromhex('227c'):
            address=struct.unpack_from('>I',code,i+2)[0]
            if BASES[4]<=address<BASES[4]+len(segments[4]) and address not in tables:tables.append(address)
    if len(tables)!=2:raise ValueError('original record tables ambiguous')
    machine=Machine(CPUType.M68000,2048);mem,cpu=machine.mem,machine.cpu
    for base,segment in zip(BASES,segments):mem.w_block(base,bytes(segment))
    mem.w32(0,0x1f0000);mem.w32(4,CODE_BASE);cpu.execute(cpu.pulse_reset())
    end=machine.create_execute_end('records returned');trap=machine.traps.alloc(lambda opcode,pc:end);mem.w16(0x1000,0xa000|trap)
    lib=C.CDLL(str(args.native_library.resolve()));lib.scr_records_transfer.argtypes=[C.POINTER(Records),C.POINTER(C.c_uint8),C.c_size_t,C.c_int]
    rng=random.Random(0x7265636f726473);counts={'load':0,'store':0}
    try:
        for index in range(args.cases):
            sample=bytearray(game);track=index%8;load=(index//8)&1
            sample[0xe333]=track;sample[0xe2d0]=11 if (index//16)&1 else 0
            sample[0x50548:0x50554]=rng.randbytes(12);sample[0x50555:0x50561]=rng.randbytes(12)
            for address in (0xe216,0xe217,0xe22e,0xe22f,0xe246,0xe247):sample[address]=rng.randrange(256)
            records=Records();C.memmove(C.byref(records),rng.randbytes(512),512)
            mem.w_block(GAME_BASE,bytes(sample));mem.w_block(tables[0],bytes(records.lap));mem.w_block(tables[1],bytes(records.race))
            for reg in range(16):cpu.w_reg(reg,0)
            cpu.w_reg(0,0x80 if load else 0);cpu.w_sr(0x2000);cpu.w_sp(0x1f0000);mem.w32(0x1f0000,0x1000);cpu.w_pc(CODE_BASE+entry)
            execution=machine.execute(1000000)
            if execution.result is not end:raise RuntimeError('original record routine did not return')
            expected=bytes(mem.r_block(GAME_BASE,SIZE));expected_tables=bytes(mem.r_block(tables[0],256))+bytes(mem.r_block(tables[1],256))
            native=(C.c_uint8*SIZE).from_buffer(sample)
            status=lib.scr_records_transfer(C.byref(records),native,SIZE,load)
            if status or sample!=expected or bytes(records)!=expected_tables:
                differences=[(hex(i),a,b) for i,(a,b) in enumerate(zip(sample,expected)) if a!=b]
                raise AssertionError((index,status,differences[:12],bytes(records)==expected_tables))
            counts['load' if load else 'store']+=1
    finally:machine.cleanup()
    report={'operation':'original transferLapRecords vs native','passed':args.cases,'cases':counts,
        'hunk_sha256':hashlib.sha256(hunk).hexdigest(),'game_data_sha256':hashlib.sha256(game).hexdigest(),
        'native_library_sha256':hashlib.sha256(args.native_library.read_bytes()).hexdigest(),
        'native_source_sha256':hashlib.sha256((Path(__file__).parent.parent/'src/scr_records.c').read_bytes()).hexdigest(),
        'entry':hex(CODE_BASE+entry),'tables':[hex(x) for x in tables],
        'comparison':'all 408540 game bytes plus both complete 256-byte record tables',
        'leaf_stubs':[],'limits':['optional WHDLoad callback is null in original BSS','controlled routine calls, not whole-game or target runtime evidence']}
    if args.output:args.output.write_text(json.dumps(report,indent=2)+'\n')
    print('PASS',args.cases,'original record transfers; full game and both tables')
if __name__=='__main__':main()
