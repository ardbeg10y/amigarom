/* StuntCarRacer.s tag1.1:3265..3691 and17471..18006. */
#include "scr_opponentdraw.h"

enum {
    FLAG=0xd438,AHEAD=0xd4b8,SMOOTH=0xd4ba,DISTANCE_OFFSET=0xd4ec,DISTANCE=0xd538,
    VX=0xd562,SX=0xd564,VY=0xd566,SY=0xd568,HW=0xd56a,W=0xd56c,HH=0xd56e,H=0xd570,
    XH=0xd572,YH=0xd574,VYH=0xd578,SYH=0xd57a,XQ=0xd57c,YQ=0xd57e,VYQ=0xd580,SYQ=0xd582,
    TX=0xd584,TY=0xd586,AX=0xd588,AY=0xd58a,
    MINX=0xd686,MAXX=0xd688,MINY=0xd68a,
    INPUT=0xd864,CLAMPED=0xd888,LOOKUP=0xd8b0,BOUNDS=0xd9f0,
    COLOR=0x57d75,QUEUE_OFFSET=0x59a48
};
static uint16_t r(const uint8_t *g,size_t p){return (uint16_t)(((unsigned)g[p]<<8)|g[p+1]);}
static void w(uint8_t *g,size_t p,uint16_t v){g[p]=(uint8_t)(v>>8);g[p+1]=(uint8_t)v;}
static uint32_t r32(const uint8_t *g,size_t p){return ((uint32_t)r(g,p)<<16)|r(g,p+2u);}
static int s(uint16_t v){return v<32768u?(int)v:(int)v-65536;}
static uint16_t add(uint16_t a,uint16_t b){return (uint16_t)((unsigned)a+b);}
static uint16_t sub(uint16_t a,uint16_t b){return (uint16_t)((unsigned)a-b);}
static uint16_t neg(uint16_t a){return sub(0,a);}
static uint16_t asr(uint16_t a){return (uint16_t)((a>>1)|(a&0x8000u));}
static void plus(uint8_t *g,size_t p,uint16_t v){w(g,p,add(r(g,p),v));}
static void minus(uint8_t *g,size_t p,uint16_t v){w(g,p,sub(r(g,p),v));}
static scr_status valid(scr_opponentdraw *c){
    if(!c || !c->game || !c->queue)return SCR_BAD_ARGUMENT;
    if(c->size<SCR_DATA_SIZE || c->queue_size<0x670u)return SCR_BAD_SIZE;
    return SCR_OK;
}
static scr_status edge(scr_opponentdraw *c,unsigned a,unsigned b){
    scr_status status=c->edge(c,(uint16_t)a,(uint16_t)b,c->user);
    if(status==SCR_OK)plus(c->game,QUEUE_OFFSET,4);
    return status;
}
static scr_status edges(scr_opponentdraw *c,const uint16_t (*pairs)[2],size_t count){
    size_t i;for(i=0;i<count;++i){scr_status status=edge(c,pairs[i][0],pairs[i][1]);if(status!=SCR_OK)return status;}
    return SCR_OK;
}
static void step_sizes(uint8_t *g){
    const unsigned source[4]={VX,SX,VY,SY};
    const unsigned half[4]={HW,W,HH,H},quarter[4]={XH,YH,VYH,SYH},eighth[4]={XQ,YQ,VYQ,SYQ};
    unsigned i;
    for(i=0;i<4u;++i){uint16_t v=r(g,source[i]),m=v;
        if(v&0x8000u)m=neg(m);
        m>>=1;w(g,half[i],(v&0x8000u)?neg(m):m);
        m>>=1;w(g,quarter[i],(v&0x8000u)?neg(m):m);
        m>>=1;w(g,eighth[i],(v&0x8000u)?neg(m):m);
    }
}
static void deltas(uint8_t *g,unsigned index){
    uint16_t dx=asr(sub(r(g,LOOKUP+index+4u),r(g,LOOKUP+index)));
    uint16_t dy=asr(sub(r(g,BOUNDS+index+4u),r(g,BOUNDS+index)));
    uint16_t a=(dx&0x8000u)?neg(dx):dx,b=(dy&0x8000u)?neg(dy):dy;
    if(a>=255u)a=255;
    if(b>=255u)b=255;
    w(g,SY,a);w(g,VY,b);w(g,VX,a);
    if(dx&0x8000u)w(g,VX,neg(a));else w(g,SY,neg(a));
    w(g,SX,b);if(dy&0x8000u){w(g,SX,neg(b));w(g,VY,neg(b));}
    w(g,SX,asr(r(g,SX)));w(g,SY,asr(r(g,SY)));
    w(g,TX,add(r(g,LOOKUP+index),dx));w(g,TY,add(r(g,BOUNDS+index),dy));step_sizes(g);
}
static scr_status offset_quad(scr_opponentdraw *c,int relative){
    static const uint16_t pairs[4][2]={{0x100,0x102},{0x102,0x104},{0x104,0x106},{0x106,0x100}};
    uint8_t *g=c->game;uint16_t x,y;unsigned i;
    w(g,AX,relative?sub(r(g,VX),r(g,HW)):neg(r(g,VX)));
    w(g,AY,relative?sub(r(g,VY),r(g,HH)):neg(r(g,VY)));
    x=r(g,AX);y=r(g,AY);
    w(g,LOOKUP+0x102u,x);w(g,LOOKUP+0x104u,add(x,r(g,HW)));
    w(g,BOUNDS+0x102u,y);w(g,BOUNDS+0x104u,add(y,r(g,HH)));
    x=sub(x,r(g,SX));y=sub(y,r(g,SY));
    w(g,LOOKUP+0x100u,x);w(g,LOOKUP+0x106u,add(x,r(g,HW)));
    w(g,BOUNDS+0x100u,y);w(g,BOUNDS+0x106u,add(y,r(g,HH)));
    for(i=0x100u;i<=0x106u;i+=2u){plus(g,LOOKUP+i,r(g,TX));plus(g,BOUNDS+i,r(g,TY));}
    plus(g,LOOKUP+0x104u,1);plus(g,LOOKUP+0x106u,1);plus(g,BOUNDS+0x100u,1);plus(g,BOUNDS+0x106u,1);
    return edges(c,pairs,4);
}
static scr_status rendering_coordinates(scr_opponentdraw *c){
    static const uint16_t pairs[4][2]={{0x108,0x10a},{0x10a,0x10c},{0x10c,0x10e},{0x10e,0x108}};
    uint8_t *g=c->game;unsigned i;scr_status status;
    w(g,QUEUE_OFFSET,0x620);status=offset_quad(c,0);if(status!=SCR_OK)return status;
    status=offset_quad(c,1);if(status!=SCR_OK)return status;w(g,QUEUE_OFFSET,0x5f0);
    w(g,LOOKUP+0x10eu,sub(r(g,HW),r(g,W)));w(g,BOUNDS+0x10eu,sub(r(g,HH),r(g,H)));
    w(g,LOOKUP+0x108u,sub(neg(r(g,HW)),r(g,W)));w(g,BOUNDS+0x108u,sub(neg(r(g,HH)),r(g,H)));
    w(g,LOOKUP+0x10cu,add(add(r(g,SX),r(g,XH)),r(g,XQ)));
    w(g,BOUNDS+0x10cu,add(add(r(g,SY),r(g,VYH)),r(g,VYQ)));
    w(g,LOOKUP+0x10au,sub(sub(r(g,SX),r(g,XH)),r(g,XQ)));
    w(g,BOUNDS+0x10au,sub(sub(r(g,SY),r(g,VYH)),r(g,VYQ)));
    for(i=0x108u;i<=0x10eu;i+=2u){plus(g,LOOKUP+i,r(g,TX));plus(g,BOUNDS+i,r(g,TY));}
    plus(g,LOOKUP+0x10cu,1);plus(g,LOOKUP+0x10eu,1);plus(g,BOUNDS+0x108u,1);plus(g,BOUNDS+0x10eu,1);
    return edges(c,pairs,4);
}
static scr_status quadrilateral_vertices(scr_opponentdraw *c){
    static const uint16_t pairs[8][2]={{0x110,0x112},{0x112,0x114},{0x114,0x116},{0x116,0x110},
        {0x108,0x110},{0x10e,0x116},{0x10a,0x112},{0x10c,0x114}};
    uint8_t *g=c->game;unsigned i;scr_status status;
    w(g,LOOKUP+0x114u,r(g,HW));w(g,LOOKUP+0x116u,sub(r(g,HW),r(g,W)));
    w(g,BOUNDS+0x114u,r(g,HH));w(g,BOUNDS+0x116u,sub(r(g,HH),r(g,H)));
    w(g,LOOKUP+0x112u,neg(r(g,HW)));w(g,LOOKUP+0x110u,sub(neg(r(g,HW)),r(g,W)));
    w(g,BOUNDS+0x112u,neg(r(g,HH)));w(g,BOUNDS+0x110u,sub(neg(r(g,HH)),r(g,H)));
    for(i=0x110u;i<=0x116u;i+=2u){plus(g,LOOKUP+i,r(g,TX));plus(g,BOUNDS+i,r(g,TY));}
    plus(g,LOOKUP+0x114u,1);plus(g,LOOKUP+0x116u,1);plus(g,BOUNDS+0x110u,1);plus(g,BOUNDS+0x116u,1);
    w(g,QUEUE_OFFSET,0x600);status=edges(c,pairs,8);if(status!=SCR_OK)return status;
    w(g,QUEUE_OFFSET,0x640);status=offset_quad(c,0);if(status!=SCR_OK)return status;return offset_quad(c,1);
}
scr_status scr_opponentdraw_prepare(scr_opponentdraw *c){
    static const uint16_t transforms[4][2]={{0xf4,0xa},{0xf8,0xe},{0xf6,0x10},{0xfa,0x14}};
    static const uint16_t pairs[4][2]={{0x118,0x11c},{0x118,0x11a},{0x11a,0x11e},{0x11c,0x11e}};
    uint8_t *g;uint16_t x,d,base;unsigned i;scr_status status=valid(c);
    if(status!=SCR_OK)return status;
    if(!c->project || !c->edge)return SCR_BAD_ARGUMENT;
    g=c->game;
    x=r(g,INPUT);d=add(r(g,MINX),0x50);w(g,CLAMPED,s(x)<s(d)?x:d);
    x=r(g,INPUT+4u);d=add(r(g,MAXX),0x50);w(g,CLAMPED+4u,s(x)<s(d)?x:d);
    d=asr(sub(r(g,MAXX),r(g,MINX)));base=r(g,MINY);
    x=r(g,INPUT+2u);w(g,CLAMPED+2u,s(x)<s(add(sub(base,d),0x50))?x:add(sub(base,d),0x50));
    x=r(g,INPUT+6u);w(g,CLAMPED+6u,s(x)<s(add(add(base,d),0x50))?x:add(add(base,d),0x50));
    for(i=0;i<4u;++i){status=c->project(c,transforms[i][0],transforms[i][1],c->user);if(status!=SCR_OK)return status;}
    deltas(g,0xf4);status=rendering_coordinates(c);if(status!=SCR_OK)return status;
    x=r(g,SX);d=sub(r(g,SY),1);minus(g,LOOKUP+0x118u,x);minus(g,LOOKUP+0x11cu,x);
    minus(g,BOUNDS+0x118u,d);minus(g,BOUNDS+0x11cu,d);
    deltas(g,0xf6);status=quadrilateral_vertices(c);if(status!=SCR_OK)return status;
    x=r(g,SX);d=r(g,SY);minus(g,LOOKUP+0x11au,x);minus(g,LOOKUP+0x11eu,x);
    minus(g,BOUNDS+0x11au,d);minus(g,BOUNDS+0x11eu,d);
    w(g,QUEUE_OFFSET,0x660);return edges(c,pairs,4);
}
static scr_status part(scr_opponentdraw *c,const uint8_t offsets[4],unsigned base,uint8_t color){
    uint32_t handles[4],flags=0xffffffffu;unsigned i;
    for(i=0;i<4u;++i){uint32_t value=r32(c->queue,base+offsets[i]);flags&=value;handles[i]=value&0xffffffu;if(!handles[i])return SCR_OK;}
    if(flags&0x0f000000u)return SCR_OK;
    c->game[COLOR]=(uint8_t)((unsigned)color*16u+2u);return c->quad(c,handles,color,c->user);
}
static scr_status render(scr_opponentdraw *c,int prepare){
    static const uint8_t offsets[10][4]={{0,4,8,12},{0x60,0x64,0x68,0x6c},{0x70,0x74,0x78,0x7c},
        {0x20,0x38,0x10,0x30},{0x18,0x3c,0x28,0x34},{0x10,0x14,0x18,0x1c},
        {0x38,0x24,0x3c,0x14},{0x30,0x1c,0x34,0x2c},{0x40,0x44,0x48,0x4c},{0x50,0x54,0x58,0x5c}};
    static const uint8_t colors[10]={5,0,0,12,12,10,15,9,0,0};
    uint8_t *g;uint16_t saved,distance;unsigned i;scr_status status=valid(c);
    if(status!=SCR_OK)return status;
    g=c->game;distance=r(g,DISTANCE);
    if((g[AHEAD]&0x80u) || distance<10u || s(distance)>=3200)return SCR_OK;
    if(!c->quad)return SCR_BAD_ARGUMENT;
    saved=r(g,QUEUE_OFFSET);w(g,QUEUE_OFFSET,0x5e0);
    if(prepare){status=scr_opponentdraw_prepare(c);if(status!=SCR_OK){w(g,QUEUE_OFFSET,saved);return status;}}
    g[FLAG]=0x80;w(g,QUEUE_OFFSET,0x5e0);
    for(i=0;i<10u;++i){
        if(!i){int offset=s(r(g,DISTANCE_OFFSET));if(g[SMOOTH] || offset<28 || offset>228)continue;w(g,QUEUE_OFFSET,0x660);}
        status=part(c,offsets[i],i?0x5e0u:0x660u,colors[i]);
        if(!i)w(g,QUEUE_OFFSET,0x5e0);
        if(status!=SCR_OK)break;
    }
    g[FLAG]=0;w(g,QUEUE_OFFSET,saved);return status;
}
scr_status scr_opponentdraw_render(scr_opponentdraw *c){return render(c,1);}
scr_status scr_opponentdraw_render_prepared(scr_opponentdraw *c){return render(c,0);}
