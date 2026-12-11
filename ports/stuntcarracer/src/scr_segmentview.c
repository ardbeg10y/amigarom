/* Original setupTrackGeometryForFrame2 and transformTrackSegmentCoordinates.
 * All original coordinate/scratch fields retain their BE byte representation.
 */
#include "scr_segmentview.h"
enum {FLAGS=0xd6d0,HEIGHTS=0xd770,XS=0xd8b0,YS=0xd9f0};
static uint16_t r16(const uint8_t*g,size_t p){return(uint16_t)(((unsigned)g[p]<<8)|g[p+1u]);}
static void w16(uint8_t*g,size_t p,uint16_t v){g[p]=(uint8_t)(v>>8);g[p+1u]=(uint8_t)v;}
static uint16_t add(uint16_t a,uint16_t b){return(uint16_t)((unsigned)a+b);}
static uint16_t sub(uint16_t a,uint16_t b){return(uint16_t)((unsigned)a-b);}
static int s8(uint8_t n){return n<128u?n:(int)n-256;}
static int s16(uint16_t n){return n<32768u?n:(int)n-65536;}
static size_t curve(const scr_track_context*t,uint16_t raw){return(size_t)t->geometry_base+(uint16_t)((((unsigned)raw<<8)|(raw>>8))-0xb100u);}
static scr_status valid(scr_visibility*v,scr_track_context*t){
    if(!v||!t||!v->data||t->data!=v->data)return SCR_BAD_ARGUMENT;
    if(v->size<SCR_DATA_SIZE||t->size<SCR_DATA_SIZE)return SCR_BAD_SIZE;
    if(t->geometry_base>t->size||t->size-t->geometry_base<65536u)return SCR_BAD_TRACK;
    return SCR_OK;
}
static uint16_t height(const uint8_t*g,size_t p,uint8_t index,int wide,uint16_t base){
    uint16_t n=wide?(uint16_t)(r16(g,p+index)&0x7fffu):
        (uint16_t)((((unsigned)g[p+index]<<1)&0xe0u)|((unsigned)(g[p+index]&15u)<<8));
    return add(n,base);
}
scr_status scr_segmentview_setup(scr_visibility*v,scr_track_context*t){
    scr_status status=valid(v,t);uint8_t *g;size_t primary,alternate;
    uint8_t index,point,cut,maximum;int wide,first,last;unsigned guard=0;
    uint16_t remaining;
    if(status!=SCR_OK)return status;
    g=v->data;
    primary=curve(t,r16(g,0xd58c));alternate=curve(t,r16(g,0xd590));
    if(primary>t->size-256u||alternate>t->size-256u)return SCR_BAD_TRACK;
    remaining=sub(46,r16(g,0xd526));cut=(remaining&0x8000u)?0:(uint8_t)remaining;
    w16(g,0xd526,add(r16(g,0xd526),g[0xd46a]));maximum=g[0xd45a];index=g[0xd4c5];
    if((index&3u)||maximum>0x7cu||(maximum&1u)||index>maximum||g[0xd498]>0x3eu)return SCR_BAD_TRACK;
    g[(size_t)FLAGS+(unsigned)g[0xd498]*2u]=(uint8_t)(g[0xd485]==g[0xe31c]);
    wide=(g[0xd479]&0x80u)!=0;point=index?1u:0u;g[0xd47a]=point;
    first=index==0;last=0;
    for(;;){
        uint8_t position=wide?(uint8_t)(point*2u):point;
        int skip=0;
        if(++guard>32u)return SCR_BAD_TRACK;
        if(!last){
            if(g[primary+position]&0x80u)g[(size_t)FLAGS+index]=0;
            else if(!first && point>=cut){w16(g,(size_t)HEIGHTS+index,0x8000);w16(g,(size_t)HEIGHTS+index+2u,0x8000);skip=1;}
        }
        if(!skip){
            uint16_t current=height(g,primary,position,wide,r16(g,0xd50e)),previous;
            w16(g,(size_t)HEIGHTS+index,current);
            previous=r16(g,(size_t)HEIGHTS+index-4u);
            if(!(g[(size_t)FLAGS+index]&0x80u)){
                int usable=!(previous&0x8000u);
                if(!usable && g[0xd47f] && index>=4u){
                    previous=height(g,primary,(uint8_t)(position-(wide?2u:1u)),wide,r16(g,0xd50e));usable=1;
                }
                if(usable){uint16_t difference=sub(current,previous);if(difference&0x8000u)difference=(uint16_t)(0u-difference);
                    if(s16(difference)>=0x280 && s8(index)>=4)g[(size_t)FLAGS+index]|=0x20u;}
            }
            w16(g,(size_t)HEIGHTS+index+2u,height(g,alternate,position,wide,r16(g,0xd510)));
        }
        ++point;index=(uint8_t)(index+4u);if(wide)g[0xd47a]=point;
        first=0;
        if(s8(index)<s8(maximum))continue;
        if(index==maximum){last=1;continue;}
        {
            uint8_t position_last=wide?(uint8_t)((point-1u)*2u):(uint8_t)(point-1u);
            if(g[primary+position_last]&0x80u){
                g[(size_t)FLAGS+index-4u]=0x80;
                if(g[0xd46a]>=cut){w16(g,(size_t)HEIGHTS+index-4u,0x8000);w16(g,(size_t)HEIGHTS+index-2u,0x8000);}
            }
        }
        return SCR_OK;
    }
}
static scr_status barrier(scr_visibility*v,uint8_t index){
    uint8_t*g=v->data,previous=g[0xd514u+(index&2u)];int draw=0;scr_status status;
    if(previous&0x80u){
        if((g[0xd468]&0x80u)||(g[0xd4d1]&& !((g[0xd4d1]^index)&2u)))draw=1;
    }else{
        if(s8(previous)<4 && !(g[0xd468]&0x80u))previous=(uint8_t)(previous+0xf0u);
        draw=s16((index&2u)?sub(r16(g,(size_t)XS+index),r16(g,(size_t)XS+previous)):sub(r16(g,(size_t)XS+previous),r16(g,(size_t)XS+index)))>=0;
    }
    if(!draw)return SCR_OK;
    w16(g,(size_t)HEIGHTS+index+0x78u,0x200);w16(g,(size_t)XS+index+0x78u,r16(g,(size_t)XS+index));
    status=scr_visibility_project_y(v,(uint8_t)(index+0x78u));if(status!=SCR_OK)return status;
    return scr_visibility_rotate(v,(uint8_t)(index+0x78u),1);
}
scr_status scr_segmentview_transform(scr_visibility*v,scr_track_context*t){
    scr_status status=valid(v,t);uint8_t *g,index,limit,base;size_t definition;
    if(status!=SCR_OK)return status;
    g=v->data;
    status=scr_track_load_segment(t,g[0xd485]);if(status!=SCR_OK)return status;
    status=scr_visibility_view_segment(v,g[0xd485]);if(status!=SCR_OK)return status;
    g[0xd4f2]=(uint8_t)(g[0xd530]-g[0xd54a]);
    status=scr_segmentview_setup(v,t);if(status!=SCR_OK)return status;
    index=g[0xd460];if(index){w16(g,0xd434,r16(g,0xd76cu+index));w16(g,0xd436,r16(g,0xd76eu+index));}
    if(!(g[0x4f024]&0x80u)){
        /* MOVE.B #0 resets N before the following source BPL. Its apparent
         * reverse-data branch is unreachable in this supplied version. */
        g[0xd4ad]=0;
    }
    definition=curve(t,r16(g,0xd5bc));if(definition>=t->size)return SCR_BAD_TRACK;
    base=(uint8_t)(g[definition]+7u);
    if(g[0xd532])base=(uint8_t)(base+(uint8_t)((g[0xd497]-1u)*4u));
    g[0xd491]=base;index=g[0xd4c5];limit=g[0xd459];
    if((index&1u)||(limit&1u)||index>limit||limit>0x80u)return SCR_BAD_TRACK;
    for(;index<limit;index=(uint8_t)(index+2u))if(!(r16(g,(size_t)HEIGHTS+index)&0x8000u)){
        uint8_t position;uint16_t absolute;
        w16(g,(size_t)HEIGHTS+index+0x78u,0x8000);
        if(s8(index)<s8(g[0xd460])){w16(g,(size_t)HEIGHTS+index,0x8000);continue;}
        position=g[0xd532]?(uint8_t)(base-(uint8_t)(index*2u)):(uint8_t)(base+(uint8_t)(index*2u));
        status=scr_visibility_interpolate(v,&position);if(status!=SCR_OK)return status;
        status=scr_visibility_project_x(v,index);if(status!=SCR_OK)return status;
        status=scr_visibility_project_y(v,index);if(status!=SCR_OK)return status;
        absolute=r16(g,(size_t)XS+index);if(absolute&0x8000u)absolute=(uint16_t)(0u-absolute);
        if((g[0xd49c]&0x40u)&&s16(absolute)>=0xc00)w16(g,(size_t)HEIGHTS+index,0x8000);
        else {status=barrier(v,index);if(status!=SCR_OK)return status;}
        g[0xd514u+(index&2u)]=index;
    }
    w16(g,0xd9a0,r16(g,(size_t)XS+g[0xd514]));w16(g,0xd9a2,r16(g,(size_t)XS+g[0xd516]));
    for(index=g[0xd4c5];index<limit;index=(uint8_t)(index+2u)){
        status=scr_visibility_rotate(v,index,1);if(status!=SCR_OK)return status;
    }
    g[0x56dc0]=g[0xd514];return SCR_OK;
}
