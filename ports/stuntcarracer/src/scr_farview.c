#include "scr_farview.h"
#include "scr_segmentview.h"
#include "scr_render.h"

enum {
    START=0xd4c5,CURRENT=0xd485,STEERING=0xd44d,HEIGHT_DIFF=0xd4f2,BASE_X=0xd422,BASE_Z=0xd426,
    INVERTED=0xd544,REVERSED=0xd532,SLOPE=0xd54a,ACCUMULATOR=0xd526,
    FLAGS=0xd6d0,HEIGHTS=0xd770,XS=0xd8b0,YS=0xd9f0,
    LIMIT=0xd497,LIMIT2=0xd459,MAXIMUM=0xd45a,DEFINITION=0xd5bc,OFFSET_BASE=0xd491,
    TEMP1=0xd4f6,TEMP2=0xd4f8,NUM=0xe31a,TRACK_ID=0xe333,GEOMETRIES=0xddc0,
    OVERRIDES=0x57730,DEPTHS=0x57770,GRID_X=0x577c0,GRID_Z=0x577c2,
    FAR_LIMIT=0x579fa,PREVIOUS_X=0x579fc,PREVIOUS_Z=0x579fe,RENDER_FLAGS=0x57a00,WRITE_POINTER=0x57a02,
    ROTATION=0xd530,HIGH_X=0xd42e,LOW_X=0xd423,HIGH_Z=0xd432,LOW_Z=0xd427,
    YAW=0xd52e,CENTER_Y=0xd542,HEIGHT_BASE=0xd4fa,DIVISOR=0xd536,OFF_ROAD=0xd4d1
};
static uint16_t r16(const uint8_t *g,size_t p){return(uint16_t)(((unsigned)g[p]<<8)|g[p+1u]);}
static uint32_t r32(const uint8_t *g,size_t p){return((uint32_t)r16(g,p)<<16)|r16(g,p+2u);}
static void w16(uint8_t *g,size_t p,uint16_t v){g[p]=(uint8_t)(v>>8);g[p+1u]=(uint8_t)v;}
static void w32(uint8_t *g,size_t p,uint32_t v){w16(g,p,(uint16_t)(v>>16));w16(g,p+2u,(uint16_t)v);}
static int s8(uint8_t v){return v<128u?v:(int)v-256;}
static int s16(uint16_t v){return v<32768u?v:(int)v-65536;}
static uint16_t add(uint16_t a,uint16_t b){return(uint16_t)((unsigned)a+b);}
static uint16_t sub(uint16_t a,uint16_t b){return(uint16_t)((unsigned)a-b);}
static uint16_t asr(uint16_t v,unsigned n){return(uint16_t)(((unsigned)v>>n)|((v&0x8000u)?(0xffffu<<(16u-n)):0u));}
static scr_status valid(scr_visibility *v){
    if(!v||!v->data)return SCR_BAD_ARGUMENT;
    if(v->size<SCR_DATA_SIZE)return SCR_BAD_SIZE;
    return SCR_OK;
}
scr_status scr_farview_initialize_depth(scr_visibility *v){
    uint8_t *g;unsigned i,count,track;scr_status status=valid(v);if(status!=SCR_OK)return status;g=v->data;
    count=g[NUM];track=g[TRACK_ID];
    if(!count||count>sizeof(v->segment_data)/sizeof(v->segment_data[0])||track>=8u)return SCR_BAD_TRACK;
    for(i=0;i<count;++i)g[DEPTHS+i]=0x78;
    for(i=0;i<4u;++i){uint8_t segment=g[OVERRIDES+track*8u+i*2u];
        if(segment&0x80u)break;
        if(segment>=count)return SCR_BAD_TRACK;
        g[DEPTHS+segment]=g[OVERRIDES+track*8u+i*2u+1u];
    }
    return SCR_OK;
}
static scr_status append(scr_visibility *v,size_t *cursor,uint16_t value){
    if(*cursor>sizeof(v->segment_geometry)-2u)return SCR_BAD_SIZE;
    w16(v->segment_geometry,*cursor,value);*cursor+=2;return SCR_OK;
}
scr_status scr_farview_generate(scr_visibility *v,scr_track_context *track){
    uint8_t *g;unsigned segment,count;size_t cursor=0;scr_status status=valid(v);
    if(status!=SCR_OK)return status;
    if(!track||track->data!=v->data)return SCR_BAD_ARGUMENT;
    if(track->size<SCR_DATA_SIZE)return SCR_BAD_SIZE;
    status=scr_farview_initialize_depth(v);if(status!=SCR_OK)return status;g=v->data;count=g[NUM];
    w32(g,WRITE_POINTER,SCR_FARVIEW_GEOMETRY_BASE);g[START]=0;
    for(segment=0;segment<count;++segment){
        uint8_t adjacent=(uint8_t)segment,index,base;size_t definition;unsigned guard=0;
        g[CURRENT]=(uint8_t)segment;v->segment_data[segment]=(uint32_t)cursor;w16(g,RENDER_FLAGS,0);
        status=scr_track_advance(track,0,&adjacent);if(status!=SCR_OK)return status;
        status=scr_track_load_segment(track,adjacent);if(status!=SCR_OK)return status;
        if(g[STEERING]&0x80u){g[RENDER_FLAGS]=0x40;if((g[INVERTED]^g[REVERSED])&0x80u)g[RENDER_FLAGS]=0x80;}
        status=scr_track_advance(track,1,&adjacent);if(status!=SCR_OK)return status;
        status=scr_track_load_segment(track,adjacent);if(status!=SCR_OK)return status;
        w16(g,ACCUMULATOR,0);g[HEIGHT_DIFF]=(uint8_t)(0u-g[SLOPE]);
        status=scr_segmentview_setup(v,track);if(status!=SCR_OK)return status;
        definition=(size_t)track->geometry_base+(uint16_t)((((unsigned)r16(g,DEFINITION)<<8)|(r16(g,DEFINITION)>>8))-0xb100u);
        if(definition>=v->size)return SCR_BAD_TRACK;
        base=(uint8_t)(g[definition]+7u);
        if(g[REVERSED]&0x80u)base=(uint8_t)(base+(uint8_t)((g[LIMIT]-1u)*4u));
        g[OFFSET_BASE]=base;index=g[START];
        if((index&3u)||(g[LIMIT2]&3u)||g[LIMIT2]>0x80u||index>=g[LIMIT2])return SCR_BAD_TRACK;
        while(index!=g[LIMIT2]){
            uint8_t flag=g[(size_t)FLAGS+index];int include=0;
            if(++guard>32u)return SCR_BAD_TRACK;
            if(!(flag&0x80u)){
                g[(size_t)FLAGS+index]=0x80;
                if(s8(index)>=4){
                    if(s8(index)>=s8(g[MAXIMUM]))include=1;
                    else {
                        uint8_t maximum=g[MAXIMUM];
                        if((g[(size_t)FLAGS+maximum]&0x80u)&&index==(uint8_t)(maximum-4u))include=1;
                        if(g[STEERING]&0x80u)include=1;
                        if(g[GEOMETRIES+g[CURRENT]]==0x25u&&index==0x18u)include=1;
                        if(!include){
                            uint16_t curvature=sub((uint16_t)(r16(g,(size_t)HEIGHTS+index)>>1),
                                (uint16_t)(add(r16(g,(size_t)HEIGHTS+index-4u),r16(g,(size_t)HEIGHTS+index+4u))>>2));
                            if(curvature&0x8000u)curvature=sub(0,curvature);
                            include=s16(curvature)>=0x50;
                        }
                    }
                }
            }
            if(!include){index=(uint8_t)(index+4u);continue;}
            {
                uint16_t header=(uint16_t)((unsigned)(flag&0x3fu)<<8);
                unsigned side;
                if(!(g[STEERING]&0x80u))header=(uint16_t)(header|r16(g,RENDER_FLAGS));
                header=(uint16_t)((header&0xff00u)|g[CURRENT]);
                status=append(v,&cursor,header);if(status!=SCR_OK)return status;
                for(side=0;side<2u;++side){uint8_t position=(uint8_t)(index*2u);
                    position=(g[REVERSED]&0x80u)?(uint8_t)(base-position):(uint8_t)(base+position);
                    status=scr_visibility_interpolate(v,&position);if(status!=SCR_OK)return status;
                    status=append(v,&cursor,r16(g,TEMP1));if(status!=SCR_OK)return status;
                    status=append(v,&cursor,r16(g,TEMP2));if(status!=SCR_OK)return status;
                    status=append(v,&cursor,r16(g,(size_t)HEIGHTS+index));if(status!=SCR_OK)return status;
                    index=(uint8_t)(index+2u);
                }
            }
        }
        w32(g,WRITE_POINTER,SCR_FARVIEW_GEOMETRY_BASE+(uint32_t)cursor);
    }
    return SCR_OK;
}
scr_status scr_farview_project_x(scr_visibility *v,uint16_t index,uint16_t x,uint16_t depth){
    uint16_t angle,magnitude;scr_status status=valid(v);if(status!=SCR_OK)return status;
    if((index&1u)||index>0x13eu)return SCR_BAD_ARGUMENT;
    status=scr_render_angle_magnitude(x,depth,v->data+0xe546,4096,v->data+0xf546,4096,&angle,&magnitude);
    if(status!=SCR_OK)return status;
    w16(v->data,(size_t)XS+index,asr(sub(angle,r16(v->data,YAW)),3));w16(v->data,DIVISOR,magnitude);return SCR_OK;
}
scr_status scr_farview_project_y(scr_visibility *v,uint16_t index,uint16_t height,uint16_t depth){
    uint16_t angle,unused;scr_status status=valid(v);if(status!=SCR_OK)return status;
    if((index&1u)||index>0x13eu)return SCR_BAD_ARGUMENT;
    status=scr_render_angle_magnitude(height,depth,v->data+0xe546,4096,v->data+0xf546,4096,&angle,&unused);
    if(status!=SCR_OK)return status;
    w16(v->data,(size_t)YS+index,asr(sub(angle,r16(v->data,CENTER_Y)),3));return SCR_OK;
}
static scr_status geometry_word(const scr_visibility *v,size_t *cursor,size_t used,uint16_t *word){
    if((*cursor&1u)||*cursor>used||used-*cursor<2u)return SCR_BAD_TRACK;
    *word=r16(v->segment_geometry,*cursor);*cursor+=2;return SCR_OK;
}
scr_status scr_farview_transform(scr_visibility *v){
    uint8_t *g,index=4;size_t cursor,used;unsigned guard=0;scr_status status=valid(v);
    if(status!=SCR_OK)return status;
    g=v->data;
    if(!g[NUM]||g[NUM]>sizeof(v->segment_data)/sizeof(v->segment_data[0])||g[CURRENT]>=g[NUM])return SCR_BAD_TRACK;
    if(r32(g,WRITE_POINTER)<SCR_FARVIEW_GEOMETRY_BASE)return SCR_BAD_TRACK;
    used=(size_t)(r32(g,WRITE_POINTER)-SCR_FARVIEW_GEOMETRY_BASE);
    if(!used||(used%14u)||used>sizeof(v->segment_geometry))return SCR_BAD_TRACK;
    cursor=v->segment_data[g[CURRENT]];
    for(;;){
        uint16_t header;unsigned side;
        if(++guard>32u||index>=sizeof(v->render_buffer)-2u)return SCR_BAD_TRACK;
        status=geometry_word(v,&cursor,used,&header);if(status!=SCR_OK)return status;
        if((uint8_t)header>=g[NUM])return SCR_BAD_TRACK;
        w16(v->render_buffer,index,header);w16(g,RENDER_FLAGS,header);g[CURRENT]=(uint8_t)header;
        status=scr_visibility_view_segment(v,g[CURRENT]);if(status!=SCR_OK)return status;
        {
            uint16_t x=(uint16_t)(s8(g[GRID_X])*1024),z=(uint16_t)(s8(g[GRID_Z])*1024);
            w16(g,GRID_X,add(asr((uint16_t)(((unsigned)g[HIGH_X]<<8)|g[LOW_X]),1),x));
            w16(g,GRID_Z,add(asr((uint16_t)(((unsigned)g[HIGH_Z]<<8)|g[LOW_Z]),1),z));
        }
        for(side=0;side<2u;++side){
            uint16_t a,b,x,z,height,projected,previous;size_t previous_offset;int barrier;
            status=geometry_word(v,&cursor,used,&a);if(status!=SCR_OK)return status;
            status=geometry_word(v,&cursor,used,&b);if(status!=SCR_OK)return status;
            if(g[ROTATION]&0x80u){if(g[ROTATION]&0x40u){x=b;z=sub(0x800,a);}else{x=sub(0x800,a);z=sub(0x800,b);}}
            else if(g[ROTATION]&0x40u){x=sub(0x800,b);z=a;}
            else{x=a;z=b;}
            x=add(asr(x,1),r16(g,GRID_X));z=add(asr(z,1),r16(g,GRID_Z));
            status=scr_farview_project_x(v,index,x,z);if(status!=SCR_OK)return status;
            status=geometry_word(v,&cursor,used,&height);if(status!=SCR_OK)return status;
            w16(g,(size_t)HEIGHTS+index,height);
            status=scr_farview_project_y(v,index,asr(sub(0,sub(height,r16(g,HEIGHT_BASE))),3),r16(g,DIVISOR));
            if(status!=SCR_OK)return status;
            projected=r16(g,(size_t)XS+index);previous_offset=(index&2u)?PREVIOUS_Z:PREVIOUS_X;previous=r16(g,previous_offset);w16(g,previous_offset,projected);
            barrier=(index&2u)?s16(projected)>s16(previous):s16(projected)<s16(previous);
            if(projected==previous&&g[OFF_ROAD])barrier=1;
            if(g[RENDER_FLAGS]&((index&2u)?0x40u:0x80u))barrier=1;
            if(barrier){
                w16(g,(size_t)HEIGHTS+index+0x78u,0x200);w16(g,(size_t)XS+index+0x78u,projected);
                status=scr_farview_project_y(v,(uint16_t)(index+0x78u),asr(sub(r16(g,HEIGHT_BASE),0x200),3),r16(g,DIVISOR));if(status!=SCR_OK)return status;
                status=scr_visibility_rotate(v,(uint16_t)(index+0x78u),0);if(status!=SCR_OK)return status;
            }else w16(g,(size_t)HEIGHTS+index+0x78u,0x8000);
            status=scr_visibility_rotate(v,index,0);if(status!=SCR_OK)return status;
            if(cursor>=used)cursor=0;
            index=(uint8_t)(index+2u);
        }
        if(s8(index)>=s8(g[DEPTHS+g[CURRENT]]))break;
        if(r16(g,(size_t)XS+index-4u)<0x100u||r16(g,(size_t)XS+index-2u)<0x100u)continue;
        if(!(r16(g,(size_t)HEIGHTS+index+0x74u)&0x8000u)){
            if(r16(g,(size_t)XS+index+0x74u)<0x100u)continue;
        }else if(!(r16(g,(size_t)HEIGHTS+index+0x76u)&0x8000u)&&r16(g,(size_t)XS+index+0x76u)<0x100u)continue;
        break;
    }
    g[FAR_LIMIT]=index;return SCR_OK;
}
