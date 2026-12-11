"""Compare primary font, lap-time display and speed bar with supplied 68k code.

Native single-frame presentation is compared with the selected original buffer.
No drawing body is substituted in the emulator.
"""
import argparse
import ctypes
import hashlib
import json
import random
import struct
from pathlib import Path
from compare_68k_physics import BASES,CODE_BASE,GAME_BASE,SIZE,load_hunks,locate


def main():
    from machine68k import CPUType,Machine
    p=argparse.ArgumentParser(description=__doc__)
    for name in ('hunk','game_data','native_library'):p.add_argument(name,type=Path)
    p.add_argument('--cases',type=int,default=1000);p.add_argument('--output',type=Path)
    a=p.parse_args();hunk=a.hunk.read_bytes();game=a.game_data.read_bytes();segments=load_hunks(hunk);code=segments[0]
    addr=lambda x:struct.pack('>I',GAME_BASE+x)
    character=locate(code,'4a39',0x4b143,bytes.fromhex('6700'))
    lap=locate(code,'13c2',0xd4e8,bytes.fromhex('13c0')+addr(0xd489))
    speed=locate(code,'3039',0xd630,bytes.fromhex('04401100'))
    message=locate(code,'4a39',0xd48e,bytes.fromhex('6b0000044e75'))
    distance=locate(code,'1039',0xd4ac)
    masked=locate(code,'2f053f0148e7000e024000ff3a00e540227c',0x5bdac)
    cells=[]
    for i in range(character-CODE_BASE,character-CODE_BASE+350,2):
        if code[i:i+2]==bytes.fromhex('2279'):cells.append(struct.unpack_from('>I',code,i+2)[0])
    if len(cells)!=3:raise ValueError(f'font framebuffer pointer layout differs: {cells}')
    lib=ctypes.CDLL(str(a.native_library.resolve()));p8=ctypes.POINTER(ctypes.c_uint8)
    for name,tail in [('character',[ctypes.c_uint8]),('lap_time',[ctypes.c_uint8,ctypes.c_uint,ctypes.c_uint]),('speedometer',[]),('message',[]),('distance',[ctypes.POINTER(ctypes.c_uint)])]:
        getattr(lib,'scr_hud_'+name).argtypes=[p8,ctypes.c_size_t,p8,ctypes.c_size_t,*tail]
    m=Machine(CPUType.M68000,2048);mem,cpu=m.mem,m.cpu
    for base,data in zip(BASES,segments):mem.w_block(base,bytes(data))
    frame=0x140000;mem.w32(cells[0],frame-32000);mem.w32(cells[1],frame)
    mem.w32(0,0x1f0000);mem.w32(4,CODE_BASE);cpu.execute(cpu.pulse_reset())
    end=m.create_execute_end('HUD returned');trap=m.traps.alloc(lambda op,pc:end);mem.w16(0x1000,0xa000|trap)
    mem.w16(masked,0x4e75);objects=[]
    def hook(pc):
        if pc==masked:objects.append(cpu.r_reg(0)&255)
    cpu.set_instr_hook_callback(hook)
    rng=random.Random(0x48d64);counts={}
    try:
        for name,entry in [('character',character),('lap_time',lap),('speedometer',speed),('message',message),('distance',distance)]:
            for case in range(a.cases):
                sample=bytearray(game);sample[0xd400:0xd600]=rng.randbytes(0x200)
                sample[0x4ab4a]=0;sample[0xd4bc]=0x80;sample[0xd472]=0;sample[0x4f024]=0x80
                struct.pack_into('>I',sample,cells[0]-GAME_BASE,frame-32000)
                struct.pack_into('>I',sample,cells[1]-GAME_BASE,frame)
                sample[0x4b13e]=case%44;sample[0x4b13f]=(case//44)%23
                sample[0xd46d]=case%8;sample[0xd46e]=case%3
                sample[0x4b143]=1 if case%16==0 else 0;sample[0x4b144]=case%2
                sample[0x4b12e:0x4b13e]=rng.randbytes(16)
                # Backspace0 would wrap to255, outside original drawing domain.
                value=case%256
                if value==127 and sample[0x4b13e]==0:sample[0x4b13e]=1
                row=case%4;slot=case%24;visible=0x80 if case&1 else 0
                if name=='lap_time':
                    sample[0x4b143]=0;sample[0xe208+slot]=case%10;sample[0xe220+slot]=case%0x60;sample[0xe238+slot]=case%0xa0
                if name=='speedometer':
                    struct.pack_into('>H',sample,0xd630,(case*67)&0xffff)
                    struct.pack_into('>H',sample,0xd520,case%128)
                if name=='message':
                    sample[0x4b143]=0;sample[0x4ff5a]=2 if case&1 else 4
                    sample[0x4ff5b]=[0,8,0x1c,0x3c,0x4c,0x54][case%6]
                    sample[0xd48e]=0x80 if case%8 else 0;sample[0xd4a4]=0x80 if case%16==0 else 0
                    sample[0xd46c]=[0,1,2,3,0x80][case%5];sample[0xd488]=case&1
                if name=='distance':
                    sample[0x4b143]=0;sample[0xd4ac]=case&255;sample[0xd4af]=0 if case&4 else 1
                    struct.pack_into('>H',sample,0xd538,(case*67)&0xffff)
                picture=bytearray(rng.randbytes(32000));native_picture=(ctypes.c_uint8*32000).from_buffer(picture)
                native=(ctypes.c_uint8*SIZE).from_buffer(sample)
                mem.w_block(GAME_BASE,bytes(sample));mem.w_block(frame,bytes(picture));mem.w_block(frame-32000,bytes(picture))
                for reg in range(16):cpu.w_reg(reg,0)
                cpu.w_reg(0,visible if name=='lap_time' else value);cpu.w_reg(1,row);cpu.w_reg(2,slot)
                cpu.w_sr(0x2000);cpu.w_sp(0x1f0000);mem.w32(0x1f0000,0x1000);cpu.w_pc(entry)
                objects.clear();result=m.execute(1000000)
                if result.result is not end:raise RuntimeError(f'{name} did not return pc{cpu.r_pc():#x}')
                expected=bytes(mem.r_block(GAME_BASE,SIZE));expected_picture=bytes(mem.r_block(frame,32000))
                leader=ctypes.c_uint()
                tail=[value] if name=='character' else [visible,row,slot] if name=='lap_time' else [ctypes.byref(leader)] if name=='distance' else []
                status=getattr(lib,'scr_hud_'+name)(native,SIZE,native_picture,32000,*tail)
                if status:raise RuntimeError(f'{name} case{case}: status{status}')
                if name=='distance' and objects!=([leader.value]*2 if leader.value else []):raise AssertionError('leader object event mismatch')
                if sample!=expected:
                    diff=[(hex(i),x,y) for i,(x,y) in enumerate(zip(sample,expected)) if x!=y]
                    raise AssertionError(f'{name} case{case}: state{diff[:12]}')
                if picture!=expected_picture:
                    diff=[(hex(i),x,y) for i,(x,y) in enumerate(zip(picture,expected_picture)) if x!=y]
                    raise AssertionError(f'{name} case{case}: pixels{diff[:12]}')
            counts[name]=a.cases;print(f'PASS {name}: {a.cases} full-state/planar comparisons',flush=True)
    finally:cpu.set_instr_hook_callback(None);m.traps.free(trap);m.cleanup()
    report={'oracle':'machine68k0.5.1 / original primary font, lap display, speedometer, messages and distance',
        'hunk_sha256':hashlib.sha256(hunk).hexdigest(),'game_data_sha256':hashlib.sha256(game).hexdigest(),
        'native_library_sha256':hashlib.sha256(a.native_library.read_bytes()).hexdigest(),
        'routine_addresses':{n:hex(x) for n,x in [('character',character),('lap_time',lap),('speedometer',speed),('message',message),('distance',distance)]},
        'distance_icon_leaf_stub':hex(masked),
        'passed_cases':counts,'total_cases':sum(counts.values()),'comparison':'all408540 gamebytes and selected32000-byte planar frame',
        'limitations':['Primary font only; bounded onscreen cursor domain',
                       'One native framebuffer replaces original buffer duplication',
                       'Distance icon leaf uses RAM-only RTS; ordered original object IDs compared','No AROS/PPC64 execution']}
    if a.output:a.output.write_text(json.dumps(report,indent=2)+'\n')


if __name__=='__main__':main()
