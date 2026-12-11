#include "scr_scene.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(test) do { if (!(test)) { fprintf(stderr,"scene line %d: %s\n",__LINE__,#test);exit(1); } } while(0)
static unsigned pixel(const uint8_t *buffer,unsigned x,unsigned y) {
    unsigned p,color=0;
    for(p=0;p<4;++p)color|=(((unsigned)buffer[p*8000u+y*40u+x/8u]>>(7u-x%8u))&1u)<<p;
    return color;
}
static void test_fill(void) {
    uint8_t *b=calloc(SCR_PLANAR_SIZE,1);size_t pixels;unsigned x,y;
    const scr_scene_point rectangle[4]={{-10,-10},{50,-10},{50,40},{-10,40}};
    const scr_scene_point triangle[3]={{0,0},{20,0},{0,20}};
    const scr_scene_point outside[3]={{-30,0},{-10,0},{-20,40}};
    const scr_scene_point whole[4]={{-100,-100},{400,-100},{400,300},{-100,300}};
    CHECK(b);
    CHECK(scr_scene_fill_polygon(b,SCR_PLANAR_SIZE,rectangle,4,9,&pixels)==SCR_OK);
    CHECK(pixels==2000);
    for(y=0;y<200;++y)for(x=0;x<320;++x)
        CHECK(pixel(b,x,y)==((x>=32 && x<82 && y>=16 && y<56)?9u:0u));
    memset(b,0,SCR_PLANAR_SIZE);
    CHECK(scr_scene_fill_polygon(b,SCR_PLANAR_SIZE,triangle,3,3,&pixels)==SCR_OK);
    CHECK(pixels==190);
    for(y=0;y<20;++y)for(x=0;x<20;++x)
        CHECK(pixel(b,x+32u,y+16u)==(x+y<19u?3u:0u));
    CHECK(scr_scene_fill_polygon(b,SCR_PLANAR_SIZE,outside,3,15,&pixels)==SCR_OK && pixels==0);
    CHECK(scr_scene_fill_polygon(b,SCR_PLANAR_SIZE,whole,4,15,&pixels)==SCR_OK && pixels==32768);
    CHECK(pixel(b,31,16)==0 && pixel(b,288,16)==0 && pixel(b,32,15)==0 && pixel(b,32,144)==0);
    memset(b,0,SCR_PLANAR_SIZE);
    CHECK(scr_scene_fill_source_polygon(b,SCR_PLANAR_SIZE,rectangle,4,9,&pixels)==SCR_OK && pixels==2000);
    memset(b,0,SCR_PLANAR_SIZE);
    CHECK(scr_scene_fill_source_polygon(b,SCR_PLANAR_SIZE,triangle,3,3,&pixels)==SCR_OK && pixels==210);
    CHECK(pixel(b,32,16)==3 && pixel(b,51,16)==3 && pixel(b,52,16)==0);
    CHECK(scr_scene_source_horizon(b,SCR_PLANAR_SIZE,0,0,0x7fff,0)==SCR_OK);
    for(y=0;y<128;++y)for(x=0;x<256;++x)CHECK(pixel(b,x+32u,y+16u)==(y<62u?7u:13u));
    CHECK(scr_scene_source_horizon(b,SCR_PLANAR_SIZE,0,0,0x7fff,0x80)==SCR_OK);
    CHECK(pixel(b,32,79)==7 && pixel(b,32,80)==13);
    {
        scr_scene_source_edge edge;
        CHECK(scr_scene_build_source_edge(-20,20,280,100,0,&edge)==SCR_OK);
        CHECK(edge.count==(size_t)(edge.top_y-edge.bottom_y));
        CHECK(edge.count<=128 && edge.start_x<=256 && edge.end_x<=256);
        CHECK(scr_scene_build_source_edge(10,-20,20,-1,0,&edge)==SCR_OK);
        CHECK(edge.count==0 && edge.top_y==0 && edge.bottom_y==0 && (edge.flags&0x82u)==0x82u);
        CHECK(scr_scene_build_source_edge(10,-4097,20,0,0,&edge)==SCR_BAD_ARGUMENT);
    }
    free(b);
}
static void real_tracks(const char *path,const char *prefix) {
    FILE *file=fopen(path,"rb");
    uint8_t *original=malloc(SCR_DATA_SIZE),*game=malloc(SCR_DATA_SIZE),*planar=malloc(SCR_PLANAR_SIZE),*rgb=malloc(SCR_RGB_SIZE);
    unsigned track_index;
    CHECK(file && original && game && planar && rgb);
    CHECK(fread(original,1,SCR_DATA_SIZE,file)==SCR_DATA_SIZE);CHECK(fgetc(file)==EOF);CHECK(fclose(file)==0);
    for(track_index=0;track_index<8;++track_index){
        scr_track_context track;scr_scene_mesh mesh={0};scr_scene_camera camera;scr_scene_stats stats;
        char name[1024];size_t i;
        memcpy(game,original,SCR_DATA_SIZE);game[0xe333]=(uint8_t)track_index;
        CHECK(scr_track_init(&track,game,SCR_DATA_SIZE)==SCR_OK);
        CHECK(scr_track_expand(&track,track_index)==SCR_OK);
        CHECK(scr_scene_build(&track,&mesh)==SCR_OK);
        CHECK(mesh.vertex_count>0 && mesh.quad_count>0);
        CHECK(scr_scene_inspection_camera(&mesh,game,SCR_DATA_SIZE,&camera)==SCR_OK);
        CHECK(scr_scene_render(&mesh,&camera,game,SCR_DATA_SIZE,planar,SCR_PLANAR_SIZE,&stats)==SCR_OK);
        CHECK(stats.quads_drawn>0 && stats.pixels_filled>0);
        CHECK(scr_planar_rgb(planar,SCR_PLANAR_SIZE,game+0x11a84u,32,rgb,SCR_RGB_SIZE)==SCR_OK);
        CHECK(snprintf(name,sizeof(name),"%s-track%u.ppm",prefix,track_index)>0);
        file=fopen(name,"wb");CHECK(file);CHECK(fprintf(file,"P6\n320 200\n255\n")>0);
        CHECK(fwrite(rgb,1,SCR_RGB_SIZE,file)==SCR_RGB_SIZE);CHECK(fclose(file)==0);
        for(i=0;i<mesh.vertex_count;++i)CHECK(mesh.vertices[i].x>=-32768 && mesh.vertices[i].x<=65536);
        printf("track %u: %zu vertices, %zu quads, %zu visible, %zu pixel writes; %s\n",track_index,mesh.vertex_count,mesh.quad_count,stats.quads_drawn,stats.pixels_filled,name);
        scr_scene_free(&mesh);
    }
    free(rgb);free(planar);free(game);free(original);
}
typedef struct { unsigned count,opponents;uint16_t last_left_offset; } trace;
static scr_status trace_draw(scr_scene_source_queue *queue,scr_scene_draw_operation operation,void *user) {
    trace *t=user;++t->count;
    if(operation==SCR_SCENE_OPPONENT)++t->opponents;
    if(operation==SCR_SCENE_TRACK_SURFACE)queue->barrier_offset=queue->current_offset;
    if(operation==SCR_SCENE_LEFT_ROAD_EDGE)t->last_left_offset=queue->queue_offset;
    return SCR_OK;
}
static void test_queue(void) {
    uint8_t records[128]={0};trace t={0};
    scr_scene_source_queue q={records,sizeof(records),96,0,0,0,32,32,0,0,0,1};
    CHECK(scr_scene_source_near(&q,trace_draw,&t)==SCR_OK);
    CHECK(t.count==15 && t.opponents==1 && q.queue_offset==0 && q.opponent_offset==0xffffu);
    memset(&t,0,sizeof(t));q.queue_offset=96;q.opponent_offset=0xffffu;q.order_mode=1;q.road_center=0xffffu;
    CHECK(scr_scene_source_near(&q,trace_draw,&t)==SCR_OK);
    CHECK(t.count==14 && t.last_left_offset==0 && q.queue_offset==0);
    records[32+30]=0x80;memset(&t,0,sizeof(t));q.queue_offset=96;
    CHECK(scr_scene_source_near(&q,trace_draw,&t)==SCR_OK && t.count==7);
    memset(&t,0,sizeof(t));q.queue_offset=96;q.far_offset=32;
    CHECK(scr_scene_source_far(&q,trace_draw,&t)==SCR_OK && t.count==6 && q.queue_offset==0);
    q.queue_offset=97;CHECK(scr_scene_source_near(&q,trace_draw,&t)==SCR_BAD_ARGUMENT);
}
int main(int argc,char **argv) {
    test_fill();test_queue();
    if(argc==3)real_tracks(argv[1],argv[2]);
    else CHECK(argc==1);
    puts("Scene polygon/bounds checks passed");return 0;
}
