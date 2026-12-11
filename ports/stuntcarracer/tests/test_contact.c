#include "scr_contact.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(v) do{if(!(v)){fprintf(stderr,"FAIL line %d: %s\n",__LINE__,#v);exit(1);}}while(0)
static void put16(uint8_t *g,unsigned p,uint16_t v){g[p]=(uint8_t)(v>>8);g[p+1]=(uint8_t)v;}
static uint16_t get16(const uint8_t*g,unsigned p){return(uint16_t)(((unsigned)g[p]<<8)|g[p+1]);}
static void put32(uint8_t*g,unsigned p,uint32_t v){put16(g,p,(uint16_t)(v>>16));put16(g,p+2,(uint16_t)v);}
static uint32_t get32(const uint8_t*g,unsigned p){return((uint32_t)get16(g,p)<<16)|get16(g,p+2);}

static void test_helpers(void){
    uint8_t *g=calloc(SCR_DATA_SIZE,1);
    scr_physics physics={g,SCR_DATA_SIZE,6,39};
    unsigned i;
    CHECK(g);
    g[0xd47e]=1;
    put16(g,0xd630,0x0100);
    CHECK(scr_contact_run(&physics,SCR_CONTACT_WHEEL_SPEED)==SCR_OK);
    CHECK(get16(g,0xd65c)==0x0100&&get16(g,0xd560)==0x0800);
    put16(g,0xd630,0xff00);
    CHECK(scr_contact_run(&physics,SCR_CONTACT_WHEEL_SPEED)==SCR_OK);
    CHECK(get16(g,0xd65c)==0x0100&&get16(g,0xd560)==0x0800);
    put16(g,0xd630,0x7000);
    CHECK(scr_contact_run(&physics,SCR_CONTACT_WHEEL_SPEED)==SCR_OK);
    CHECK(get16(g,0xd560)==0xff00);
    put16(g,0xd630,0x8000);
    CHECK(scr_contact_run(&physics,SCR_CONTACT_WHEEL_SPEED)==SCR_OK);
    CHECK(get16(g,0xd65c)==0x8000&&get16(g,0xd560)==0);
    g[0xd47e]=0;put16(g,0xd560,0xffff);
    CHECK(scr_contact_run(&physics,SCR_CONTACT_WHEEL_SPEED)==SCR_OK);
    CHECK(get16(g,0xd560)==0xf800);
    for(i=0;i<4;++i)put16(g,0xd502+i*2u,100);
    for(i=0;i<256;++i){
        g[0xd54d]=(uint8_t)i;g[0xd541]=(uint8_t)(255u-i);
        CHECK(scr_contact_run(&physics,SCR_CONTACT_BILINEAR)==SCR_OK);
        CHECK(get32(g,0xd418)==25600);
    }
    put16(g,0xd502,128);put16(g,0xd504,128);put16(g,0xd506,0);put16(g,0xd508,0);
    g[0xd54d]=0;g[0xd541]=1;
    CHECK(scr_contact_run(&physics,SCR_CONTACT_BILINEAR)==SCR_OK);
    CHECK(get32(g,0xd418)==0x7f80);
    g[0xd4dd]=0xb0;g[0xd4da]=0x80;
    CHECK(scr_contact_run(&physics,SCR_CONTACT_SUSPENSION_GRAPHICS)==SCR_OK);
    CHECK(g[0xd4da]==0&&g[0x5b841]==0x80);
    CHECK(get16(g,0x5ba6c+0x30+10)==135);
    CHECK(get16(g,0x5ba6c+10)==125);
    CHECK(get16(g,0x5ba6c+0x2b0+10)==125);
    put16(g,0xd522,0x0190);put32(g,0xd418,0x2000);g[0xd532]=0;
    CHECK(scr_contact_run(&physics,SCR_CONTACT_LATERAL_BOUNCE)==SCR_OK);
    CHECK(get32(g,0xd418)==0x1e00&&g[0xd4da]==0x40);
    put16(g,0xd522,0x01c0);put32(g,0xd418,0x2000);g[0xd49a]=0x35;
    CHECK(scr_contact_run(&physics,SCR_CONTACT_LATERAL_BOUNCE)==SCR_OK);
    CHECK(get32(g,0xd418)==0x1000&&g[0xd49a]==0x9a);
    put32(g,0xd5d8,0x00400000);put32(g,0xd5e0,0x00800000);
    put32(g,0xd5dc,0x00100000);put16(g,0xd5e6,0x2000);put16(g,0xd5e4,0);
    put16(g,0xd638,0);
    CHECK(scr_contact_run(&physics,SCR_CONTACT_CAMERA_TRANSFORM)==SCR_OK);
    CHECK(get32(g,0xd5d8)==0x00400001&&get32(g,0xd5e0)==0x00800001);
    CHECK(get32(g,0xd5cc)==0x077fffff&&get32(g,0xd5d4)==0x00400001);
    CHECK(get16(g,0xd530)==0x4000&&get16(g,0xd4fa)==0x278);
    put16(g,0xd55c,500);g[0xd532]=0;g[0xd49c]=0;
    CHECK(scr_contact_run(&physics,SCR_CONTACT_ROAD_BOUNDARIES)==SCR_OK);
    CHECK(get16(g,0xd55a)==308&&g[0xd4d1]==2&&g[0xd49c]==0x80&&g[0xd441]==96);
    for(i=0;i<64;i+=2)CHECK(get16(g,0xdcc0+i)==0xd4);
    put16(g,0xd55c,192);g[0xd475]=0xff;
    CHECK(scr_contact_run(&physics,SCR_CONTACT_ROAD_BOUNDARIES)==SCR_OK);
    CHECK(g[0xd4d1]==0&&g[0xd49c]==0&&g[0xd475]==0);
    g[0xd49c]=0xc0;g[0xd475]=0xff;
    CHECK(scr_contact_run(&physics,SCR_CONTACT_ROAD_BOUNDARIES)==SCR_OK);
    CHECK(g[0xd49c]==0xc0&&g[0xd475]==0xff);
    put16(g,0xdb34,0x4000);put16(g,0xdb36,0x4000);g[0xd4e1]=0;
    CHECK(scr_contact_run(&physics,SCR_CONTACT_CAMERA_LATERAL_OFFSET)==SCR_OK);
    CHECK(get32(g,0xd5d8)==0x004a0001&&get32(g,0xd5e0)==0x00760001);
    CHECK(g[0xd4bb]==0&&g[0xd41a]==0xa0);
    g[0xd4e1]=0x80;
    CHECK(scr_contact_run(&physics,SCR_CONTACT_CAMERA_LATERAL_OFFSET)==SCR_OK);
    CHECK(get32(g,0xd5d8)==0x00400001&&get32(g,0xd5e0)==0x00800001);
    CHECK(scr_contact_run(&physics,(scr_contact_operation)99)==SCR_BAD_ARGUMENT);
    physics.size=0;
    CHECK(scr_contact_run(&physics,SCR_CONTACT_WHEEL_SPEED)==SCR_BAD_SIZE);
    free(g);
}

static void test_real_tracks(const char *path){
    uint8_t *original=malloc(SCR_DATA_SIZE),*g=malloc(SCR_DATA_SIZE);
    FILE *file=fopen(path,"rb");
    unsigned index;
    CHECK(original&&g&&file);
    CHECK(fread(original,1,SCR_DATA_SIZE,file)==SCR_DATA_SIZE);
    CHECK(fclose(file)==0);
    for(index=0;index<8;++index){
        scr_track_context track;
        memcpy(g,original,SCR_DATA_SIZE);
        g[0xe333]=(uint8_t)index;
        CHECK(scr_track_init(&track,g,SCR_DATA_SIZE)==SCR_OK);
        CHECK(scr_track_expand(&track,index)==SCR_OK);
        g[0xd41c]=0;
        put16(g,0xd55c,192);put16(g,0xd410,0x0100);
        put16(g,0xd65c,0x0a00);
        put16(g,0xd602,0);put16(g,0xd604,0);put16(g,0xd606,0);
        put16(g,0xd608,0);put16(g,0xd60a,0);put16(g,0xd60c,0);
        CHECK(scr_contact_update_heights(&track)==SCR_OK);
        printf("track %u contact heights: %08x %08x %08x\n",index,
               (unsigned)get32(g,0xd5a4),(unsigned)get32(g,0xd5a8),(unsigned)get32(g,0xd5ac));
        g[0xd41c]=g[0xe31a];
        CHECK(scr_contact_update_heights(&track)==SCR_BAD_TRACK);
    }
    free(g);free(original);
}

static void test_collision_commands(void){
    uint8_t *g=calloc(SCR_DATA_SIZE,1);
    scr_physics physics={g,SCR_DATA_SIZE,6,39};
    scr_contact_events events;
    unsigned i;
    CHECK(g);
    g[0xd47e]=1;g[0xd4da]=1;g[0xd65c]=10;
    for(i=0;i<32;++i){put16(g,0xdc80+i*2u,128);put16(g,0xdcc0+i*2u,127);}
    CHECK(scr_contact_collision_run(&physics,SCR_CONTACT_COLLISION_EDGE,&events)==SCR_OK);
    CHECK(events.count==65&&events.command[0].kind==SCR_CONTACT_EVENT_SAMPLE&&events.command[0].value==1);
    CHECK(events.command[64].kind==SCR_CONTACT_EVENT_SPARK&&events.command[64].x==64&&events.command[64].y==119);
    CHECK(g[0xd4a7]==62&&get16(g,0xcfe2)==274);
    for(i=0;i<32;++i)CHECK(get16(g,0xdcc0+i*2u)==119);
    g[0xd47e]=0;g[0xd49c]=0x80;
    CHECK(scr_contact_collision_run(&physics,SCR_CONTACT_COLLISION_GROUND,&events)==SCR_OK);
    CHECK(events.count==0&&get16(g,0xd032)==0x1c2);
    for(i=0;i<32;++i)CHECK(get16(g,0xdcc0+i*2u)==0xd4);
    g[0xd47e]=1;g[0xd65c]=50;g[0x539b7]=0;
    for(i=0;i<32;++i){put16(g,0xdc80+i*2u,128);put16(g,0xdcc0+i*2u,127);put16(g,0xdd40+i*2u,0);}
    CHECK(scr_contact_collision_run(&physics,SCR_CONTACT_COLLISION_GROUND,&events)==SCR_OK);
    CHECK(events.count==33&&events.command[0].value==6&&g[0xd4d7]==16);
    CHECK(events.command[1].kind==SCR_CONTACT_EVENT_GRAPHIC&&events.command[1].value==0x1d);
    g[0xd4df]=0;g[0xd4ea]=128;g[0xd4e9]=4;
    CHECK(scr_contact_chain(&physics,&events)==SCR_OK);
    CHECK(g[0xd4ea]==124&&g[0xd4e9]==5&&events.count==18);
    CHECK(events.command[0].kind==SCR_CONTACT_EVENT_MASKED_OBJECT&&events.command[0].value==0x14);
    CHECK(events.command[0].y==84&&events.command[17].y==20);
    CHECK(get16(g,0x5bba6)==12&&get16(g,0x5bbb6)==20);
    g[0xd4ea]=0x60;
    CHECK(scr_contact_chain(&physics,&events)==SCR_OK&&events.count==0);
    CHECK(scr_contact_collision_run(&physics,(scr_contact_collision_operation)99,&events)==SCR_BAD_ARGUMENT);
    free(g);
}
int main(int argc,char**argv){
    test_helpers();test_collision_commands();
    if(argc==2)test_real_tracks(argv[1]);
    puts("Wheel contact, interpolation, graphics, camera and road checks passed");
    return 0;
}
