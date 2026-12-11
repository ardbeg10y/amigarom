/* Source-coordinate and edge-list producers, StuntCarRacer.s tag1.1.
 * Original byte layouts remain big endian. BSS pointers become validated
 * integer handles, never host pointers. See docs/VISIBILITY.md for coverage.
 */
#include "scr_visibility.h"
#include "scr_render.h"
#include <string.h>

enum {
    VIEW_X=0xd404,VIEW_Z=0xd406,SUB_X=0xd407,SUB_Z=0xd409,
    BASE_X=0xd422,BASE_Z=0xd426,LOW_X=0xd423,LOW_Z=0xd427,HIGH_X=0xd42e,HIGH_Z=0xd432,
    DEPTH_COUNT=0xd458,LIMIT2=0xd459,LOOP_INDEX=0xd460,ONCE=0xd467,MODE=0xd477,
    PREVIOUS=0xd47c,CURRENT=0xd485,OPP_SEG=0xd4a6,REVERSED=0xd4ae,SMOOTH=0xd4ba,
    START=0xd4c5,TEMP5=0xd4e4,TEMP1=0xd4f6,TEMP2=0xd4f8,HEIGHT_BASE=0xd4fa,
    OPP_QUEUE=0xd512,PROCESSED1=0xd514,PROCESSED2=0xd516,ALT_FLAG=0xd4dc,
    OPP_PART=0xd524,YAW=0xd52e,ROT_FLAGS=0xd530,DIVISOR=0xd536,CENTER_Y=0xd542,
    ROT_X=0xd5cc,CAR_HEIGHT=0xd5d0,ROT_Z=0xd5d4,WORLD_X=0xd5d8,WORLD_Y=0xd5dc,WORLD_Z=0xd5e0,
    PITCH=0xd5e4,ANGLE_Y=0xd5e6,AVERAGE=0xd638,TRACK_X=0xd68e,FLAGS=0xd6d0,
    HEIGHTS=0xd770,XS=0xd8b0,YS=0xd9f0,MATRIX=0xdb30,
    COORDS=0xde88,MIN_BOUNDARY=0x557de,GRID_X=0x577c0,GRID_Z=0x577c2,
    FAR_LIMIT=0x579fa,SAVED_ROW=0x56dc0,SCRATCH2=0x581a2,SCRATCH4=0x581a4,SCRATCH6=0x581a6,
    EDGE_POINTER=0x59a44,QUEUE_OFFSET=0x59a48,ALT_RENDER=0x5b3d8,PROCESSED_FLAG=0x5b3da
};
static uint16_t r16(const uint8_t *g,size_t p){return(uint16_t)(((unsigned)g[p]<<8)|g[p+1u]);}
static uint32_t r32(const uint8_t *g,size_t p){return((uint32_t)g[p]<<24)|((uint32_t)g[p+1u]<<16)|((uint32_t)g[p+2u]<<8)|g[p+3u];}
static void w16(uint8_t *g,size_t p,uint16_t n){g[p]=(uint8_t)(n>>8);g[p+1u]=(uint8_t)n;}
static void w32(uint8_t *g,size_t p,uint32_t n){g[p]=(uint8_t)(n>>24);g[p+1u]=(uint8_t)(n>>16);g[p+2u]=(uint8_t)(n>>8);g[p+3u]=(uint8_t)n;}
static uint16_t add(uint16_t a,uint16_t b){return(uint16_t)((unsigned)a+b);}
static uint16_t sub(uint16_t a,uint16_t b){return(uint16_t)((unsigned)a-b);}
static int32_t s16(uint16_t a){return a<0x8000u?(int32_t)a:(int32_t)a-65536;}
static int32_t s8(uint8_t a){return a<0x80u?(int32_t)a:(int32_t)a-256;}
static uint16_t asr(uint16_t a,unsigned n){return(uint16_t)(((unsigned)a>>n)|((a&0x8000u)?(0xffffu<<(16u-n)):0u));}
static uint16_t q15(uint16_t a,uint16_t b){return(uint16_t)(((uint32_t)(s16(a)*s16(b))<<1)>>16);}
static int valid(scr_visibility *v){if(!v || !v->data)return 0;v->fault=SCR_OK;if(v->size<SCR_DATA_SIZE){v->fault=SCR_BAD_SIZE;return 0;}return 1;}
static scr_status bad(scr_visibility *v){return v?v->fault:SCR_BAD_ARGUMENT;}
static int qr(scr_visibility *v,size_t p,size_t n){if(p>SCR_VIS_QUEUE_SIZE || n>SCR_VIS_QUEUE_SIZE-p){v->fault=SCR_BAD_SIZE;return 0;}return 1;}
static scr_status invalid_edge(scr_visibility *v);

scr_status scr_visibility_init(scr_visibility *v,uint8_t *game,size_t size){
    if(!v || !game)return SCR_BAD_ARGUMENT;
    memset(v,0,sizeof(*v));v->data=game;v->size=size;return valid(v)?SCR_OK:bad(v);
}
scr_status scr_visibility_clear(scr_visibility *v){
    unsigned i;if(!valid(v))return bad(v);
    for(i=0;i<7;++i)w32(v->queue,i*4u,UINT32_C(0x80000000));
    v->queue[30]=0;v->edge_used=0;w32(v->data,EDGE_POINTER,SCR_VIS_EDGE_BASE);w16(v->data,QUEUE_OFFSET,0x20);
    return SCR_OK;
}
scr_status scr_visibility_camera(scr_visibility *v){
    uint8_t *g;uint16_t flags,angle,average,adjustment;uint32_t x,z,value;
    if(!valid(v))return bad(v);
    g=v->data;
    flags=(uint16_t)(add(r16(g,ANGLE_Y),0x2000)&0xc000u);w16(g,ROT_FLAGS,flags);g[0xd419]=(uint8_t)(flags>>8);
    if(!r16(g,WORLD_X+2u))w16(g,WORLD_X+2u,1);
    x=r32(g,WORLD_X);value=x<<1;g[SUB_X]=(uint8_t)(value>>16);g[VIEW_X]=(uint8_t)(value>>24);
    if(!r16(g,WORLD_Z+2u))w16(g,WORLD_Z+2u,1);
    z=r32(g,WORLD_Z);value=z<<1;g[SUB_Z]=(uint8_t)(value>>16);g[VIEW_Z]=(uint8_t)(value>>24);
    if(flags==0x4000u){w32(g,ROT_Z,x);w32(g,ROT_X,UINT32_C(0x08000000)-z);}
    else if(flags==0x8000u){w32(g,ROT_X,UINT32_C(0x08000000)-x);w32(g,ROT_Z,UINT32_C(0x08000000)-z);}
    else if(flags==0xc000u){w32(g,ROT_Z,UINT32_C(0x08000000)-x);w32(g,ROT_X,z);}
    else{w32(g,ROT_X,x);w32(g,ROT_Z,z);}
    w16(g,CAR_HEIGHT,(uint16_t)(r32(g,WORLD_Y)>>11));average=r16(g,AVERAGE);adjustment=0x780;
    if(average>=0x500u){average=(uint16_t)((unsigned)average*2u);adjustment=0x280;}
    angle=add(average,adjustment);if(r16(g,PITCH)&0x8000u)angle=sub(angle,asr(r16(g,PITCH),1));
    w16(g,HEIGHT_BASE,add(asr(angle,4),r16(g,CAR_HEIGHT)));
    angle=(uint16_t)(0u-((r32(g,ROT_X)>>12)&0x7ffu));g[LOW_X]=(uint8_t)angle;g[HIGH_X]=(uint8_t)(angle>>8);
    angle=(uint16_t)(0u-((r32(g,ROT_Z)>>12)&0x7ffu));g[LOW_Z]=(uint8_t)angle;g[HIGH_Z]=(uint8_t)(angle>>8);
    w16(g,YAW,sub((uint16_t)(add(r16(g,ANGLE_Y),0x2000)&0x3ffeu),0x2000));return SCR_OK;
}
scr_status scr_visibility_prepare(scr_visibility *v){
    scr_status status=scr_visibility_camera(v);if(status!=SCR_OK)return status;
    v->data[0xd4ae]=0;v->data[0xd45c]=0;v->data[0xd47f]=0;w16(v->data,OPP_QUEUE,0xffff);v->data[SMOOTH]=0;
    return scr_visibility_clear(v);
}
scr_status scr_visibility_view_segment(scr_visibility *v,uint8_t segment){
    uint8_t x,z,old,flags,*g;if(!valid(v))return bad(v);g=v->data;
    if(segment>=SCR_MAX_SEGMENTS)return SCR_BAD_ARGUMENT;
    x=(uint8_t)((g[COORDS+segment]&15u)-g[VIEW_X]);z=(uint8_t)((g[COORDS+segment]>>4)-g[VIEW_Z]);flags=g[ROT_FLAGS];
    if(flags&0x80u){if(flags&0x40u){old=x;x=z;z=(uint8_t)(0u-old);}else{x=(uint8_t)(0u-x);z=(uint8_t)(0u-z);}}
    else if(flags&0x40u){old=x;x=(uint8_t)(0u-z);z=old;}
    g[GRID_X]=x;g[GRID_Z]=z;g[BASE_X]=(uint8_t)((unsigned)x*8u+g[HIGH_X]);g[BASE_Z]=(uint8_t)((unsigned)z*8u+g[HIGH_Z]);return SCR_OK;
}

static uint32_t absolute(int32_t n){return(uint32_t)(n<0?-n:n);}
static uint32_t offset(uint32_t num,uint32_t den,uint32_t distance){
    if(den>num)return(uint32_t)((((uint64_t)num<<16)/den)*distance>>16);
    if(den==num)return distance;
    if(distance>=den)return num;
    return(uint32_t)((((uint64_t)distance<<16)/den)*num>>16);
}
static unsigned outcode(int32_t x,int32_t y){return(x<0?8u:(x>=256?4u:0u))|(y<0?2u:(y>=128?1u:0u));}
/* Original drawClippedLine scratch writes retained for full-state comparison. */
static void edge_scratch(uint8_t *g,int32_t x0,int32_t y0,int32_t x1,int32_t y1){
    unsigned a,b;if(y0<y1){int32_t t=x0;x0=x1;x1=t;t=y0;y0=y1;y1=t;}
    a=outcode(x0,y0);b=outcode(x1,y1);if(a&b)return;
    if(a&1u){uint32_t n=offset(absolute(x1-x0),absolute(y1-y0),(uint32_t)(y0-128));x0+=x1<x0?-(int32_t)n:(int32_t)n;y0=128;a=outcode(x0,0)&12u;if(a&b)return;}
    if(b&2u){uint32_t n=offset(absolute(x1-x0),absolute(y1-y0),(uint32_t)-y1);x1+=x1<x0?(int32_t)n:-(int32_t)n;y1=0;b=outcode(x1,0)&12u;if(a&b)return;}
    if(!(a|b))return;
    w16(g,SCRATCH6,0xff00);
    if(a&12u){uint32_t n=offset(absolute(y1-y0),absolute(x1-x0),absolute(x0-((a&8u)?0:256)));y0-=(int32_t)n;x0=(a&8u)?0:256;}
    if((b&12u) && !(g[MODE]&0x80u)){int32_t boundary=(b&8u)?0:256;uint32_t n=offset(absolute(y1-y0),absolute(x1-x0),absolute(x1-boundary));w16(g,SCRATCH2,(uint16_t)(n-1u));w16(g,SCRATCH4,(uint16_t)boundary);}
}
scr_status scr_visibility_line(scr_visibility *v,uint16_t from,uint16_t to){
    scr_scene_source_edge edge;uint8_t *g;size_t p,record_size,i;uint16_t queue;int32_t x0,y0,x1,y1;scr_status status;
    if(!valid(v))return bad(v);
    g=v->data;
    if((from&1u)||(to&1u)||from>0x13eu||to>0x13eu)return SCR_BAD_ARGUMENT;
    w16(g,SCRATCH6,0);w16(g,SCRATCH2,0xffff);queue=r16(g,QUEUE_OFFSET);if(!qr(v,queue,4))return v->fault;
    if(v->edge_used>=SCR_VIS_EDGE_LIMIT && !(g[MODE]&0x80u)){w32(v->queue,queue,UINT32_C(0x80000000));return SCR_OK;}
    x0=s16(r16(g,(size_t)XS+from));x1=s16(r16(g,(size_t)XS+to));y0=s16(r16(g,(size_t)YS+from));y1=s16(r16(g,(size_t)YS+to));
    status=scr_scene_build_source_edge(x0,y0,x1,y1,g[MODE],&edge);if(status!=SCR_OK)return status;
    record_size=10u+edge.count*2u;if(v->edge_used>SCR_VIS_EDGE_STORAGE || record_size>SCR_VIS_EDGE_STORAGE-v->edge_used)return SCR_BAD_SIZE;
    edge_scratch(g,x0,y0,x1,y1);p=v->edge_used;
    w32(v->queue,queue,((uint32_t)edge.flags<<24)|(SCR_VIS_EDGE_BASE+(uint32_t)p));
    w16(v->edges,p,edge.top_y);w16(v->edges,p+2u,edge.bottom_y);w16(v->edges,p+4u,edge.start_x);w16(v->edges,p+6u,edge.end_x);
    for(i=0;i<edge.count;++i)w16(v->edges,p+8u+i*2u,edge.samples[i]);
    w16(v->edges,p+8u+edge.count*2u,0x8000);
    v->edge_used+=record_size;w32(g,EDGE_POINTER,SCR_VIS_EDGE_BASE+(uint32_t)v->edge_used);return SCR_OK;
}
scr_status scr_visibility_edge(const scr_visibility *v,uint32_t handle,const uint8_t **record,size_t *length){
    size_t p,start;if(!v||!record||!length)return SCR_BAD_ARGUMENT;
    handle&=0x00ffffffu;if(handle<SCR_VIS_EDGE_BASE)return SCR_BAD_ARGUMENT;p=(size_t)(handle-SCR_VIS_EDGE_BASE);start=p;
    if((p&1u)||p>v->edge_used||v->edge_used-p<10u)return SCR_BAD_ARGUMENT;
    p+=8;
    while(p+2u<=v->edge_used){uint16_t word=r16(v->edges,p);p+=2;if(word&0x8000u){*record=v->edges+start;*length=p-start;return SCR_OK;}}
    return SCR_BAD_ARGUMENT;
}

static scr_status project_x(scr_visibility *v,uint16_t index){
    uint8_t *g=v->data;uint16_t x=r16(g,TEMP1),depth=r16(g,TEMP2),angle,magnitude;
    scr_status status;
    if(g[0xd48f]&0x80u){x=asr(x,1);depth=asr(depth,1);w16(g,DIVISOR,depth);g[DIVISOR]=(uint8_t)(g[DIVISOR]+0x31u);depth=add(asr(depth,1),0x4900);}
    status=scr_render_angle_magnitude(x,depth,g+0xe546,4096,g+0xf546,4096,&angle,&magnitude);
    if(status!=SCR_OK)return status;
    w16(g,(size_t)XS+index,asr(sub(angle,r16(g,YAW)),3));
    if(!(g[0xd48f]&0x80u))w16(g,DIVISOR,magnitude);
    return SCR_OK;
}
static scr_status project_y(scr_visibility *v,uint16_t index){
    uint8_t *g=v->data;uint16_t y=asr(sub(0,sub(r16(g,(size_t)HEIGHTS+index),r16(g,HEIGHT_BASE))),2),angle,unused;
    scr_status status;if(g[0xd48f]&0x80u)y=q15(y,0x4c1b);
    status=scr_render_angle_magnitude(y,r16(g,DIVISOR),g+0xe546,4096,g+0xf546,4096,&angle,&unused);
    if(status!=SCR_OK)return status;
    w16(g,(size_t)YS+index,asr(sub(angle,r16(g,CENTER_Y)),3));return SCR_OK;
}
static scr_status rotate(scr_visibility *v,uint16_t index){
    uint8_t *g=v->data;uint16_t x,y;scr_status status;if(r16(g,(size_t)HEIGHTS+index)&0x8000u)return SCR_OK;
    status=scr_render_rotate_vertex(r16(g,(size_t)XS+index),r16(g,(size_t)YS+index),r16(g,MATRIX+0x20u),r16(g,MATRIX+0x22u),&x,&y);
    if(status!=SCR_OK)return status;
    w16(g,(size_t)XS+index,x);w16(g,(size_t)YS+index,y);return SCR_OK;
}
scr_status scr_visibility_project_x(scr_visibility *v,uint16_t index){
    if(!valid(v))return bad(v);
    if((index&1u)||index>0x13eu)return SCR_BAD_ARGUMENT;
    return project_x(v,index);
}
scr_status scr_visibility_project_y(scr_visibility *v,uint16_t index){
    if(!valid(v))return bad(v);
    if((index&1u)||index>0x13eu)return SCR_BAD_ARGUMENT;
    return project_y(v,index);
}
scr_status scr_visibility_rotate(scr_visibility *v,uint16_t index,int conditional){
    uint16_t x,y;scr_status status;if(!valid(v))return bad(v);if((index&1u)||index>0x13eu)return SCR_BAD_ARGUMENT;
    if(conditional)return rotate(v,index);
    status=scr_render_rotate_vertex(r16(v->data,(size_t)XS+index),r16(v->data,(size_t)YS+index),r16(v->data,MATRIX+0x20u),r16(v->data,MATRIX+0x22u),&x,&y);
    if(status==SCR_OK){w16(v->data,(size_t)XS+index,x);w16(v->data,(size_t)YS+index,y);}return status;
}
scr_status scr_visibility_interpolate(scr_visibility *v,uint8_t *index){
    uint8_t *g,i,flags;uint16_t encoded,x,z;size_t definition;
    if(!valid(v))return bad(v);
    if(!index)return SCR_BAD_ARGUMENT;
    g=v->data;i=*index;
    encoded=r16(g,0xd5bc);encoded=(uint16_t)(((unsigned)encoded<<8)|(encoded>>8));definition=0x10882u+sub(encoded,0xb100);
    if(definition>v->size || v->size-definition<258u)return SCR_BAD_TRACK;
    x=(uint16_t)(((unsigned)g[definition+(size_t)i+1u]<<8)|g[definition+i]);i=(uint8_t)(i+2u);
    z=(uint16_t)(((unsigned)g[definition+(size_t)i+1u]<<8)|g[definition+i]);i=(uint8_t)(i+2u);flags=g[0xd4f2];
    if(!(flags&0x80u)){
        if(flags&0x40u){w16(g,TEMP2,add(r16(g,BASE_Z),x));w16(g,TEMP1,add(sub(r16(g,BASE_X),z),0x800));}
        else{w16(g,TEMP1,add(r16(g,BASE_X),x));w16(g,TEMP2,add(r16(g,BASE_Z),z));}
    }else if(flags&0x40u){w16(g,TEMP2,add(sub(r16(g,BASE_Z),x),0x800));w16(g,TEMP1,add(r16(g,BASE_X),z));}
    else{w16(g,TEMP1,add(sub(r16(g,BASE_X),x),0x800));w16(g,TEMP2,add(sub(r16(g,BASE_Z),z),0x800));}
    *index=i;return SCR_OK;
}
scr_status scr_visibility_update_coordinate(scr_visibility *v,uint16_t *index,uint16_t pair){
    uint8_t *g;uint16_t copy;scr_status status;
    if(!valid(v))return bad(v);
    if(!index||(*index&1u)||*index>0x11au||(pair&1u)||pair>30u)return SCR_BAD_ARGUMENT;
    g=v->data;
    w16(g,TEMP1,r16(g,(size_t)TRACK_X+pair));w16(g,TEMP2,r16(g,(size_t)TRACK_X+0x20u+pair));
    status=project_x(v,*index);if(status!=SCR_OK)return status;status=project_y(v,*index);if(status!=SCR_OK)return status;
    copy=add(*index,0x24);w16(g,(size_t)XS+copy,r16(g,(size_t)XS+*index));status=project_y(v,copy);if(status!=SCR_OK)return status;
    status=rotate(v,copy);if(status!=SCR_OK)return status;*index&=0xffu;return rotate(v,*index);
}

scr_status scr_visibility_characteristics(scr_visibility *v,uint8_t progression){
    uint8_t *g,index,destination,base;uint16_t encoded;size_t definition;unsigned count;scr_status status;
    if(!valid(v))return bad(v);
    g=v->data;encoded=r16(g,0xd5bc);encoded=(uint16_t)(((unsigned)encoded<<8)|(encoded>>8));
    definition=0x10882u+sub(encoded,0xb100);if(definition>=v->size)return SCR_BAD_TRACK;
    base=(uint8_t)(g[definition]+7u);g[0xd491]=base;
    if(g[0xd532]){index=(uint8_t)((unsigned)(uint8_t)((unsigned)g[0xd46a]-progression-1u)*8u+base);destination=6;}
    else{index=(uint8_t)((unsigned)progression*8u+base);destination=0;}
    for(count=0;count<4;++count){
        status=scr_visibility_interpolate(v,&index);if(status!=SCR_OK)return status;
        w16(g,(size_t)TRACK_X+destination,r16(g,TEMP1));w16(g,(size_t)TRACK_X+0x20u+destination,r16(g,TEMP2));
        destination=(uint8_t)(destination+(g[0xd532]?254u:2u));
    }
    return SCR_OK;
}
scr_status scr_visibility_interpolate_pair(scr_visibility *v,uint8_t from,uint8_t to,uint16_t blend){
    uint8_t *g;unsigned n;uint16_t difference,value;int32_t product;
    if(!valid(v))return bad(v);
    if((from&1u)||(to&1u)||from>0x1au||to>0x1eu)return SCR_BAD_ARGUMENT;
    g=v->data;w16(g,0x4be4e,blend);
    for(n=0;n<2;++n){size_t p=(size_t)TRACK_X+(size_t)from+n*0x20u;
        difference=sub(r16(g,p+4u),r16(g,p));product=s16(difference)*s16(blend);
        value=(uint16_t)((uint32_t)product>>8); /* ASR.L result's low word */
        value=add(value,r16(g,p+((g[0xd4e6]&0x80u)?4u:0u)));
        w16(g,(size_t)TRACK_X+(size_t)to+n*0x20u,value);
    }
    return SCR_OK;
}
scr_status scr_visibility_load_vertex(scr_visibility *v,uint16_t index,uint16_t pair){
    uint8_t *g;scr_status status;if(!valid(v))return bad(v);
    if((index&1u)||index>0x13eu||(pair&1u)||pair>0x1eu)return SCR_BAD_ARGUMENT;
    g=v->data;w16(g,TEMP1,r16(g,(size_t)TRACK_X+pair));w16(g,TEMP2,r16(g,(size_t)TRACK_X+0x20u+pair));
    status=project_x(v,index);if(status!=SCR_OK)return status;
    status=project_y(v,index);if(status!=SCR_OK)return status;return rotate(v,index);
}
static scr_status visibility_vertex(scr_visibility *v,uint8_t index){
    scr_status status;v->data[TEMP5]=index;w16(v->data,(size_t)HEIGHTS+(size_t)index+0x78u,0x200);
    status=scr_visibility_characteristics(v,(uint8_t)(index>>2));if(status!=SCR_OK)return status;
    return scr_visibility_load_vertex(v,(uint8_t)(v->data[TEMP5]+0x78u),(uint16_t)(v->data[TEMP5]&2u));
}
/* Labels mirror the two backward scans and vertex transition in source14269. */
static scr_status surface_visibility(scr_visibility *v,uint8_t index){
    uint8_t *g=v->data;uint16_t q,temporary;unsigned bound=0;scr_status status;
    index=(uint8_t)(index-4u);if(index&0x80u)return SCR_BAD_ARGUMENT;
    if(r16(g,(size_t)HEIGHTS+index)&0x8000u)goto skip;
    if(!(r16(g,(size_t)HEIGHTS+(size_t)index+0x78u)&0x8000u))goto inside;
    if((index&0xfdu)==g[LOOP_INDEX]){
        uint16_t road=r16(g,0xd55a);road=(uint16_t)(((unsigned)road<<2)|(road>>14));
        if(g[0xd4d1]&&(((unsigned)road^index)&2u))goto vertex;
        goto skip;
    }
    if(g[0x57a00]&((index&2u)?0x40u:0x80u))goto vertex;
skip:
    index=(uint8_t)(index-4u);if(index&0x80u)return SCR_OK;
scan:
    if(++bound>128u)return SCR_BAD_ARGUMENT;
    if(r16(g,(size_t)HEIGHTS+index)&0x8000u)goto skip;
    if(r16(g,(size_t)HEIGHTS+(size_t)index+0x78u)&0x8000u)goto skip;
    g[(size_t)FLAGS+(index&0xfdu)]|=0x40u;
inside:
    index=(uint8_t)(index-4u);if(index&0x80u)return SCR_OK;
    if(r16(g,(size_t)HEIGHTS+index)&0x8000u)goto inside;
    if(!(r16(g,(size_t)HEIGHTS+(size_t)index+0x78u)&0x8000u))goto inside;
    if(s8(index)<s8(g[LOOP_INDEX]))return SCR_OK;
vertex:
    status=visibility_vertex(v,index);if(status!=SCR_OK)return status;
    g[(size_t)FLAGS+(index&0xfdu)]|=0x40u;index=(uint8_t)(index-4u);if(!(index&0x80u))goto scan;
    index=(uint8_t)(index+4u);q=r16(g,QUEUE_OFFSET);if(q==0x20u)return SCR_OK;
    temporary=sub(q,0x10);if(index)temporary=add(temporary,4);w16(g,QUEUE_OFFSET,temporary);
    status=scr_visibility_line(v,(uint8_t)(index+0x78u),index);w16(g,QUEUE_OFFSET,q);return status;
}
scr_status scr_visibility_process_visibility(scr_visibility *v){
    uint8_t segment;uint32_t p;scr_status status;if(!valid(v))return bad(v);
    segment=v->data[CURRENT];if(segment>=0x50u)return SCR_BAD_TRACK;p=v->segment_data[segment];
    if(p>sizeof(v->segment_geometry)||sizeof(v->segment_geometry)-p<2u)return SCR_BAD_TRACK;
    w16(v->data,0x57a00,r16(v->segment_geometry,p));
    if(v->data[LIMIT2]<4u||v->data[LIMIT2]>0x78u)return SCR_BAD_ARGUMENT;
    status=surface_visibility(v,v->data[LIMIT2]);if(status!=SCR_OK)return status;
    return surface_visibility(v,(uint8_t)(v->data[LIMIT2]+2u));
}
static scr_status edge_vertex(scr_visibility *v,uint8_t index){
    uint8_t *g=v->data,side=(uint8_t)(index&2u),previous=(uint8_t)(index-4u);uint16_t x,y,dx,dy;unsigned bound=0;scr_status status;
    g[TEMP5]=index;g[0xd4e8]=side;
    w16(g,(size_t)HEIGHTS+previous,index>=0x78u?0x200:r16(g,0xd434u+side));
    status=scr_visibility_characteristics(v,g[0xd40e]);if(status!=SCR_OK)return status;
    status=scr_visibility_interpolate_pair(v,g[0xd4e8],8,g[0xd40f]);if(status!=SCR_OK)return status;
    index=g[TEMP5];previous=(uint8_t)(index-4u);
    if(index<0x78u){uint16_t delta=sub(r16(g,(size_t)HEIGHTS+index),r16(g,(size_t)HEIGHTS+previous)),blend;
        g[0xd41a]=g[0xd40f];blend=(uint16_t)(((unsigned)g[0xd41a]<<7)&0x7fffu);
        w16(g,(size_t)HEIGHTS+previous,add(r16(g,(size_t)HEIGHTS+previous),q15(delta,blend)));
    }
    status=scr_visibility_load_vertex(v,previous,8);if(status!=SCR_OK)return status;
    x=r16(g,(size_t)XS+previous);y=r16(g,(size_t)YS+previous);
    if(x<0x100u&&y<0x80u){dx=sub(x,r16(g,(size_t)XS+previous+4u));dy=sub(y,r16(g,(size_t)YS+previous+4u));if(!(dx|dy))dy=1;
        do{if(++bound>65536u)return SCR_BAD_ARGUMENT;x=add(x,dx);y=add(y,dy);}while(x<0x100u&&y<0x80u);
    }
    w16(g,(size_t)XS+previous,x);w16(g,(size_t)YS+previous,y);return SCR_OK;
}
scr_status scr_visibility_process_render_data(scr_visibility *v){
    uint8_t *g,index;unsigned i;scr_status status;if(!valid(v))return bad(v);g=v->data;
    if(!g[LOOP_INDEX])return SCR_OK;
    if((g[LOOP_INDEX]&3u)||g[LOOP_INDEX]>0x74u)return SCR_BAD_ARGUMENT;
    for(i=0;i<4;++i){index=(uint8_t)(g[LOOP_INDEX]+((i&1u)?2u:0u)+(i>=2u?0x78u:0u));
        w16(g,QUEUE_OFFSET,(uint16_t)(32u+i*4u));g[TEMP5]=index;
        if((index>=0x78u&&(r16(g,(size_t)HEIGHTS+index)&0x8000u))||r16(g,(size_t)XS+index)>=0x100u||r16(g,(size_t)YS+index)>=0x80u){status=invalid_edge(v);}
        else{status=edge_vertex(v,index);if(status==SCR_OK){index=g[TEMP5];status=scr_visibility_line(v,index,(uint8_t)(index-4u));}}
        if(status!=SCR_OK)return status;
    }
    w16(g,QUEUE_OFFSET,0x20);return SCR_OK;
}
scr_status scr_visibility_shift(scr_visibility *v){
    uint8_t *g,index,target=2;unsigned i;if(!valid(v))return bad(v);g=v->data;index=g[LIMIT2];
    if(!(g[SAVED_ROW]&0x80u))index=(uint8_t)(g[SAVED_ROW]+4u);
    if(g[REVERSED]&0x80u){g[START]=0;return SCR_OK;}
    for(i=0;i<2;++i){index=(uint8_t)(index-2u);
        if(index>0x76u)return SCR_BAD_ARGUMENT;
        w16(g,(size_t)XS+target,r16(g,(size_t)XS+index));w16(g,(size_t)YS+target,r16(g,(size_t)YS+index));w16(g,(size_t)HEIGHTS+target,r16(g,(size_t)HEIGHTS+index));
        w16(g,(size_t)XS+0x78u+target,r16(g,(size_t)XS+0x78u+index));w16(g,(size_t)YS+0x78u+target,r16(g,(size_t)YS+0x78u+index));w16(g,(size_t)HEIGHTS+0x78u+target,r16(g,(size_t)HEIGHTS+0x78u+index));
        target=(uint8_t)(target-2u);
    }
    g[PROCESSED1]=0;g[PROCESSED2]=2;return SCR_OK;
}

scr_status scr_visibility_queue_state(const scr_visibility *v,scr_scene_source_queue *q){
    const uint8_t *g;if(!v||!v->data||!q)return SCR_BAD_ARGUMENT;if(v->size<SCR_DATA_SIZE)return SCR_BAD_SIZE;g=v->data;
    memset(q,0,sizeof(*q));q->records=v->queue;q->records_size=SCR_VIS_QUEUE_SIZE&~31u;
    q->queue_offset=r16(g,QUEUE_OFFSET);q->minimum_offset=r16(g,0xd51e);q->current_offset=r16(g,0x5b3e6);q->barrier_offset=r16(g,0x5b3e8);
    q->far_offset=r16(g,0x5ac2c);q->opponent_offset=r16(g,OPP_QUEUE);q->road_center=r16(g,0xd55a);
    q->order_mode=g[0xd49a];q->race_timer=g[0xd4df];q->opponent_relative=g[0x49569];return SCR_OK;
}

static scr_status advance_queue(scr_visibility *v,unsigned bytes){
    uint16_t q=r16(v->data,QUEUE_OFFSET);if(!qr(v,q,bytes))return v->fault;w16(v->data,QUEUE_OFFSET,add(q,(uint16_t)bytes));return SCR_OK;
}
static scr_status invalid_edge(scr_visibility *v){uint16_t q=r16(v->data,QUEUE_OFFSET);if(!qr(v,q,4))return v->fault;w32(v->queue,q,UINT32_C(0x80000000));return SCR_OK;}
static scr_status line_if_valid(scr_visibility *v,uint8_t from,uint8_t to){
    scr_status status;
    if((r16(v->data,(size_t)HEIGHTS+from)&0x8000u)||(r16(v->data,(size_t)HEIGHTS+to)&0x8000u))status=invalid_edge(v);
    else status=scr_visibility_line(v,from,to);
    if(status!=SCR_OK)return status;
    return advance_queue(v,4);
}
static scr_status render_depth(scr_visibility *v,uint16_t end){
    uint16_t q=sub(end,32);
    if(s16(r16(v->data,MIN_BOUNDARY))>=-256){
        if(!qr(v,(size_t)q+30u,1))return v->fault;
        if(!(v->queue[(size_t)q+30u]&0x20u))q=sub(q,32);
    }
    w16(v->data,OPP_QUEUE,(uint16_t)(q&0xffe0u));return SCR_OK;
}
static scr_status manage_bounds(scr_visibility *v){v->data[PREVIOUS]=0xff;return render_depth(v,r16(v->data,QUEUE_OFFSET));}

scr_status scr_visibility_draw_far_lines(scr_visibility *v){
    uint8_t *g,current=4,previous=0;unsigned loops=0;scr_status status;
    if(!valid(v))return bad(v);
    g=v->data;g[ONCE]=0;
    do{
        uint16_t q;
        if(++loops>64u || current>0x7au)return SCR_BAD_ARGUMENT;
        if(r16(g,QUEUE_OFFSET)>=0x5e0u)return SCR_OK;
        g[TEMP5]=current;g[PROCESSED1]=previous;
        status=line_if_valid(v,current,previous);if(status!=SCR_OK)return status;
        status=line_if_valid(v,(uint8_t)(current+2u),(uint8_t)(previous+2u));if(status!=SCR_OK)return status;
        status=line_if_valid(v,(uint8_t)(current+0x78u),(uint8_t)(previous+0x78u));if(status!=SCR_OK)return status;
        status=line_if_valid(v,(uint8_t)(current+0x7au),(uint8_t)(previous+0x7au));if(status!=SCR_OK)return status;
        status=line_if_valid(v,current,(uint8_t)(current+0x78u));if(status!=SCR_OK)return status;
        status=line_if_valid(v,(uint8_t)(current+0x7au),(uint8_t)(current+2u));if(status!=SCR_OK)return status;
        status=line_if_valid(v,(uint8_t)(current+2u),current);if(status!=SCR_OK)return status;
        q=r16(g,QUEUE_OFFSET);if(!qr(v,q,4))return v->fault;
        if(current+2u>sizeof(v->render_buffer))return SCR_BAD_ARGUMENT;
        w16(g,0xd41a,r16(v->render_buffer,current));v->queue[q]=g[0xd41b];v->queue[(size_t)q+2u]=g[0xd41a];
        if(!g[ONCE] && g[OPP_SEG]==g[0xd41b]){status=render_depth(v,add(q,4));if(status!=SCR_OK)return status;g[ONCE]=0x80;}
        status=advance_queue(v,4);if(status!=SCR_OK)return status;
        previous=current;current=(uint8_t)(current+4u);
    }while(s8(current)<s8(g[FAR_LIMIT]));
    return SCR_OK;
}

static void adjust_bounds(scr_visibility *v){
    uint8_t *g=v->data,index=g[TEMP5];unsigned i;
    for(i=0;i<2;++i){uint16_t distance;index^=2u;distance=sub(r16(g,(size_t)XS+index),0x80);
        if(distance&0x8000u)distance=sub(0,distance);
        distance=sub(distance,0xa0);
        if(!(distance&0x8000u))w16(g,(size_t)YS+index,add(r16(g,(size_t)YS+index),(uint16_t)(distance>>3)));
    }
}
/* Shared original processTrackSegments/generateTrackEdgeLines continuation. */
static scr_status produce_edges(scr_visibility *v,uint8_t current,int scan_first,int wireframe_first){
    uint8_t *g=v->data;unsigned loops=0;scr_status status;
    for(;;){
        uint8_t previous;uint16_t q;
        if(++loops>64u || current>0x76u || g[LIMIT2]>0x78u)return SCR_BAD_ARGUMENT;
        if(scan_first && (r16(g,(size_t)HEIGHTS+current)&0x8000u))goto skip_row;
        if(!wireframe_first){
        previous=g[PROCESSED1];g[TEMP5]=current;g[ALT_RENDER]=(uint8_t)(((unsigned)g[ALT_FLAG]*2u^current)&4u);
        g[PROCESSED_FLAG]=g[(size_t)FLAGS+current];adjust_bounds(v);
        if(r16(g,QUEUE_OFFSET)!=0x30u){
            status=line_if_valid(v,current,previous);if(status!=SCR_OK)return status;
            status=line_if_valid(v,(uint8_t)(current+2u),(uint8_t)(previous+2u));if(status!=SCR_OK)return status;
            status=line_if_valid(v,(uint8_t)(current+0x78u),(uint8_t)(previous+0x78u));if(status!=SCR_OK)return status;
            status=line_if_valid(v,(uint8_t)(current+0x7au),(uint8_t)(previous+0x7au));if(status!=SCR_OK)return status;
        }
        }
        if(!wireframe_first && g[ALT_RENDER] && (g[PROCESSED_FLAG]&0x80u) && !(g[PROCESSED_FLAG]&0x40u)){
            status=invalid_edge(v);if(status!=SCR_OK)return status;status=advance_queue(v,4);if(status!=SCR_OK)return status;
            status=invalid_edge(v);if(status!=SCR_OK)return status;status=advance_queue(v,4);if(status!=SCR_OK)return status;
        }else{
            status=line_if_valid(v,current,(uint8_t)(current+0x78u));if(status!=SCR_OK)return status;
            status=line_if_valid(v,(uint8_t)(current+0x7au),(uint8_t)(current+2u));if(status!=SCR_OK)return status;
        }
        if(g[PROCESSED_FLAG]&0x80u){status=invalid_edge(v);if(status!=SCR_OK)return status;status=advance_queue(v,4);if(status!=SCR_OK)return status;}
        else{status=line_if_valid(v,(uint8_t)(current+2u),current);if(status!=SCR_OK)return status;}
        q=r16(g,QUEUE_OFFSET);if(!qr(v,q,4))return v->fault;
        v->queue[q]=g[CURRENT];v->queue[(size_t)q+3u]=g[0xd44d];
        {uint8_t color=9;
            if(s8(g[DEPTH_COUNT])>=0x26){color=10;if(s8(g[DEPTH_COUNT])>=0x2a){color=11;if(s8(g[DEPTH_COUNT])>=0x2c){color|=0x80;goto color_set;}}}
            if(g[ALT_RENDER])color=3;
color_set:  v->queue[(size_t)q+1u]=color;v->queue[(size_t)q+2u]=g[PROCESSED_FLAG];
        }
        status=advance_queue(v,4);if(status!=SCR_OK)return status;g[PROCESSED1]=current;
        wireframe_first=0;
        if(r16(g,QUEUE_OFFSET)>=0x5e0u)return SCR_OK;
skip_row:
        g[(size_t)FLAGS+current]=0x80;
        if(current>=g[PREVIOUS]){status=manage_bounds(v);if(status!=SCR_OK)return status;}
        current=(uint8_t)(current+4u);g[DEPTH_COUNT]=(uint8_t)(g[DEPTH_COUNT]+1u);
        if(s8(current)>=s8(g[LIMIT2]))return SCR_OK;
        scan_first=1;
    }
}
scr_status scr_visibility_generate_edges(scr_visibility *v){
    uint8_t *g;scr_status status;if(!valid(v))return bad(v);g=v->data;
    if(r16(g,QUEUE_OFFSET)>=0x5e0u)return SCR_OK;
    g[PREVIOUS]=(g[OPP_SEG]==g[CURRENT])?(uint8_t)((unsigned)g[OPP_PART]*4u):0xff;
    if(!g[PREVIOUS]){status=manage_bounds(v);if(status!=SCR_OK)return status;}
    g[PROCESSED1]=0;return produce_edges(v,4,1,0);
}
scr_status scr_visibility_process_segments(scr_visibility *v){
    uint8_t *g,index;int32_t clear;if(!valid(v))return bad(v);g=v->data;
    g[PREVIOUS]=(g[OPP_SEG]==g[CURRENT])?(uint8_t)((unsigned)g[OPP_PART]*4u):0xff;
    g[PROCESSED1]=0;w16(g,QUEUE_OFFSET,0x30);index=g[LOOP_INDEX];
    if(index){
        if((index&3u)||index>0x78u)return SCR_BAD_ARGUMENT;
        for(clear=(int32_t)index-4;clear>=0;clear-=4)g[(size_t)FLAGS+(size_t)clear]=0x80;
        g[DEPTH_COUNT]=(uint8_t)((unsigned)g[DEPTH_COUNT]+(index>>2)-1u);
    }
    return produce_edges(v,index,0,0);
}
scr_status scr_visibility_preview_edges(scr_visibility *v){
    if(!valid(v))return bad(v);
    return produce_edges(v,0,0,1);
}
