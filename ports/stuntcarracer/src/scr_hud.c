#include "scr_hud.h"
#include "scr_render.h"
#include <string.h>

static uint16_t r16(const uint8_t *g,size_t p){return (uint16_t)(((unsigned)g[p]<<8)|g[p+1u]);}
static uint32_t r32(const uint8_t *g,size_t p){return (uint32_t)r16(g,p)<<16|r16(g,p+2u);}
static void w16(uint8_t *g,size_t p,uint16_t v){g[p]=(uint8_t)(v>>8);g[p+1u]=(uint8_t)v;}
static void w32(uint8_t *g,size_t p,uint32_t v){w16(g,p,(uint16_t)(v>>16));w16(g,p+2u,(uint16_t)v);}
void scr_hud_colors(uint8_t *g,unsigned background,unsigned foreground) {
    unsigned pair;
    if(!g)return;
    for(pair=0;pair<2u;++pair) {
        uint32_t a=(foreground&(1u<<(pair*2u)))?UINT32_C(0xffff0000):0;
        uint32_t b=(background&(1u<<(pair*2u)))?UINT32_C(0xffff0000):0;
        if(foreground&(2u<<(pair*2u)))a|=0xffffu;
        if(background&(2u<<(pair*2u)))b|=0xffffu;
        w32(g,0x4b12eu+pair*4u,a);w32(g,0x4b136u+pair*4u,b);
    }
}
static scr_status valid(uint8_t *g,size_t size,uint8_t *planar,size_t capacity) {
    if(!g || !planar)return SCR_BAD_ARGUMENT;
    if(size<SCR_DATA_SIZE || capacity<SCR_PLANAR_SIZE)return SCR_BAD_SIZE;
    if(g[0x4ab4a])return SCR_BAD_ARGUMENT;
    return SCR_OK;
}
static scr_status character(uint8_t *g,uint8_t *planar,uint8_t value) {
    unsigned x,y,word,shift,row,half,plane;
    size_t font;
    if(g[0x4b143]) {
        ++g[0x4b144];
        if(g[0x4b144]==2u){g[0x4b13f]=value;g[0x4b143]=0;}
        else g[0x4b13e]=value;
        return SCR_OK;
    }
    if(value==0x1fu){g[0x4b143]=value;g[0x4b144]=0;return SCR_OK;}
    if(value>=0x7fu) {
        if(value==0x7fu) {
            scr_status status;
            --g[0x4b13e];g[0x4b142]=g[0xd4d3];g[0xd4d3]=0;
            status=character(g,planar,0x20);g[0xd4d3]=g[0x4b142];--g[0x4b13e];
            return status;
        }
        return SCR_OK;
    }
    x=(unsigned)g[0x4b13e]*7u+g[0xd46d];word=x>>4;shift=15u-(x&15u);
    y=(uint8_t)(((unsigned)g[0x4b13f]<<3)+g[0xd46e]);
    if(g[0x4f024]==0x41u) {
        if(y<8u)return SCR_BAD_ARGUMENT;
        y-=8u;
    }
    if((size_t)y*40u+word*2u+7u*40u+4u>SCR_PLANE_SIZE)return SCR_BAD_ARGUMENT;
    g[0x4b140]=(uint8_t)word;g[0x4b141]=(uint8_t)(x&15u);
    font=0x11782u+(uint8_t)(value-0x20u)*8u;
    for(row=0;row<8u;++row) {
        uint32_t glyph=((uint32_t)g[font+row]<<9)<<shift;
        uint32_t box=UINT32_C(0x1fc00)<<shift;
        for(half=0;half<2u;++half) {
            uint16_t bits=(uint16_t)(glyph>>(half?0:16)),mask=(uint16_t)(box>>(half?0:16));
            for(plane=0;plane<4u;++plane) {
                unsigned pair=plane/2u,field=(plane&1u)?0u:16u;
                uint16_t foreground=(uint16_t)(r32(g,0x4b12eu+pair*4u)>>field);
                uint16_t background=(uint16_t)(r32(g,0x4b136u+pair*4u)>>field);
                size_t output=plane*SCR_PLANE_SIZE+(y+row)*40u+(word+half)*2u;
                uint16_t old=r16(planar,output);
                if(!(g[0xd4d3]&0x80u))old=(uint16_t)((old&(uint16_t)~mask)|(foreground&mask));
                old=(uint16_t)((old&(uint16_t)~bits)|(background&bits));w16(planar,output,old);
            }
        }
    }
    value=(uint8_t)(g[0x4b13e]+1u);g[0x4b13e]=value<45u?value:0;
    return SCR_OK;
}
scr_status scr_hud_character(uint8_t *g,size_t size,uint8_t *planar,size_t capacity,uint8_t value) {
    scr_status status=valid(g,size,planar,capacity);if(status!=SCR_OK)return status;
    return character(g,planar,value);
}
scr_status scr_hud_lap_time(uint8_t *g,size_t size,uint8_t *planar,size_t capacity,
                            uint8_t visible,unsigned row,unsigned slot) {
    scr_status status=valid(g,size,planar,capacity);uint8_t value;
    if(status!=SCR_OK)return status;
    if(row>3u || slot>=24u)return SCR_BAD_ARGUMENT;
#define C(v) do {status=character(g,planar,(uint8_t)(v));if(status!=SCR_OK)return status;}while(0)
    g[0xd4e8]=(uint8_t)slot;g[0xd489]=visible;g[0xd46e]=g[0x4fd70u+row];g[0xd4d3]=0x80;
    C(0x1f);C(0x22);C(g[0x4fd6cu+row]);g[0xd46d]=5;C(':');
    g[0x4b13e]=(uint8_t)(g[0x4b13e]+2u);g[0xd46e]=(uint8_t)(g[0xd46e]-2u);
    g[0xd46d]=2;C('.');g[0xd4d3]=0;g[0xd46e]=(uint8_t)(g[0xd46e]+2u);
    g[0x4b13e]=(uint8_t)(g[0x4b13e]-5u);g[0xd46d]=6;C((g[0xe208u+slot]&15u)+0x30u);
    ++g[0x4b13e];g[0xd46d]=3;C((g[0xe220u+slot]>>4)+0x30u);C((g[0xe220u+slot]&15u)+0x30u);
    g[0xd46d]=(uint8_t)(g[0xd46d]+4u);value=(visible&0x80u)?g[0xe238u+slot]>>4:0xf0u;
    C((uint8_t)(value+0x30u));value=(visible&0x80u)?g[0xe238u+slot]&15u:0xf0u;
    C((uint8_t)(value+0x30u));g[0xd46d]=0;g[0xd46e]=0;return SCR_OK;
#undef C
}
scr_status scr_hud_fuel(uint8_t *g,size_t size,uint8_t *planar,size_t capacity) {
    scr_status status=valid(g,size,planar,capacity);unsigned i;
    uint8_t text[5]={0x1f,9,0x16,0,0};
    if(status!=SCR_OK)return status;
    text[3]=(uint8_t)((g[0xe320]>>4)+0x30u);text[4]=(uint8_t)((g[0xe320]&15u)+0x30u);
    g[0xd46d]=4;g[0xd46e]=2;
    for(i=0;i<5u;++i){status=character(g,planar,text[i]);if(status!=SCR_OK)return status;}
    g[0xd46d]=0;g[0xd46e]=0;return SCR_OK;
}
scr_status scr_hud_labels(uint8_t *g,size_t size,uint8_t *planar,size_t capacity) {
    scr_status status=valid(g,size,planar,capacity);unsigned i;
    static const uint8_t text[8]={31,5,22,'L',31,8,22,'B'};
    if(status!=SCR_OK)return status;
    g[0xd46e]=2;g[0xd46d]=2;
    for(i=0;i<8u;++i){if(i==4u)g[0xd46d]=(uint8_t)(g[0xd46d]+2u);status=character(g,planar,text[i]);if(status!=SCR_OK)return status;}
    g[0xd46d]=0;g[0xd46e]=0;return SCR_OK;
}
scr_status scr_hud_speedometer(uint8_t *g,size_t size,uint8_t *planar,size_t capacity) {
    scr_status status=valid(g,size,planar,capacity);
    uint16_t velocity,length;unsigned plane,begin,end,color;
    if(status!=SCR_OK)return status;
    velocity=(uint16_t)((unsigned)r16(g,0xd630)-0x1100u);if(velocity&0x8000u)velocity=0;
    length=(uint16_t)(((uint32_t)velocity*0xb700u)>>23);
    if(length>=0x80u)length=(uint16_t)(length-0x80u);
    w16(g,0xd518,length);
    if(length==r16(g,0xd520))return SCR_OK;
    begin=r16(g,0xd520)+1u;end=(unsigned)length+1u;color=3;
    if(end<begin){unsigned temp=begin;begin=end;end=temp;color=0;}
    if(end>128u)return SCR_BAD_ARGUMENT;
    g[0x57d75]=(uint8_t)(color*16u+2u);
    status=scr_render_span(planar,capacity,96u+begin,96u+end,174u,color);if(status!=SCR_OK)return status;
    for(plane=0;plane<4u;++plane)memcpy(planar+plane*SCR_PLANE_SIZE+0x1b64u,planar+plane*SCR_PLANE_SIZE+0x1b3cu,16);
    w16(g,0xd520,length);return SCR_OK;
}
scr_status scr_hud_message(uint8_t *g,size_t size,uint8_t *planar,size_t capacity) {
    scr_status status=valid(g,size,planar,capacity);
    uint8_t timer,index,mode;unsigned i,color,pair;
    if(status!=SCR_OK)return status;
    if(!(g[0xd48e]&0x80u))return SCR_OK;
    timer=g[0xd46c];
    if(timer && ((timer&0x80u) || timer<3u) && g[0x4ff5b]!=0x3cu)return SCR_OK;
    if(g[0xd4a4]&0x80u)return SCR_OK;
    mode=g[0x4ff5a];
    if(!mode || mode>4u)return SCR_BAD_ARGUMENT;
    g[0xd4d3]=0x80;g[0xd4bc]=0x80;color=g[0xd488]?15u:0;
    for(pair=0;pair<2u;++pair)w32(g,0x4b136u+pair*4u,color?UINT32_MAX:0);
    g[0x57d75]=(uint8_t)(color*16u+2u);g[0xd490]=mode;index=g[0x4ff5b];
    g[0x4b13f]=4;g[0x4b13e]=19;g[0xd46d]=3;g[0xd46e]=mode==2u?5u:0u;
    do {
        if(g[0x4ff5cu+index]==0x21u) {
            g[0x4b13e]=19;g[0x4b13f]=5;g[0xd46d]=3;g[0xd46e]=2;
        }
        ++index;g[0xd448]=3;
        for(i=0;i<3u;++i) {
            uint8_t value=g[0x4ff5cu+index];
            if(value==0x3cu)g[0xd46d]=(uint8_t)(g[0xd46d]+4u);
            else {
                status=character(g,planar,value);if(status!=SCR_OK)return status;
                ++g[0xd46d];
            }
            ++index;--g[0xd448];
        }
        --g[0xd490];
    }while(g[0xd490]);
    g[0xd4d3]=0;g[0xd4bc]=0;g[0xd46d]=0;g[0xd46e]=0;
    w32(g,0x4b136,0);w32(g,0x4b13a,0);g[0x57d75]=2;
    return SCR_OK;
}
scr_status scr_hud_distance(uint8_t *g,size_t size,uint8_t *planar,size_t capacity,unsigned *leader_object) {
    scr_status status=valid(g,size,planar,capacity);uint16_t value;
    unsigned thousands=0,hundreds=0,tens=0,i;
    uint8_t text[8]={31,6,23,0,0,0,0,0},difference,player,opponent;
    int negative;
    if(leader_object)*leader_object=0;
    if(status!=SCR_OK)return status;
    if(g[0xd4ac]&3u)return SCR_OK;
    value=r16(g,0xd538);value=(uint16_t)((unsigned)value+(value>>2));value>>=2;
    while(value>=1000u){value=(uint16_t)(value-1000u);++thousands;}
    while(value>=100u){value=(uint16_t)(value-100u);++hundreds;}
    while(value>=10u){value=(uint16_t)(value-10u);++tens;}
    g[0xd417]=(uint8_t)thousands;g[0xd418]=(uint8_t)value;
    g[0xd419]=(uint8_t)hundreds;g[0xd41a]=(uint8_t)tens;
    text[3]=(g[0xd4b8]&0x80u)?'-':' ';text[4]=(uint8_t)(thousands+0x30u);
    text[5]=(uint8_t)(hundreds+0x30u);text[6]=(uint8_t)(tens+0x30u);text[7]=(uint8_t)(value+0x30u);
    g[0xd46d]=1;g[0xd46e]=4;
    for(i=0;i<8u;++i){if(i>=3u)++g[0xd46d];status=character(g,planar,text[i]);if(status!=SCR_OK)return status;}
    g[0xd46d]=0;g[0xd46e]=0;
    if(g[0xd4af])return SCR_OK;
    difference=(uint8_t)(g[0xd421]-g[0xd420]);negative=(difference&0x80u)!=0;
    if(!difference) {
        player=(uint8_t)(g[0xd41c]-g[0xe332]);if(g[0xd41c]<g[0xe332])player=(uint8_t)(player+g[0xe31a]);
        opponent=(uint8_t)(g[0xd41d]-g[0xe332]);if(g[0xd41d]<g[0xe332])opponent=(uint8_t)(opponent+g[0xe31a]);
        difference=(uint8_t)(opponent-player);negative=(difference&0x80u)!=0;
        if(!difference){value=r16(g,0xd53e);negative=value?(value&0x8000u)!=0:(g[0x4953c]&0x80u)!=0;}
    }
    g[0xd4de]=negative?7u:11u;
    if(leader_object)*leader_object=negative?15u:16u;
    return SCR_OK;
}
