#include "scr_menu.h"
#include "scr_hud.h"
#include "scr_preview.h"
#include <stdlib.h>
#include <string.h>

struct scr_menu {
    uint8_t *game,*planar,*rgb;
    size_t size,palette;
    scr_menu_page page;
    uint8_t held[128],name_length,name[12];
    uint8_t lap_records[256],race_records[256];
    char notice[41];
    scr_preview *preview;
};
static uint16_t r16(const uint8_t *g,size_t p){return(uint16_t)(((unsigned)g[p]<<8)|g[p+1u]);}
static uint32_t r32(const uint8_t *g,size_t p){return(uint32_t)r16(g,p)<<16|r16(g,p+2u);}
static void w16(uint8_t *g,size_t p,uint16_t v){g[p]=(uint8_t)(v>>8);g[p+1u]=(uint8_t)v;}
static void w32(uint8_t *g,size_t p,uint32_t v){w16(g,p,(uint16_t)(v>>16));w16(g,p+2u,(uint16_t)v);}
static scr_status valid(uint8_t *g,size_t size,uint8_t *planar,size_t capacity){
    if(!g || !planar)return SCR_BAD_ARGUMENT;
    if(size<SCR_DATA_SIZE || capacity<SCR_PLANAR_SIZE)return SCR_BAD_SIZE;
    return SCR_OK;
}
static void mask(uint8_t *g,size_t offset,unsigned color){
    unsigned p;
    g[0x57d75]=(uint8_t)(color*16u+2u);
    for(p=0;p<2u;++p){uint32_t v=0;
        if(color&(1u<<(p*2u)))v=UINT32_C(0xffff0000);
        if(color&(2u<<(p*2u)))v|=UINT32_C(0xffff);
        w32(g,offset+p*4u,v);
    }
}
static void background(uint8_t *g,unsigned color){mask(g,0x4b136,color);}
static void foreground(uint8_t *g,unsigned color){mask(g,0x4b12e,color);}

scr_status scr_menu_move(uint8_t *g,size_t size,uint8_t flags){
    uint8_t selected;
    if(!g)return SCR_BAD_ARGUMENT;
    if(size<SCR_DATA_SIZE)return SCR_BAD_SIZE;
    selected=g[0xd4d6];
    if(!(flags&3u))return SCR_OK;
    if(flags&1u){selected=(uint8_t)(selected-1u);if(selected&0x80u)selected=0;}
    else if(selected<=g[0xd48d])selected=(uint8_t)(selected+1u);
    g[0xd4d6]=selected;return SCR_OK;
}
scr_status scr_menu_set_track(uint8_t *g,size_t size,unsigned lookup){
    if(!g)return SCR_BAD_ARGUMENT;
    if(size<SCR_DATA_SIZE)return SCR_BAD_SIZE;
    if(lookup>=8u)return SCR_BAD_ARGUMENT;
    g[0xe333]=g[0x561c2u+lookup];return g[0xe333]<8u?SCR_OK:SCR_BAD_TRACK;
}
scr_status scr_menu_frame(uint8_t *g,size_t size,uint8_t *planar,size_t capacity){
    unsigned plane,row,word;scr_status status=valid(g,size,planar,capacity);
    if(status!=SCR_OK)return status;
    background(g,1);foreground(g,3);g[0xd4d3]=0x80;
    for(plane=0;plane<4u;++plane){uint16_t color=plane<2u?0xffffu:0;
        for(row=65;row<67u;++row)for(word=4;word<16u;++word)
            w16(planar,plane*SCR_PLANE_SIZE+row*40u+word*2u,color);
        for(row=67;row<192u;++row)for(word=2;word<16u;++word)
            w16(planar,plane*SCR_PLANE_SIZE+row*40u+word*2u,color);
    }
    return SCR_OK;
}
scr_status scr_menu_cursor(uint8_t *g,size_t size,uint8_t *planar,size_t capacity,uint8_t segments){
    unsigned block,row,word,plane,rows;size_t source,destination;
    uint8_t position,index;
    scr_status status=valid(g,size,planar,capacity);if(status!=SCR_OK)return status;
    index=g[0xd416];
    if(index>=14u || segments<2u || segments>16u || g[0x56518]>3u)return SCR_BAD_ARGUMENT;
    g[0xd554]=(uint8_t)(segments-2u);
#define C(v) do{status=scr_hud_character(g,size,planar,capacity,(uint8_t)(v));if(status!=SCR_OK)return status;}while(0)
    C(31);C(5);position=g[0x563f4u+index];g[0xd45e]=position;C(position);
    if(position<2u)return SCR_BAD_ARGUMENT;
    source=0x15552u-0x500u+r32(g,0x5651au+g[0x56518]*4u);
    destination=(size_t)position*320u-360u+4u;
    rows=g[0x56518]==3u?25u:17u;
    for(block=0;block<(unsigned)segments-1u;++block){
        size_t src=source+(block?160u:0u),dst=destination+(block?40u+(size_t)block*320u:0u);
        unsigned height=block?16u:rows;
        if(src+height*160u>size || dst+(height-1u)*40u+28u>SCR_PLANE_SIZE)return SCR_BAD_ARGUMENT;
        for(row=0;row<height;++row)for(word=0;word<14u;++word)for(plane=0;plane<4u;++plane)
            w16(planar,plane*SCR_PLANE_SIZE+dst+row*40u+word*2u,r16(g,src+row*160u+word*8u+plane*2u));
        g[0xd554]=(uint8_t)(g[0xd554]-1u);
    }
    g[0x56518]=2;background(g,0);++g[0xd416];g[0xd46e]=4;return SCR_OK;
#undef C
}
static scr_status character(scr_menu *m,uint8_t c){
    return scr_hud_character(m->game,m->size,m->planar,SCR_PLANAR_SIZE,c);
}
static scr_status position(scr_menu *m,uint8_t x,uint8_t y){
    scr_status status=character(m,31);if(status!=SCR_OK)return status;
    status=character(m,x);return status==SCR_OK?character(m,y):status;
}
static scr_status string(scr_menu *m,size_t table,uint8_t offset){
    unsigned length=0;uint8_t index=offset;
    do{uint8_t c=m->game[table+index];scr_status status;
        if(c==0xffu)return SCR_OK;
        status=character(m,c);if(status!=SCR_OK)return status;
        ++index;
    }while(++length<256u);
    return SCR_BAD_ARGUMENT;
}
static scr_status literal(scr_menu *m,const char *text){
    while(*text){scr_status status=character(m,(uint8_t)*text++);if(status!=SCR_OK)return status;}
    return SCR_OK;
}
static scr_status number(scr_menu *m,unsigned n){
    scr_status status;
    if(n>=100u){status=character(m,(uint8_t)('0'+n/100u));if(status!=SCR_OK)return status;}
    if(n>=10u){status=character(m,(uint8_t)('0'+(n/10u)%10u));if(status!=SCR_OK)return status;}
    return character(m,(uint8_t)('0'+n%10u));
}
static scr_status fixed_name(scr_menu *m,size_t table,unsigned index,unsigned length){
    unsigned i;if(index>=16u)return SCR_BAD_ARGUMENT;
    m->game[0xd41b]=(uint8_t)length;
    for(i=0;i<length;++i){scr_status status=character(m,m->game[table+index*16u+i]);if(status!=SCR_OK)return status;}
    return SCR_OK;
}
#define TRY(expression) do{scr_status s_=(expression);if(s_!=SCR_OK)return s_;}while(0)
static scr_status header(scr_menu *m){
    uint8_t *g=m->game;g[0xd45f]=g[0xe2ce];TRY(scr_menu_frame(g,m->size,m->planar,SCR_PLANAR_SIZE));background(g,15);
    if(g[0x55e30] || g[0x50475])return SCR_OK;
    if(g[0x50476])TRY(string(m,0x5047f,0xa0));
    else{
        if(g[0xe2d0]){g[0x4c057]=9;TRY(string(m,0x4bf9a,0xbb));}
        else{g[0x55c56]=9;TRY(string(m,0x55c54,0));}
        TRY(character(m,(uint8_t)(0x34u-g[0xd45f])));
    }
    background(g,1);return SCR_OK;
}
static scr_status options(scr_menu *m){
    uint8_t *g=m->game;unsigned i,last=(unsigned)g[0xd48d]+1u;
    if(last>3u)return SCR_BAD_ARGUMENT;
    TRY(header(m));background(g,1);g[0xd4ca]=0;
    TRY(string(m,(g[0x50475]&0x80u)?0x5047f:0x4bf9a,0));background(g,0);
    g[0xd416]=0;g[0x56518]=2;
    for(i=0;i<=last;++i){uint8_t group=g[0xd48b];
        g[0xd418]=(uint8_t)i;
        if(i==g[0xd4d6])g[0x56518]=(uint8_t)(g[0xd4ca]?0u:1u);
        TRY(scr_menu_cursor(g,m->size,m->planar,SCR_PLANAR_SIZE,2));
        TRY(character(m,(uint8_t)(i+0x31u)));TRY(character(m,'.'));TRY(character(m,' '));
        TRY(string(m,(g[0x50475]&0x80u)?0x5047f:0x4bf9a,g[0x4d5d0u+group+i]));
        if(group==0x18u)TRY(character(m,(uint8_t)(i+0x31u)));
        if(group==0x1cu && i<=g[0xd48d]){
            unsigned lookup=(unsigned)g[0x5047c]*2u+i;if(lookup>=8u)return SCR_BAD_ARGUMENT;
            TRY(string(m,0x55c54,0x23));TRY(fixed_name(m,0x106aa,g[0x561c2u+lookup],15));
        }
    }
    return SCR_OK;
}
scr_status scr_menu_draw_options(uint8_t *g,size_t size,uint8_t *planar,size_t capacity,
                                    uint8_t selected,uint8_t group,uint8_t count){
    scr_menu m;scr_status status=valid(g,size,planar,capacity);if(status!=SCR_OK)return status;
    if(!count || count>3u || selected>count || group>0x1cu)return SCR_BAD_ARGUMENT;
    memset(&m,0,sizeof(m));m.game=g;m.size=size;m.planar=planar;
    g[0xd48d]=(uint8_t)(count-1u);g[0xd48b]=group;g[0xd4d6]=selected;
    return options(&m);
}
static scr_status track_name(scr_menu *m,unsigned track){
    if(track>=8u)return SCR_BAD_TRACK;
    return fixed_name(m,0x106aa,track,15);
}
static scr_status portrait_name(scr_menu *m,size_t destination,unsigned driver){
    uint8_t *g=m->game;unsigned i,trailing=0;uint8_t saved=g[0xd4d3];
    size_t name=0x105abu+driver*16u;
    for(i=12;i>0u && g[name+i-1u]==' ';--i)++trailing;
    destination+=0x6e0u;
    if(destination+7u*40u+14u>SCR_PLANE_SIZE)return SCR_BAD_ARGUMENT;
    g[0xd4d3]=0x80;g[0xd46d]=3;g[0x4ab4a]=0x80;
    w32(g,0x4ab4c,(uint32_t)destination); /* Native framebuffer offset, not guest address. */
    g[0x4b143]=0;g[0x4b144]=2;g[0x4b13e]=(uint8_t)(trailing/2u);g[0x4b13f]=0;
    background(g,1);g[0xd46e]=0;
    for(i=0;i<12u;++i){
        unsigned index=(uint8_t)(g[name+i]-0x20u)&0x7fu;
        unsigned offset=(index%32u)*6u,bit_offset=offset&15u;
        size_t font=0x18bc2u+(index/32u)*0xf00u+(offset>>4)*8u;
        unsigned x=(unsigned)g[0x4b13e]*6u+g[0xd46d],word=x>>4,shift=15u-(x&15u),row,half,plane;
        g[0x4b140]=(uint8_t)word;g[0x4b141]=(uint8_t)(x&15u);g[0x4ab4b]=(uint8_t)bit_offset;
        for(row=0;row<8u;++row){unsigned column,bits=0;
            for(column=0;column<6u;++column){unsigned bit=bit_offset+column;
                uint16_t source=r16(g,font+row*160u+(bit>=16u?8u:0u));
                bits=(bits<<1)|((unsigned)source>>(15u-(bit&15u))&1u);
            }
            {
                uint32_t glyph=((uint32_t)(bits<<2)<<9)<<shift;
                for(half=0;half<2u;++half)for(plane=0;plane<4u;++plane){
                    uint16_t shape=(uint16_t)(glyph>>(half?0:16));
                    uint16_t ink=(uint16_t)(r32(g,0x4b136u+(plane/2u)*4u)>>((plane&1u)?0:16));
                    size_t out=plane*SCR_PLANE_SIZE+destination+row*40u+(word+half)*2u;
                    uint16_t old=r16(m->planar,out);
                    w16(m->planar,out,(uint16_t)((old&(uint16_t)~shape)|(ink&shape)));
                }
            }
        }
        ++g[0x4b13e];if(g[0x4b13e]>=45u)g[0x4b13e]=0;
    }
    g[0xd46d]=0;g[0x4ab4a]=0;g[0xd4d3]=saved;return SCR_OK;
}
/* Original local portrait copy: raw interleaved imagePlayers, five words by
 * 55 lines. The statistics fade/mask effect is not applied to these pages.
 */
static scr_status portrait(scr_menu *m,unsigned driver,unsigned layout){
    uint8_t *g=m->game;size_t source,destination;unsigned row,word,plane;
    if(driver>=12u || layout>=31u)return SCR_BAD_ARGUMENT;
    g[0x4a4bb]=(uint8_t)driver;g[0x4a3a2]=(uint8_t)driver;g[0x4a4c8]=0;
    source=0x27396u+r32(g,0x4a3a4u+g[0x4a420u+driver]*4u);
    destination=r32(g,0x4a3a4u+layout*4u);
    w32(g,0x4ab4c,(uint32_t)destination);
    if(source+54u*160u+40u>m->size || destination+54u*40u+10u>SCR_PLANE_SIZE)return SCR_BAD_ARGUMENT;
    for(row=0;row<55u;++row)for(word=0;word<5u;++word)for(plane=0;plane<4u;++plane)
        w16(m->planar,plane*SCR_PLANE_SIZE+destination+row*40u+word*2u,
            r16(g,source+row*160u+word*8u+plane*2u));
    return driver==11u?portrait_name(m,destination,driver):SCR_OK;
}
scr_status scr_menu_draw_portrait(uint8_t *g,size_t size,uint8_t *planar,size_t capacity,unsigned driver,unsigned layout){
    scr_menu m;scr_status status=valid(g,size,planar,capacity);if(status!=SCR_OK)return status;
    if(g[0x50476] || g[0x4953c] || g[0x4a4ba])return SCR_BAD_ARGUMENT;
    memset(&m,0,sizeof(m));m.game=g;m.size=size;m.planar=planar;return portrait(&m,driver,layout);
}
static scr_status matchup(scr_menu *m){
    uint8_t *g=m->game;unsigned player=g[0x50479],opponent=g[0xe329];
    if(player>=12u || opponent>=12u)return SCR_BAD_ARGUMENT;
    TRY(header(m));g[0xd46e]=0;g[0x55c63]=0x0b;background(g,1);
    TRY(string(m,0x55c54,0x0d));TRY(number(m,(unsigned)g[0x5047b]+1u));
    TRY(string(m,0x55c54,0xf4));TRY(number(m,g[0x50478]));
    TRY(portrait(m,player,12));TRY(portrait(m,opponent,13));
    background(g,15);TRY(position(m,9,20));TRY(string(m,0x55c54,0x23));TRY(track_name(m,g[0xe333]));
    background(g,1);TRY(position(m,11,23));return literal(m,"Press fire to continue");
}
static scr_status standings(scr_menu *m){
    uint8_t *g=m->game;unsigned i,base;
    if(g[0xe2ce]>=4u)return SCR_BAD_ARGUMENT;
    base=g[0x4c442u+g[0xe2ce]];
    if(base>9u)return SCR_BAD_ARGUMENT;
    TRY(header(m));background(g,1);g[0xd46e]=0;TRY(string(m,0x55c54,0x86));
    for(i=0;i<3u;++i){unsigned driver=g[0xe30eu+base+i];
        if(driver>=12u)return SCR_BAD_ARGUMENT;
        TRY(position(m,6,(uint8_t)(16u+i*2u)));background(g,0);TRY(fixed_name(m,0x105aa,driver,13));
        TRY(position(m,19,(uint8_t)(16u+i*2u)));TRY(number(m,g[0xe2f6u+driver]));
        TRY(position(m,24,(uint8_t)(16u+i*2u)));TRY(number(m,g[0xe2deu+driver]));
        TRY(position(m,28,(uint8_t)(16u+i*2u)));TRY(number(m,g[0xe2eau+driver]));
        TRY(position(m,33,(uint8_t)(16u+i*2u)));TRY(number(m,g[0xe302u+driver]));
    }
    g[0xd46e]=0;return SCR_OK;
}
static scr_status result_image(scr_menu *m,int promotion){
    uint8_t *g=m->game;size_t source;size_t consumed;
    if(promotion)source=0x4274c;
    else if(!(g[0xd4b4]&0x80u))source=0x3607c;
    else source=g[0xd5a2]?0x2f0b6u:0x3c83eu;
    m->palette=source+2u;
    if(g[source]&0x80u)return scr_decode_image(g+source+34u,m->size-source-34u,m->planar,SCR_PLANAR_SIZE,&consumed);
    return scr_deinterleave_words(g+source+34u,m->size-source-34u,m->planar,SCR_PLANAR_SIZE);
}
static scr_status record_time(scr_menu *m,const uint8_t *record){
    unsigned i;
    if(record[12]>=9u || !(record[12]|record[13]))return literal(m,"-------");
    TRY(character(m,(uint8_t)('0'+record[12])));TRY(character(m,':'));
    for(i=13;i<=14u;++i){
        if(i==14u)TRY(character(m,'.'));
        TRY(character(m,(uint8_t)('0'+(record[i]>>4))));TRY(character(m,(uint8_t)('0'+(record[i]&15u))));
    }
    return SCR_OK;
}
static scr_status records(scr_menu *m){
    uint8_t *g=m->game;unsigned row,j,context=g[0xe2d0]?128u:0u;size_t consumed;
    m->palette=0x224d0;
    TRY(scr_decode_image(g+0x224f0,m->size-0x224f0u,m->planar,SCR_PLANAR_SIZE,&consumed));
    g[0x4f024]=0x42;background(g,15);foreground(g,3);g[0xd4d3]=0x80;g[0xd46e]=0;
    g[0xd46d]=2;TRY(string(m,0x50592,0x3b));
    if(context){background(g,7);TRY(string(m,0x50592,0x4b));}
    background(g,8);TRY(string(m,0x50592,0x5b));g[0xd416]=7;
    for(row=0;row<8u;++row){unsigned track=7u-row,kind;
        TRY(position(m,0,(uint8_t)(9u+row*2u)));g[0xd46d]=1;background(g,15);
        TRY(character(m,g[0x516e0u+track*2u]));TRY(character(m,g[0x516e1u+track*2u]));TRY(character(m,' '));
        g[0xd46d]=4;g[0xd448]=0;
        for(kind=0;kind<2u;++kind){const uint8_t *r=(kind?m->race_records:m->lap_records)+context+track*16u;
            background(g,7);for(j=0;j<12u;++j)TRY(character(m,r[j]));
            background(g,15);TRY(character(m,' '));--g[0xd46d];
            g[0xe208]=r[12];g[0xe220]=r[13];g[0xe238]=r[14];TRY(record_time(m,r));
            g[0xd448]^=0x80u;
            if(!kind){TRY(literal(m,"  "));g[0xd46d]=2;}
        }
        --g[0xd416];
    }
    g[0xd46d]=0;
    return SCR_OK;
}
static scr_status name_page(scr_menu *m){
    uint8_t *g=m->game;unsigned i;TRY(header(m));g[0xd46e]=0;background(g,1);TRY(string(m,0x55c54,0xe0));
    g[0xd416]=1;TRY(scr_menu_cursor(g,m->size,m->planar,SCR_PLANAR_SIZE,2));
    foreground(g,2);background(g,0);g[0xd46e]=0;TRY(position(m,14,16));TRY(character(m,'>'));
    for(i=0;i<m->name_length;++i)TRY(character(m,m->name[i]));
    foreground(g,3);return SCR_OK;
}
static scr_status redraw(scr_menu *m){
    uint8_t *g=m->game;
    if(m->page==SCR_MENU_PREVIEW){
        if(!m->preview)return SCR_BAD_ARGUMENT;
        memcpy(m->planar,scr_preview_planar(m->preview),SCR_PLANAR_SIZE);
        memcpy(m->rgb,scr_preview_rgb(m->preview),SCR_RGB_SIZE);return SCR_OK;
    }
    m->palette=0x15532;g[0x4ab4a]=0;g[0xd472]=0;g[0xd4bc]=0x80;g[0x4f024]=0x41;
    g[0x4b143]=0;g[0x4b144]=0;g[0xd46d]=0;g[0xd46e]=0;g[0x56518]=2;
    TRY(scr_deinterleave_words(g+0x15552,m->size-0x15552u,m->planar,SCR_PLANAR_SIZE));
    if(m->page==SCR_MENU_RESULTS || m->page==SCR_MENU_PROMOTION)TRY(result_image(m,m->page==SCR_MENU_PROMOTION));
    else if(m->page==SCR_MENU_MATCHUP)TRY(matchup(m));
    else if(m->page==SCR_MENU_STANDINGS)TRY(standings(m));
    else if(m->page==SCR_MENU_RECORDS)TRY(records(m));
    else if(m->page==SCR_MENU_NAME)TRY(name_page(m));
    else TRY(options(m));
    if(m->notice[0]){
        background(g,1);foreground(g,3);g[0xd46d]=0;g[0xd46e]=0;
        TRY(position(m,3,24));TRY(literal(m,m->notice));
    }
    return scr_planar_rgb(m->planar,SCR_PLANAR_SIZE,g+m->palette,32,m->rgb,SCR_RGB_SIZE);
}
scr_status scr_menu_show(scr_menu *m,scr_menu_page page){
    uint8_t *g;unsigned last=0,selected=0,group=0;
    if(!m || page<SCR_MENU_MAIN || page>SCR_MENU_PREVIEW)return SCR_BAD_ARGUMENT;
    if(page==SCR_MENU_PREVIEW){
        scr_status status;scr_preview *next=scr_preview_create(m->game,m->size,m->game[0xe333],&status);
        if(!next)return status;
        scr_preview_destroy(m->preview);m->preview=next;m->page=page;
        memset(m->held,0,sizeof(m->held));m->notice[0]=0;return redraw(m);
    }
    scr_preview_destroy(m->preview);m->preview=NULL;
    g=m->game;m->page=page;g[0x50475]=0;memset(m->held,0,sizeof(m->held));m->notice[0]=0;
    switch(page){
    case SCR_MENU_MAIN:last=3;selected=(g[0xe322]&0x80u)?2u:1u;break;
    case SCR_MENU_GAME_MODE:last=2;group=0x10;g[0x50475]=0x80;break;
    case SCR_MENU_DIVISION:last=3;group=0x18;selected=(g[0xe2ce]&3u)^3u;g[0x50475]=0x80;break;
    case SCR_MENU_TRACK:last=2;group=0x1c;selected=g[0xe322]&1u;g[0x50475]=0x40;break;
    case SCR_MENU_STORAGE:last=3;group=4;selected=3;break;
    default:break;
    }
    g[0xd48d]=(uint8_t)(last?last-1u:0u);g[0xd48b]=(uint8_t)group;g[0xd4d6]=(uint8_t)selected;
    return redraw(m);
}
scr_menu *scr_menu_create(uint8_t *g,size_t size,scr_menu_page page,scr_status *out){
    scr_menu *m=NULL;scr_status status=SCR_BAD_ARGUMENT;unsigned i;
    if(!g || page<SCR_MENU_MAIN || page>SCR_MENU_PREVIEW)goto end;
    if(size<SCR_DATA_SIZE){status=SCR_BAD_SIZE;goto end;}
    m=calloc(1,sizeof(*m));if(!m){status=SCR_NO_MEMORY;goto end;}
    m->game=g;m->size=size;m->planar=malloc(SCR_PLANAR_SIZE);m->rgb=malloc(SCR_RGB_SIZE);
    if(!m->planar || !m->rgb){status=SCR_NO_MEMORY;goto fail;}
    for(i=0;i<16u;++i){memcpy(m->lap_records+i*16u,g+0x4e830,16);memcpy(m->race_records+i*16u,g+0x4e830,16);}
    status=scr_menu_show(m,page);if(status!=SCR_OK)goto fail;
    if(out)*out=SCR_OK;
    return m;
fail:scr_menu_destroy(m);m=NULL;
end:if(out)*out=status;return m;
}
void scr_menu_destroy(scr_menu *m){if(m){scr_preview_destroy(m->preview);free(m->rgb);free(m->planar);free(m);}}
scr_menu_page scr_menu_current_page(const scr_menu *m){return m?m->page:SCR_MENU_MAIN;}
const uint8_t *scr_menu_rgb(const scr_menu *m){return m?m->rgb:NULL;}
const uint8_t *scr_menu_planar(const scr_menu *m){return m?m->planar:NULL;}
scr_status scr_menu_set_records(scr_menu *m,const uint8_t *lap,size_t lap_size,const uint8_t *race,size_t race_size){
    if(!m || !lap || !race)return SCR_BAD_ARGUMENT;
    if(lap_size!=256u || race_size!=256u)return SCR_BAD_SIZE;
    memcpy(m->lap_records,lap,256);memcpy(m->race_records,race,256);
    return m->page==SCR_MENU_RECORDS?redraw(m):SCR_OK;
}
scr_status scr_menu_set_notice(scr_menu *m,const char *text){
    unsigned i=0;if(!m)return SCR_BAD_ARGUMENT;
    if(text)for(;i<40u && text[i];++i){unsigned char c=(unsigned char)text[i];m->notice[i]=(char)(c>=32u&&c<127u?c:' ');}
    m->notice[i]=0;return redraw(m);
}
static void action(scr_menu *m,scr_menu_action *a,scr_menu_action_kind kind){
    a->kind=kind;a->track_index=m->game[0xe333];
    a->division=m->game[kind==SCR_MENU_ACTION_PRACTICE?0x5047cu:0xe2ceu];
    a->player_id=m->game[0x50479];a->selected=m->game[0xd4d6];
}
static scr_status confirm(scr_menu *m,scr_menu_action *a){
    uint8_t *g=m->game;unsigned n=g[0xd4d6];
    switch(m->page){
    case SCR_MENU_MAIN:
        if(!n)return scr_menu_show(m,SCR_MENU_RECORDS);
        if(n==1u){g[0x5047d]=0;return scr_menu_show(m,SCR_MENU_DIVISION);}
        if(n==2u){g[0xe322]=0x80;action(m,a,SCR_MENU_ACTION_START_SEASON);return SCR_OK;}
        return scr_menu_show(m,SCR_MENU_STORAGE);
    case SCR_MENU_GAME_MODE:
        if(!n){m->name_length=0;memset(m->name,' ',12);g[0x50476]=0;return scr_menu_show(m,SCR_MENU_NAME);}
        action(m,a,n==1u?SCR_MENU_ACTION_MULTIPLAYER:SCR_MENU_ACTION_COMPUTER_LINK);return SCR_OK;
    case SCR_MENU_DIVISION:g[0x5047c]=(uint8_t)(n^3u);return scr_menu_show(m,SCR_MENU_TRACK);
    case SCR_MENU_TRACK:
        if(n>=2u)return scr_menu_show(m,SCR_MENU_MAIN);
        g[0xe322]=(uint8_t)n;g[0x5047d]=1;
        TRY(scr_menu_set_track(g,m->size,(unsigned)g[0x5047c]*2u+n));
        action(m,a,SCR_MENU_ACTION_PRACTICE);return SCR_OK;
    case SCR_MENU_STORAGE:
        if(n==3u)return scr_menu_show(m,SCR_MENU_MAIN);
        action(m,a,n==0u?SCR_MENU_ACTION_LOAD:n==1u?SCR_MENU_ACTION_SAVE:SCR_MENU_ACTION_REPLAY);return SCR_OK;
    case SCR_MENU_RECORDS:return scr_menu_show(m,SCR_MENU_MAIN);
    default:action(m,a,SCR_MENU_ACTION_CONTINUE);return SCR_OK;
    }
}
static scr_status input_name(scr_menu *m,uint8_t raw,uint8_t ascii,scr_menu_action *a){
    uint8_t *g=m->game;unsigned offset=(11u-(g[0x50476]&7u))*16u;
    if(raw==0x44u || ascii==13u){
        if(!m->name_length){memcpy(m->name,"Player",6);m->name_length=6;}
        memcpy(g+0x105abu+offset,m->name,12);g[0x50479]=11;
        g[0x50475]=0;
        action(m,a,SCR_MENU_ACTION_SINGLE_PLAYER);return SCR_OK;
    }
    if(raw==0x41u || ascii==8u){if(m->name_length)m->name[--m->name_length]=' ';return redraw(m);}
    if(!ascii && raw<128u)ascii=g[0xd198u+raw];
    if((ascii==' ' && m->name_length) || (ascii>=0x2eu&&ascii<0x3bu) ||
       (ascii>='A'&&ascii<='Z') || (ascii>='a'&&ascii<='z')){
        if(m->name_length<12u){m->name[m->name_length++]=ascii;return redraw(m);}
    }
    return SCR_OK;
}
scr_status scr_menu_rawkey(scr_menu *m,uint8_t raw,uint8_t ascii,scr_menu_action *a){
    uint8_t key=(uint8_t)(raw&0x7fu);unsigned i,last;
    if(!m || !a)return SCR_BAD_ARGUMENT;
    memset(a,0,sizeof(*a));
    if(raw&0x80u){m->held[key]=0;return SCR_OK;}
    if(m->held[key])return SCR_OK;
    m->held[key]=1;
    if(m->page==SCR_MENU_PREVIEW){
        if(key==0x45u){action(m,a,SCR_MENU_ACTION_CANCEL);return SCR_OK;}
        if(key==0x4fu || key==0x4eu){TRY(scr_preview_rotate(m->preview,key==0x4fu?1:-1));return redraw(m);}
        if(key==0x40u || key==0x44u || key==0x43u)action(m,a,SCR_MENU_ACTION_CONTINUE);
        return SCR_OK;
    }
    if(key==0x45u){
        if(m->page>=SCR_MENU_MATCHUP){action(m,a,SCR_MENU_ACTION_CONTINUE);return SCR_OK;}
        if(m->page==SCR_MENU_MAIN || m->page==SCR_MENU_GAME_MODE){action(m,a,SCR_MENU_ACTION_EXIT);return SCR_OK;}
        return scr_menu_show(m,m->page==SCR_MENU_TRACK?SCR_MENU_DIVISION:SCR_MENU_MAIN);
    }
    if(m->page==SCR_MENU_NAME)return input_name(m,key,ascii,a);
    if(m->page>=SCR_MENU_MATCHUP || m->page==SCR_MENU_RECORDS){
        if(key==0x40u || key==0x44u || key==0x43u)return confirm(m,a);
        return SCR_OK;
    }
    if(key==0x4cu || key==0x4du){TRY(scr_menu_move(m->game,m->size,key==0x4cu?1u:2u));return redraw(m);}
    last=(unsigned)m->game[0xd48d]+1u;
    for(i=last+1u;i>0u;--i)if(key==m->game[0x49a6du+i-1u]){m->game[0xd4d6]=(uint8_t)(i-1u);return redraw(m);}
    if(key==0x40u || key==0x44u || key==0x43u)return confirm(m,a);
    return SCR_OK;
}
#undef TRY
