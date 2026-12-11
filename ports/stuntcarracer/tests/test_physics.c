#include "scr_physics.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(x) do {if(!(x)){fprintf(stderr,"FAIL %d: %s\n",__LINE__,#x);exit(1);}}while(0)
static uint16_t read16(const uint8_t *g,unsigned p) {return (uint16_t)(((unsigned)g[p]<<8)|g[p+1]);}
static void write16(uint8_t *g,unsigned p,uint16_t v) {g[p]=(uint8_t)(v>>8);g[p+1]=(uint8_t)v;}
static void write32(uint8_t *g,unsigned p,uint32_t v) {write16(g,p,(uint16_t)(v>>16));write16(g,p+2,(uint16_t)v);}
static int64_t signed_word(uint16_t v) {return v<32768u?v:(int64_t)v-65536;}
static int64_t floor256(int64_t v) {return v>=0?v/256:-((-v+255)/256);}

static void integration(uint8_t *g) {
    scr_physics physics;
    uint32_t random=129u;
    unsigned ntsc,i,axis;
    for(ntsc=0;ntsc<2;++ntsc) {
        CHECK(scr_physics_init(&physics,g,SCR_DATA_SIZE,(int)ntsc)==SCR_OK);
        for(i=0;i<10000;++i) {
            uint16_t acceleration[3],speed[3];
            for(axis=0;axis<3;++axis) {
                random=random*1664525u+1013904223u;acceleration[axis]=(uint16_t)(random>>8);
                random=random*1664525u+1013904223u;speed[axis]=(uint16_t)(random>>8);
                write16(g,0xd5f6+axis*2,acceleration[axis]);write16(g,0xd5ea+axis*2,speed[axis]);
            }
            CHECK(scr_physics_run(&physics,SCR_PHYSICS_VELOCITY)==SCR_OK);
            for(axis=0;axis<3;++axis) {
                int64_t delta=floor256(signed_word(acceleration[axis])*physics.timestep);
                uint16_t expected=(uint16_t)((uint64_t)((int64_t)speed[axis]+delta)&65535u);
                CHECK(read16(g,0xd5ea+axis*2)==expected);
            }
        }
    }
}
static void world_and_damping(uint8_t *g) {
    scr_physics physics;
    CHECK(scr_physics_init(&physics,g,SCR_DATA_SIZE,0)==SCR_OK);
    memset(g,0,SCR_DATA_SIZE);
    write16(g,0x533d4,0x1000);write16(g,0x533d6,0x2000);
    write16(g,0x533d8,0xf000);write16(g,0x533da,0xe000);
    write32(g,0xd5dc,0x04001234u);write16(g,0xd5e4,0x1800);write16(g,0xd5f0,0x100);
    CHECK(scr_physics_run(&physics,SCR_PHYSICS_WORLD_POSITION)==SCR_OK);
    CHECK(read16(g,0xd5dc)==1000 && read16(g,0xd5de)==0x1234);
    CHECK(read16(g,0xd5e4)==0x1000 && read16(g,0xd5f0)==0);
    CHECK(read16(g,0xd542)==0xf000 && (g[0xd4ab]&0x80));
    write16(g,0xd5f0,0xfff1);write16(g,0xd5f4,0x1000);
    write16(g,0xd626,3);write16(g,0xd628,4);
    CHECK(scr_physics_run(&physics,SCR_PHYSICS_DAMPING)==SCR_OK);
    CHECK(read16(g,0xd5fc)==4 && read16(g,0xd600)==0xff04);
    g[0xd47e]=0x80;write16(g,0xd636,0xfff9);
    CHECK(scr_physics_run(&physics,SCR_PHYSICS_DAMPING)==SCR_OK);
    CHECK(read16(g,0xd5fc)==9 && read16(g,0xd600)==0xf804);
}
static void trig(uint8_t *g) {
    scr_physics physics;
    uint16_t result;
    unsigned i;
    for(i=0;i<258;++i)write16(g,0xe342+i*2,(uint16_t)(i<=256?(256u-i)*255u:0u));
    CHECK(scr_physics_init(&physics,g,SCR_DATA_SIZE,0)==SCR_OK);
    CHECK(scr_physics_trig(&physics,0,0,&result)==SCR_OK && result==0);
    CHECK(scr_physics_trig(&physics,0x4000,0,&result)==SCR_OK && result==32640);
    CHECK(scr_physics_trig(&physics,0xc000,0,&result)==SCR_OK && result==(uint16_t)(65536u-32640u));
    CHECK(scr_physics_trig(&physics,0,1,&result)==SCR_OK && result==32640);
    CHECK(scr_physics_trig(&physics,0x8000,1,&result)==SCR_OK && result==(uint16_t)(65536u-32640u));
}
int main(void) {
    uint8_t *g=calloc(SCR_DATA_SIZE,1);
    scr_physics physics;
    CHECK(g);
    CHECK(scr_physics_init(NULL,g,SCR_DATA_SIZE,0)==SCR_BAD_ARGUMENT);
    CHECK(scr_physics_init(&physics,g,SCR_DATA_SIZE-1,0)==SCR_BAD_SIZE);
    integration(g);world_and_damping(g);trig(g);
    {
        uint16_t result;
        CHECK(scr_physics_init(&physics,g,SCR_DATA_SIZE,0)==SCR_OK);
        write32(g,0x53ea2,UINT32_C(0x01020304));g[0x53ea6]=5;
        CHECK(scr_physics_random(&physics,&result)==SCR_OK && result==0xb1);
        CHECK(read16(g,0x53ea2)==0x0203 && read16(g,0x53ea4)==0x0405 && g[0x53ea6]==0xb1);
    }
    CHECK(scr_physics_run(&physics,(scr_physics_operation)999)==SCR_BAD_ARGUMENT);
    free(g);
    puts("Physics wrap/floor integration, high-word clamp, damping and trig checks passed");
    return 0;
}
