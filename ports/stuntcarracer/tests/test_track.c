#include "scr_track.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(test) do { if (!(test)) { \
    fprintf(stderr,"FAIL line %d: %s\n",__LINE__,#test);exit(1); \
} } while(0)

static void little(uint8_t *data,size_t offset,uint16_t value) {
    data[offset]=(uint8_t)value;data[offset+1]=(uint8_t)(value>>8);
}
static uint16_t word(const uint8_t *data,size_t offset) {
    return (uint16_t)(((unsigned)data[offset]<<8)|data[offset+1]);
}
static uint16_t encoded(unsigned offset) { return (uint16_t)(0xb100u+offset-0x10882u); }

int main(void) {
    uint8_t *data=calloc(SCR_DATA_SIZE,1),out8;
    uint16_t out16;
    scr_track_context track;
    scr_track_segment segment;
    static const uint8_t stream[]={2,0,0,0,0,0, 0,0x10,0,1,0x1f,0,1, 7,9,0x11,0x22,0,0};
    CHECK(data);
    CHECK(scr_track_init(NULL,data,SCR_DATA_SIZE)==SCR_BAD_ARGUMENT);
    CHECK(scr_track_init(&track,data,SCR_DATA_SIZE-1)==SCR_BAD_SIZE);
    CHECK(scr_track_init(&track,data,SCR_DATA_SIZE)==SCR_OK);
    little(data,0x109a2,encoded(0x12000));
    little(data,0x10882,encoded(0x12100));
    little(data,0x108a2,encoded(0x12200));little(data,0x108a4,encoded(0x12300));
    data[0x12100]=6;data[0x12101]=0x40;data[0x12106]=6;
    data[0x12107]=2;data[0x12108]=0x12;data[0x12109]=0x34;data[0x1210c]=0x56;
    data[0x12200]=1;data[0x12201]=2;data[0x12202]=3;
    data[0x12300]=4;data[0x12301]=5;data[0x12302]=6;
    memcpy(data+0x12000,stream,sizeof(stream));
    data[0x50476]=1;data[0xe335]=1; /* Original multiplayer subsequent-race gate. */
    CHECK(scr_track_expand(&track,8)==SCR_BAD_TRACK);
    CHECK(scr_track_expand(&track,0)==SCR_OK);
    CHECK(data[0xe31a]==2 && data[0xde88]==0x10 && data[0xde89]==0x20);
    CHECK(data[0xddc0]==0 && data[0xddc1]==0 && data[0xde24]==1 && data[0xde25]==1);
    CHECK(word(data,0xe0e0)==0 && word(data,0xe0e2)==64 && word(data,0xe31e)==128);
    CHECK(word(data,0xdf50)==0xff00 && word(data,0xdf52)==0x100);
    CHECK(word(data,0xe018)==0xfc00 && word(data,0xe01a)==0xfe00);
    CHECK(data[0xe32a]==7 && data[0xe32b]==9 && data[0xe332]==1);
    CHECK(scr_track_build_grid(&track)==SCR_OK);
    CHECK(data[0xdb90]==0 && data[0xdba0]==1 && data[0xdb80]==0xff);
    {
        uint8_t coordinate=0,found=0;int outside=0;
        data[0xd404]=0;data[0xd406]=1;data[0xd4d5]=0;data[0xd4d6]=0;
        CHECK(scr_track_lookup_grid(&track,&coordinate,&found,&outside)==SCR_OK);
        CHECK(!outside && coordinate==0x10 && found==0);
        CHECK(scr_track_adjust_grid(&track,0,0,0,&coordinate,&found)==SCR_OK && found==0xff && coordinate==0);
        CHECK(scr_track_adjust_grid(&track,0x10,1,0,&coordinate,&found)==SCR_OK && coordinate==0 && found==0xff);
        data[0xd410]=0;data[0xd411]=0;
        CHECK(scr_track_position(&track)==SCR_OK);
        CHECK(word(data,0xd40a)==0 && word(data,0xd40e)==0x40 && data[0xd460]==4);
    }
    CHECK(scr_track_get_segment(&track,0,&segment)==SCR_OK);
    CHECK(segment.grid_coordinate==0x10 && segment.world_position==0);
    CHECK(segment.height_primary==0xff00 && segment.height_alternate==0xfc00);
    CHECK(segment.geometry_definition==0x12100 && segment.primary_curve==0x12200 && segment.alternate_curve==0x12300);
    CHECK(segment.point_limit==6 && segment.steering_flags==0x40);
    data[0xd485]=1;
    CHECK(scr_track_load_segment(&track,0)==SCR_OK && data[0xd485]==1);
    CHECK(data[0xd44d]==0x40 && data[0xd497]==6 && data[0xd498]==4 && data[0xd46a]==2);
    CHECK(data[0xd544]==0x80 && data[0xd47b]==0x12 && data[0xd4d9]==0x34 && data[0xd4d4]==0x56);
    CHECK(scr_track_get_point(&track,0,&out16)==SCR_OK && out16==0);
    CHECK(scr_track_get_point(&track,1,&out16)==SCR_OK && out16==0);
    CHECK(scr_track_get_point(&track,2,&out16)==SCR_OK && out16==8);
    CHECK(scr_track_get_point(&track,3,&out16)==SCR_OK && out16==8);
    CHECK(scr_track_read_interpolation(&track,2,0,&out8)==SCR_OK && out8==3);
    CHECK(scr_track_read_interpolation(&track,2,1,&out8)==SCR_OK && out8==6);
    CHECK(word(data,0xd58c)==word(data,0xd590));
    CHECK(scr_track_advance(&track,0,&out8)==SCR_OK && out8==0 && data[0xd485]==0);
    CHECK(scr_track_advance(&track,1,&out8)==SCR_OK && out8==1 && data[0xd485]==1);
    CHECK(scr_track_load_segment(&track,2)==SCR_BAD_TRACK);
    data[0xe31a]=101;
    CHECK(scr_track_load_segment(&track,0)==SCR_BAD_TRACK);
    CHECK(scr_track_get_segment(&track,0,&segment)==SCR_BAD_TRACK);
    data[0x12000]=0;
    CHECK(scr_track_expand(&track,0)==SCR_BAD_TRACK);
    track.geometry_base=SCR_DATA_SIZE+1u;
    CHECK(scr_track_load_segment(&track,0)==SCR_BAD_SIZE);
    track.data=NULL;
    CHECK(scr_track_load_segment(&track,0)==SCR_BAD_ARGUMENT);
    free(data);
    puts("Track expansion, repeated segments, configuration, curves and bounds checks passed");
    return 0;
}
