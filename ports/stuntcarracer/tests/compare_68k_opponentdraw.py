"""Compare recovered opponent shape preparation and ordered draw dispatch.
Contract tests expose projection/edge/quad leaves; --integrated additionally
executes all leaves and compares complete state, edges, queue and framebuffer.
"""
import argparse,ctypes,hashlib,json,random,struct
from pathlib import Path
from compare_68k_physics import BASES,CODE_BASE,GAME_BASE,SIZE,load_hunks
from compare_68k_overlay import unique

class Opponent(ctypes.Structure):pass
P=ctypes.POINTER(Opponent)
PROJECT=ctypes.CFUNCTYPE(ctypes.c_int,P,ctypes.c_uint16,ctypes.c_uint16,ctypes.c_void_p)
EDGE=PROJECT
QUAD=ctypes.CFUNCTYPE(ctypes.c_int,P,ctypes.POINTER(ctypes.c_uint32),ctypes.c_uint8,ctypes.c_void_p)
Opponent._fields_=[('game',ctypes.POINTER(ctypes.c_uint8)),('size',ctypes.c_size_t),
                   ('queue',ctypes.POINTER(ctypes.c_uint8)),('queue_size',ctypes.c_size_t),
                   ('project',PROJECT),('edge',EDGE),('quad',QUAD),('user',ctypes.c_void_p)]
class Visibility(ctypes.Structure):
    _fields_=[('data',ctypes.POINTER(ctypes.c_uint8)),('size',ctypes.c_size_t),
              ('edges',ctypes.c_uint8*10272),('queue',ctypes.c_uint8*0x670),
              ('render_buffer',ctypes.c_uint8*0x80),('segment_geometry',ctypes.c_uint8*0x4b0),
              ('segment_data',ctypes.c_uint32*0x50),('edge_used',ctypes.c_size_t),('fault',ctypes.c_int)]
class Trackdraw(ctypes.Structure):
    _fields_=[('edges',ctypes.POINTER(ctypes.c_uint8)),('edges_size',ctypes.c_size_t),('edge_used',ctypes.c_size_t),
              ('edge_base',ctypes.c_uint32),('planar',ctypes.POINTER(ctypes.c_uint8)),('planar_size',ctypes.c_size_t),
              ('track_rendering_enable',ctypes.c_uint8),('game',ctypes.POINTER(ctypes.c_uint8)),
              ('game_size',ctypes.c_size_t),('pixels',ctypes.c_size_t)]
def a(op,o):return bytes.fromhex(op)+struct.pack('>I',GAME_BASE+o)
def main():
    from machine68k import CPUType,Machine
    p=argparse.ArgumentParser(description=__doc__)
    for name in ('hunk','game_data','native_library'):p.add_argument(name,type=Path)
    p.add_argument('--cases',type=int,default=2000);p.add_argument('--output',type=Path)
    p.add_argument('--integrated',action='store_true',help='also execute all projection/edge/quad leaves; library must include visibility/trackdraw')
    args=p.parse_args()
    hunk,game=args.hunk.read_bytes(),args.game_data.read_bytes()
    if len(game)!=SIZE:raise ValueError('wrong game size')
    segments=load_hunks(hunk);code=segments[0]
    prepare=unique(code,a('3039',0xd864)+a('3639',0xd686)+bytes.fromhex('06430050'))
    render=unique(code,a('3039',0xd538)+bytes.fromhex('0c40000a'))-10
    projectsite=unique(code,bytes.fromhex('143c000a123c00f44eb9'))-CODE_BASE
    project,=struct.unpack_from('>I',code,projectsite+10)
    edgesite=unique(code,bytes.fromhex('323c0118343c011c4eb9'))-CODE_BASE
    edge,=struct.unpack_from('>I',code,edgesite+10)
    # End the search at the routine's restored queue offset / RTS.
    end=unique(code,bytes.fromhex('13fc0000')+struct.pack('>I',GAME_BASE+0xd438)+bytes.fromhex('33df')+struct.pack('>I',GAME_BASE+0x59a48))+16
    calls={struct.unpack_from('>I',code,i+2)[0] for i in range(render-CODE_BASE,end-CODE_BASE-5)
           if code[i:i+2]==bytes.fromhex('4eb9')}-{prepare}
    if len(calls)!=1:raise ValueError(f'quad address mismatch {calls}')
    quad=calls.pop()
    # renderCommandQueue's absolute address is the LEA A4 in this routine.
    lead=next(i for i in range(render-CODE_BASE,end-CODE_BASE-5) if code[i:i+2]==bytes.fromhex('287c'))
    queue_address,=struct.unpack_from('>I',code,lead+2)
    lib=ctypes.CDLL(str(args.native_library.resolve()))
    lib.scr_opponentdraw_prepare.argtypes=[P];lib.scr_opponentdraw_render.argtypes=[P]
    machine=Machine(CPUType.M68000,2048);mem,cpu=machine.mem,machine.cpu
    for base,segment in zip(BASES,segments):mem.w_block(base,bytes(segment))
    for address in (project,edge,quad):mem.w16(address,0x4e75)
    mem.w32(0,0x1f0000);mem.w32(4,CODE_BASE);cpu.execute(cpu.pulse_reset())
    finished=machine.create_execute_end('opponent shape returned');trap=machine.traps.alloc(lambda op,pc:finished);mem.w16(0x1000,0xa000|trap)
    original=[];native=[]
    def edge_values(read,index_a,index_b):
        return (read(0x59a48),index_a,index_b,
                read(0xd8b0+index_a),read(0xd9f0+index_a),read(0xd8b0+index_b),read(0xd9f0+index_b))
    def hook(pc):
        if pc==project:original.append(('project',cpu.r_reg(1)&65535,cpu.r_reg(2)&65535))
        elif pc==edge:
            original.append(('edge',*edge_values(lambda i:mem.r16(GAME_BASE+i),cpu.r_reg(1)&65535,cpu.r_reg(2)&65535)))
            # drawClippedLine's source return contract clears both words. A
            # plain RTS would leave D1 highbyte1 and change later MOVE.B #F6.
            cpu.w_reg(1,0);cpu.w_reg(2,0)
        elif pc==quad:
            original.append(('quad',tuple(cpu.r_reg(i+8) for i in range(4)),mem.r8(GAME_BASE+0x57d75),
                             mem.r16(GAME_BASE+0x59a48),mem.r8(GAME_BASE+0xd438),cpu.r_reg(6),cpu.r_reg(7)))
    cpu.set_instr_hook_callback(hook)
    @PROJECT
    def native_project(context,index,pair,user):native.append(('project',index,pair));return 0
    @EDGE
    def native_edge(context,index_a,index_b,user):
        g=context.contents.game
        native.append(('edge',*edge_values(lambda i:(g[i]<<8)|g[i+1],index_a,index_b)));return 0
    @QUAD
    def native_quad(context,handles,color,user):
        g=context.contents.game
        d6=(0xffff0000 if color&1 else 0)|(65535 if color&2 else 0)
        d7=(0xffff0000 if color&4 else 0)|(65535 if color&8 else 0)
        native.append(('quad',tuple(handles[i] for i in range(4)),g[0x57d75],
                       (g[0x59a48]<<8)|g[0x59a49],g[0xd438],d6,d7));return 0
    rng=random.Random(0x0cc0a);counts={'prepare':0,'render':0};edges_count=quads_count=0
    integrated_report=None
    try:
        for name,address in (('prepare',prepare),('render',render)):
            for index in range(args.cases):
                sample=bytearray(game);sample[0xd562:0xdb20]=rng.randbytes(0xdb20-0xd562)
                sample[0xd438]=rng.randrange(256);sample[0xd4b8]=(0,0,0,128)[index%4]
                sample[0xd4ba]=(0,0,1)[index%3]
                struct.pack_into('>H',sample,0xd538,(9,10,3199,3200,32767,32768,65535,100)[index%8])
                struct.pack_into('>H',sample,0xd4ec,(27,28,228,229,65535,100)[index%6])
                struct.pack_into('>H',sample,0x59a48,rng.randrange(65536))
                queue=bytearray(rng.randbytes(0x670))
                for offset in range(0x5f0,0x670,4):
                    handle=(0 if rng.randrange(10)==0 else 0x1000+rng.randrange(1,1000)*2)
                    flags=rng.choice((0,0,0,1,2,4,8,15,16,128))
                    struct.pack_into('>I',queue,offset,(flags<<24)|handle)
                g=(ctypes.c_uint8*SIZE).from_buffer(sample);q=(ctypes.c_uint8*len(queue)).from_buffer(queue)
                context=Opponent(g,SIZE,q,len(queue),native_project,native_edge,native_quad,None)
                mem.w_block(GAME_BASE,bytes(sample));mem.w_block(queue_address,bytes(queue))
                for register in range(16):cpu.w_reg(register,0)
                cpu.w_sr(0x2000);cpu.w_sp(0x1f0000);mem.w32(0x1f0000,0x1000);cpu.w_pc(address)
                original.clear();native.clear();result=machine.execute(5000000)
                if result.result is not finished:raise RuntimeError(f'original not returned {cpu.r_pc():#x}')
                status=getattr(lib,'scr_opponentdraw_'+name)(ctypes.byref(context))
                expected=bytes(mem.r_block(GAME_BASE,SIZE))
                if status or sample!=expected or native!=original:
                    diff=[(hex(i),v,expected[i]) for i,v in enumerate(sample) if v!=expected[i]]
                    trace=[(i,v,original[i] if i<len(original) else None) for i,v in enumerate(native) if i>=len(original) or v!=original[i]]
                    raise AssertionError(f'{name} case{index} status{status}: state{diff[:12]} calls{trace[:3]} lengths{len(native)}/{len(original)}')
                if queue!=mem.r_block(queue_address,len(queue)):raise AssertionError('queue bytes changed')
                edges_count+=sum(v[0]=='edge' for v in native);quads_count+=sum(v[0]=='quad' for v in native);counts[name]+=1
            print(f'PASS {name}: {counts[name]} complete game-state +ordered projection/edge/quad traces',flush=True)
        if args.integrated:
            cpu.set_instr_hook_callback(None)
            for address in (project,edge,quad):mem.w_block(address,bytes(code[address-CODE_BASE:address-CODE_BASE+2]))
            clear_site=unique(code,bytes.fromhex('227c')+struct.pack('>I',queue_address)+bytes.fromhex('2649'))-CODE_BASE
            edge_address,=struct.unpack_from('>I',code,clear_site-4)
            vp=ctypes.POINTER(Visibility);p8=ctypes.POINTER(ctypes.c_uint8)
            lib.scr_visibility_init.argtypes=[vp,p8,ctypes.c_size_t]
            lib.scr_visibility_clear.argtypes=[vp]
            lib.scr_visibility_update_coordinate.argtypes=[vp,ctypes.POINTER(ctypes.c_uint16),ctypes.c_uint16]
            lib.scr_visibility_line.argtypes=[vp,ctypes.c_uint16,ctypes.c_uint16]
            lib.scr_trackdraw_quad.argtypes=[ctypes.POINTER(Trackdraw),ctypes.POINTER(ctypes.c_uint32),ctypes.c_uint]
            pixels=0;edge_bytes=0
            for index in range(args.cases):
                sample=bytearray(game)
                sample[0xd438]=0;sample[0xd477]=0;sample[0xd48f]=128 if index%4==0 else 0;sample[0xd4b8]=0;sample[0xd4ba]=index%3==0
                struct.pack_into('>H',sample,0xd538,1000);struct.pack_into('>H',sample,0xd4ec,(27,28,100,228,229)[index%5])
                struct.pack_into('>H',sample,0x59a48,0x80)
                struct.pack_into('>h',sample,0xd52e,rng.randrange(-800,801));struct.pack_into('>h',sample,0xd542,rng.randrange(-500,501))
                struct.pack_into('>H',sample,0xd4fa,100)
                sine,cosine=((0,32767),(32767,0),(0,32768),(32768,0),(23170,23170),(23170,42366),(42366,42366),(42366,23170))[index%8]
                struct.pack_into('>HH',sample,0xdb50,sine,cosine)
                for offset in (0xd864,0xd866,0xd868,0xd86a):struct.pack_into('>H',sample,offset,rng.randrange(60,161))
                struct.pack_into('>hhh',sample,0xd686,20,40,60)
                depth=rng.randrange(600,5000);x=rng.randrange(-150,151)
                for pair,dx,dz in ((10,-20,-30),(14,20,-30),(16,-20,30),(20,20,30)):
                    struct.pack_into('>h',sample,0xd68e+pair,x+dx);struct.pack_into('>H',sample,0xd68e+0x20+pair,depth+dz)
                struct.pack_into('>I',sample,0x5be90,0x140000+0x284)
                native_game=(ctypes.c_uint8*SIZE).from_buffer(sample);visibility=Visibility()
                if lib.scr_visibility_init(ctypes.byref(visibility),native_game,SIZE) or lib.scr_visibility_clear(ctypes.byref(visibility)):raise RuntimeError('visibility init')
                struct.pack_into('>H',sample,0x59a48,0x80)
                frame=bytearray(rng.randbytes(32000));native_frame=(ctypes.c_uint8*32000).from_buffer(frame)
                draw=Trackdraw(visibility.edges,len(visibility.edges),0,0x1000,native_frame,32000,128,native_game,SIZE,0)
                @PROJECT
                def integrated_project(context,coordinate,pair,user):
                    coordinate_word=ctypes.c_uint16(coordinate)
                    return lib.scr_visibility_update_coordinate(ctypes.byref(visibility),ctypes.byref(coordinate_word),pair)
                @EDGE
                def integrated_edge(context,from_index,to_index,user):return lib.scr_visibility_line(ctypes.byref(visibility),from_index,to_index)
                @QUAD
                def integrated_quad(context,handles,color,user):
                    draw.edge_used=visibility.edge_used;draw.track_rendering_enable=sample[0xd438]
                    return lib.scr_trackdraw_quad(ctypes.byref(draw),handles,color)
                context=Opponent(native_game,SIZE,visibility.queue,len(visibility.queue),integrated_project,integrated_edge,integrated_quad,None)
                original_sample=bytearray(sample);struct.pack_into('>I',original_sample,0x59a44,edge_address)
                mem.w_block(GAME_BASE,bytes(original_sample));mem.w_block(queue_address,bytes(visibility.queue));mem.w_block(0x140000,bytes(frame))
                for register in range(16):cpu.w_reg(register,0)
                cpu.w_sr(0x2000);cpu.w_sp(0x1f0000);mem.w32(0x1f0000,0x1000);cpu.w_pc(render)
                result=machine.execute(10000000)
                if result.result is not finished:raise RuntimeError(f'integrated original not returned {cpu.r_pc():#x}')
                status=lib.scr_opponentdraw_render(ctypes.byref(context))
                expected=bytearray(mem.r_block(GAME_BASE,SIZE));expected_used=mem.r32(GAME_BASE+0x59a44)-edge_address
                struct.pack_into('>I',expected,0x59a44,0x1000+expected_used)
                expected_queue=bytearray(mem.r_block(queue_address,0x670))
                for offset in range(0x5f0,0x670,4):
                    value,=struct.unpack_from('>I',expected_queue,offset)
                    if value&0xffffff:struct.pack_into('>I',expected_queue,offset,(value&0xff000000)|((value&0xffffff)-edge_address+0x1000))
                expected_frame=mem.r_block(0x140000,32000)
                if status or sample!=expected or bytes(visibility.queue)!=expected_queue or frame!=expected_frame or expected_used!=visibility.edge_used or bytes(visibility.edges[:visibility.edge_used])!=mem.r_block(edge_address,expected_used):
                    diff=[(hex(i),v,expected[i]) for i,v in enumerate(sample) if v!=expected[i]]
                    fd=[(i,v,expected_frame[i]) for i,v in enumerate(frame) if v!=expected_frame[i]]
                    ed=[(i,v,mem.r8(edge_address+i)) for i,v in enumerate(visibility.edges[:min(expected_used,visibility.edge_used)]) if v!=mem.r8(edge_address+i)]
                    qd=[(hex(i),v,expected_queue[i]) for i,v in enumerate(visibility.queue) if v!=expected_queue[i]]
                    raise AssertionError(f'integrated case{index} status{status}: game{diff[:14]} frame{fd[:8]} queue{qd[:8]} edges{ed[:8]} used{visibility.edge_used}/{expected_used}')
                pixels+=draw.pixels;edge_bytes+=visibility.edge_used
            integrated_report={'passed_cases':args.cases,'leaf_stubs':[],
                               'comparison':'full game bytes with edge pointer normalized, complete native queue and produced edge bytes, entire32000-byte framebuffer',
                               'source_edge_pool':hex(edge_address),'pixels_written':pixels,'edge_bytes_generated':edge_bytes}
            print(f'PASS integrated opponent renderer: {args.cases} no-leaf-stub full-state/edge/queue/framebuffer comparisons',flush=True)
    finally:cpu.set_instr_hook_callback(None);machine.traps.free(trap);machine.cleanup()
    report={'oracle':'machine68k0.5.1/Musashi68000; supplied PAL HUNK',
            'hunk_sha256':hashlib.sha256(hunk).hexdigest(),'game_data_sha256':hashlib.sha256(game).hexdigest(),
            'native_library_sha256':hashlib.sha256(args.native_library.read_bytes()).hexdigest(),
            'routine_addresses':{'prepare':hex(prepare),'render':hex(render)},
            'ram_only_leaf_stubs':{'updateCoordinateTransforms':hex(project),'drawClippedLine':hex(edge),'renderQuadrilateral':hex(quad)},
            'queue_address':hex(queue_address),'passed_cases':counts,
            'total_cases':sum(counts.values())+(integrated_report['passed_cases'] if integrated_report else 0),
            'edge_calls':edges_count,'quad_calls':quads_count,
            'integrated':integrated_report,
            'comparison':'all408540 game bytes, native queue, exact ordered project calls, edge endpoint coordinates, quad handles/color/masks/state',
            'limitations':['No AROS/PPC64 execution','Contract phase excludes leaves; optional integrated phase executes all leaves without stubs',
                           'Prepared inputs randomized at source boundary; not a complete gameplay render trace']}
    if args.output:args.output.write_text(json.dumps(report,indent=2)+'\n')
if __name__=='__main__':main()
