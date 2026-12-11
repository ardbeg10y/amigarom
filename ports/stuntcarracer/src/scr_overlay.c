/* Original CPU bitmap conversion/blits: Vesuri/stuntcarracer tag1.1.
 * No guest pointer is narrowed/cast into a host pointer. The native cache is
 * independent of original graphicsPointerTable addresses and ChipBSS layout.
 */
#include "scr_overlay.h"
#include "scr_render.h"
#include <stdlib.h>
#include <string.h>

#define READY UINT32_C(0x5343524f)
enum {PARAMETERS=0x5ba6c,SHEET=0x5beb6,CURRENT_X_BASE=0x5ba66,
      CURRENT_X=0x5ba68,CURRENT_Y=0x5ba6a};
static uint16_t be16(const uint8_t *p){return(uint16_t)(((unsigned)p[0]<<8)|p[1]);}
static void put16(uint8_t*p,uint16_t v){p[0]=(uint8_t)(v>>8);p[1]=(uint8_t)v;}
static int32_t signed16(uint16_t v){return v<32768u?v:(int32_t)v-65536;}
static int32_t word_floor(uint16_t v){int32_t n=signed16(v);return n>=0?n/16:-((-n+15)/16);}

static scr_status load_sprite(scr_overlay *overlay,const uint8_t *game,unsigned object) {
    const uint8_t *parameters=game+PARAMETERS+object*16u;
    unsigned sx=be16(parameters)&255u,sy=be16(parameters+2)&255u,row;
    uint16_t last=be16(parameters+6),x,start,stop,control;
    uint8_t *output=overlay->sprites+(object-37u)*72u;
    if(sx>=20u||sy>184u||be16(parameters+4)!=0||last!=15u)return SCR_BAD_VERSION;
    x=(uint16_t)(((unsigned)be16(parameters+8)<<4)+0x80u);
    start=(uint16_t)((unsigned)be16(parameters+10)+be16(game+0x5b7c4));
    stop=(uint16_t)((unsigned)start+last);
    put16(output,(uint16_t)(((unsigned)(start&255u)<<8)|((x>>1)&255u)));
    control=(uint16_t)(((unsigned)(stop&255u)<<8)|((start&0x100u) ? 4u:0u)|
                       ((stop&0x100u) ? 2u:0u)|(x&1u));
    put16(output+2,control);
    for(row=0;row<16;++row) {
        const uint8_t *source=game+SHEET+(sy+row)*160u+sx*8u;
        put16(output+4u+row*4u,(uint16_t)~be16(source));
        put16(output+6u+row*4u,be16(source+4));
    }
    /* Last four bytes stay zero, matching the source terminating control pair. */
    return SCR_OK;
}

static scr_status load_bitmap(scr_overlay *overlay,const uint8_t *game,unsigned object,
                                const uint8_t *background) {
    const uint8_t *parameters=game+PARAMETERS+object*16u;
    unsigned source_x=be16(parameters)&255u,source_y=be16(parameters+2)&255u;
    unsigned width=(unsigned)be16(parameters+4)+1u,height=(unsigned)be16(parameters+6)+1u;
    uint32_t bytes;
    unsigned row,column,plane;
    if(width>20u||height>200u||source_x>20u-width||source_y>200u-height)return SCR_BAD_VERSION;
    bytes=width*height*10u;
    if(bytes>SCR_OVERLAY_CACHE_BYTES-overlay->used)return SCR_BAD_VERSION;
    overlay->object[object].offset=overlay->used;
    overlay->object[object].bytes=bytes;
    overlay->object[object].bitmap=1;
    for(row=0;row<height;++row)for(column=0;column<width;++column) {
        uint16_t words[4],mask;
        uint8_t *output=overlay->cache+overlay->used;
        for(plane=0;plane<4;++plane) {
            if(background)words[plane]=be16(background+plane*SCR_PLANE_SIZE+
                                          (source_y+row)*40u+(source_x+column)*2u);
            else words[plane]=be16(game+SHEET+(source_y+row)*160u+
                                   (source_x+column)*8u+plane*2u);
        }
        /* Source loadBitmapData marks exactly color1 as transparent. */
        mask=(uint16_t)(words[0]&(uint16_t)~(words[1]|words[2]|words[3]));
        put16(output,mask);
        for(plane=0;plane<4;++plane)put16(output+2u+plane*2u,(uint16_t)(words[plane]&(uint16_t)~mask));
        overlay->used+=10u;
    }
    return SCR_OK;
}

scr_status scr_overlay_init(scr_overlay *overlay,const uint8_t *game,size_t size) {
    uint8_t *background;
    unsigned object;
    size_t consumed;
    scr_status status;
    if(!overlay||!game)return SCR_BAD_ARGUMENT;
    if(size<SCR_DATA_SIZE)return SCR_BAD_SIZE;
    memset(overlay,0,sizeof(*overlay));
    for(object=0;object<SCR_OVERLAY_OBJECTS;++object) {
        if(object>=10u&&object<15u)continue;
        if(object>=37u&&object<49u) {
            status=load_sprite(overlay,game,object);
            if(status!=SCR_OK)return status;
            continue;
        }
        status=load_bitmap(overlay,game,object,NULL);
        if(status!=SCR_OK)return status;
    }
    background=malloc(SCR_PLANAR_SIZE);
    if(!background)return SCR_BAD_SIZE;
    status=scr_decode_image(game+0x11aa4u,0x15532u-0x11aa4u,background,SCR_PLANAR_SIZE,&consumed);
    if(status==SCR_OK)for(object=10;object<15;++object) {
        status=load_bitmap(overlay,game,object,background);
        if(status!=SCR_OK)break;
    }
    free(background);
    if(status!=SCR_OK)return status;
    overlay->ready=READY;
    return SCR_OK;
}

static scr_status validate(const scr_overlay *overlay,const uint8_t *game,size_t size,
                            const uint8_t *planar,size_t capacity,unsigned object,
                            unsigned *width,unsigned *height) {
    const uint8_t *parameters;
    uint64_t bytes;
    if(!overlay||!game||!planar||overlay->ready!=READY||object>=SCR_OVERLAY_OBJECTS)return SCR_BAD_ARGUMENT;
    if(size<SCR_DATA_SIZE||capacity<SCR_PLANAR_SIZE)return SCR_BAD_SIZE;
    if(!overlay->object[object].bitmap)return SCR_BAD_ARGUMENT;
    parameters=game+PARAMETERS+object*16u;
    *width=(unsigned)be16(parameters+4)+1u;*height=(unsigned)be16(parameters+6)+1u;
    bytes=(uint64_t)*width**height*10u;
    if(*width>20u||*height>200u||bytes>overlay->object[object].bytes)return SCR_BAD_ARGUMENT;
    if(overlay->object[object].offset>SCR_OVERLAY_CACHE_BYTES||
       overlay->object[object].bytes>SCR_OVERLAY_CACHE_BYTES-overlay->object[object].offset)return SCR_BAD_ARGUMENT;
    return SCR_OK;
}

scr_status scr_overlay_draw_masked(const scr_overlay *overlay,uint8_t *game,size_t size,
                                    uint8_t *planar,size_t capacity,unsigned object,
                                    uint16_t x_word,uint16_t y) {
    unsigned width,height;
    scr_status status=validate(overlay,game,size,planar,capacity,object,&width,&height);
    if(status!=SCR_OK)return status;
    /* Source AND.L #0xff applies to the word-unit X and pixel-unit Y. */
    x_word&=255u;y&=255u;
    return scr_render_masked_object(planar,capacity,x_word,y,width,height,
                                    overlay->cache+overlay->object[object].offset,
                                    overlay->object[object].bytes);
}

static void shifted_word(uint8_t *planar,unsigned word,unsigned y,uint16_t mask,
                           const uint16_t words[4],unsigned shift,int right) {
    unsigned plane;
    for(plane=0;plane<4;++plane) {
        size_t offset=plane*SCR_PLANE_SIZE+y*40u+word*2u;
        uint16_t bits;
        if(right)bits=(uint16_t)(shift ? (unsigned)words[plane]<<(16u-shift):0u);
        else bits=(uint16_t)(words[plane]>>shift);
        put16(planar+offset,(uint16_t)((be16(planar+offset)&mask)|bits));
    }
}

scr_status scr_overlay_draw_position(const scr_overlay *overlay,uint8_t *game,size_t size,
                                      uint8_t *planar,size_t capacity,unsigned object,
                                      uint16_t x,uint16_t y) {
    unsigned width,height,row,column,shift=x&15u;
    int32_t first_word=word_floor(x);
    uint16_t initial_x=(uint16_t)(first_word-2),current_y=(uint16_t)((unsigned)y-16u);
    const uint8_t *source;
    scr_status status=validate(overlay,game,size,planar,capacity,object,&width,&height);
    if(status!=SCR_OK)return status;
    source=overlay->cache+overlay->object[object].offset;
    put16(game+CURRENT_X_BASE,initial_x);put16(game+CURRENT_X,initial_x);put16(game+CURRENT_Y,current_y);
    for(row=0;row<height;++row) {
        if(current_y<128u)for(column=0;column<width;++column) {
            uint16_t words[4],left,right;
            uint32_t mask;
            int32_t world_word=first_word+(int32_t)column;
            unsigned plane;
            mask=((uint32_t)be16(source)<<16)|0xffffu;
            if(shift)mask=(mask>>shift)|(mask<<(32u-shift));
            left=(uint16_t)(mask>>16);right=(uint16_t)mask;
            for(plane=0;plane<4;++plane)words[plane]=be16(source+2u+plane*2u);
            source+=10;
            if(world_word>=2&&world_word<18)shifted_word(planar,(unsigned)world_word,
                                                       current_y+16u,left,words,shift,0);
            if(world_word+1>=2&&world_word+1<18)shifted_word(planar,(unsigned)(world_word+1),
                                                           current_y+16u,right,words,shift,1);
        }
        /* Rows clipped above the viewport do not advance A1 in the source. */
        current_y=(uint16_t)(current_y+1u);
        put16(game+CURRENT_X,initial_x);put16(game+CURRENT_Y,current_y);
    }
    return SCR_OK;
}

scr_status scr_overlay_draw_event(const scr_overlay *overlay,uint8_t *game,size_t size,
                                   uint8_t *planar,size_t capacity,const scr_contact_event *command) {
    if(!command)return SCR_BAD_ARGUMENT;
    if(command->kind==SCR_CONTACT_EVENT_MASKED_OBJECT)
        return scr_overlay_draw_masked(overlay,game,size,planar,capacity,command->value,command->x,command->y);
    if(command->kind==SCR_CONTACT_EVENT_GRAPHIC)
        return scr_overlay_draw_position(overlay,game,size,planar,capacity,command->value,command->x,command->y);
    if(command->kind==SCR_CONTACT_EVENT_SPARK) {
        unsigned next;
        if(!game||size<SCR_DATA_SIZE||!planar||capacity<SCR_PLANAR_SIZE)return SCR_BAD_SIZE;
        if(command->x>=254u||command->y<1u||command->y>=128u)return SCR_BAD_ARGUMENT;
        next=((unsigned)command->x&~15u)|(((unsigned)command->x+1u)&15u);
        (void)scr_render_pixel(planar,capacity,command->x+32u,command->y+16u,3);
        (void)scr_render_pixel(planar,capacity,next+32u,command->y+16u,3);
        (void)scr_render_pixel(planar,capacity,command->x+32u,command->y+15u,3);
        (void)scr_render_pixel(planar,capacity,next+32u,command->y+15u,15);
        return SCR_OK;
    }
    return SCR_BAD_ARGUMENT;
}

static scr_status current_masked(const scr_overlay *overlay,uint8_t *game,size_t size,
                                   uint8_t *planar,size_t capacity,unsigned object) {
    if(object>=SCR_OVERLAY_OBJECTS)return SCR_BAD_ARGUMENT;
    return scr_overlay_draw_masked(overlay,game,size,planar,capacity,object,
                                   be16(game+PARAMETERS+object*16u+8u),
                                   be16(game+PARAMETERS+object*16u+10u));
}

scr_status scr_overlay_draw_gameplay_cockpit(const scr_overlay *overlay,uint8_t *game,size_t size,
                                              uint8_t *planar,size_t capacity) {
    unsigned objects[9],count=7,i;
    uint8_t frame;
    if(!game||size<SCR_DATA_SIZE)return SCR_BAD_SIZE;
    if(game[0xd4db]>2u)return SCR_BAD_ARGUMENT; /* wheelRotationFrame */
    objects[0]=0x0d;objects[1]=0x0e;objects[2]=game[0xd4db];
    objects[3]=5u-game[0xd4db];objects[4]=10;objects[5]=11;objects[6]=12;
    if(game[0xd462]) { /* boostActiveFlag */
        frame=(uint8_t)(game[0xd469]+1u); /* flameAnimationFrame */
        if(frame<0x80u&&frame>=3u)frame=0;
        game[0xd469]=frame;
        objects[7]=frame==2u ? 49u:(unsigned)frame+6u;
        objects[8]=frame==2u ? 50u:(unsigned)frame+8u;
        count=9;
    }
    for(i=0;i<count;++i) {
        scr_status status=current_masked(overlay,game,size,planar,capacity,objects[i]);
        if(status!=SCR_OK)return status;
    }
    return SCR_OK;
}

scr_status scr_overlay_update_wheels(uint8_t *game,size_t size,uint8_t indices[2]) {
    unsigned sum;
    uint8_t frame;
    if(!game||!indices)return SCR_BAD_ARGUMENT;
    if(size<SCR_DATA_SIZE)return SCR_BAD_SIZE;
    frame=game[0xd4db];
    if(frame>2u)return SCR_BAD_ARGUMENT;
    sum=(unsigned)game[0xd560]+game[0xd4e3];
    game[0xd4e3]=(uint8_t)sum;
    if(sum>255u) {
        if(be16(game+0xd630)&0x8000u)frame=frame ? (uint8_t)(frame-1u):2u;
        else frame=frame<2u ? (uint8_t)(frame+1u):0u;
        game[0xd4db]=frame;
    }
    indices[0]=(uint8_t)(37u+frame+(signed16(be16(game+PARAMETERS+10))<126 ? 6u:0u));
    indices[1]=(uint8_t)(42u-frame+(signed16(be16(game+PARAMETERS+3u*16u+10))<126 ? 6u:0u));
    return SCR_OK;
}

scr_status scr_overlay_draw_wheel_sprites_rgb(const scr_overlay *overlay,const uint8_t *game,size_t size,
                                               uint8_t *rgb,size_t capacity,const uint8_t indices[2]) {
    unsigned pass;
    if(!overlay||overlay->ready!=READY||!game||!rgb||!indices)return SCR_BAD_ARGUMENT;
    if(size<SCR_DATA_SIZE||capacity<SCR_RGB_SIZE)return SCR_BAD_SIZE;
    if(indices[0]<37u||indices[0]>=49u||indices[1]<37u||indices[1]>=49u)return SCR_BAD_ARGUMENT;
    /* Lower numbered hardware sprite has priority: draw sprite1 first. */
    for(pass=0;pass<2;++pass) {
        unsigned object=indices[1u-pass],row,pixel;
        const uint8_t *parameters=game+PARAMETERS+object*16u;
        const uint8_t *sprite=overlay->sprites+(object-37u)*72u;
        uint16_t x=be16(parameters+8),y=be16(parameters+10);
        /* VSTOP is the line after the final displayed line. The original
         * loader writes start+15 while storing sixteen source data pairs.
         */
        for(row=0;row<15;++row)for(pixel=0;pixel<16;++pixel) {
            unsigned first=((unsigned)be16(sprite+4u+row*4u)>>(15u-pixel))&1u;
            unsigned second=((unsigned)be16(sprite+6u+row*4u)>>(15u-pixel))&1u;
            unsigned color=first|(second<<1),screen_x=(unsigned)x*16u+pixel,screen_y=(unsigned)y+row;
            uint16_t palette;
            size_t output;
            if(!color||screen_x>=SCR_WIDTH||screen_y>=SCR_HEIGHT)continue;
            palette=be16(game+0x5b7b4u+color*2u);
            output=((size_t)screen_y*SCR_WIDTH+screen_x)*3u;
            rgb[output]=(uint8_t)(((palette>>8)&15u)*17u);
            rgb[output+1]=(uint8_t)(((palette>>4)&15u)*17u);
            rgb[output+2]=(uint8_t)((palette&15u)*17u);
        }
    }
    return SCR_OK;
}
