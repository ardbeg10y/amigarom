#include "scr_background.h"
#include "scr_mountains.h"
#include "scr_trackdraw.h"
#include "scr_render.h"

static uint16_t r16(const uint8_t *g,size_t p) { return (uint16_t)((uint16_t)g[p]*256u+g[p+1u]); }
static uint32_t r32(const uint8_t *g,size_t p) { return (uint32_t)r16(g,p)*65536u+r16(g,p+2u); }
static void w16(uint8_t *g,size_t p,uint16_t n) { g[p]=(uint8_t)(n>>8);g[p+1u]=(uint8_t)n; }
static uint16_t asr3(uint16_t n) { return (uint16_t)((n>>3)|((n&0x8000u)?0xe000u:0u)); }
static int s16(uint16_t n) { return n<32768u?(int)n:(int)n-65536; }
static scr_status valid(scr_visibility *v,uint8_t *planar,size_t capacity) {
    if(!v || !v->data || !planar)return SCR_BAD_ARGUMENT;
    if(v->size<SCR_DATA_SIZE || capacity<SCR_PLANAR_SIZE)return SCR_BAD_SIZE;
    if(v->edge_used>SCR_VIS_EDGE_STORAGE)return SCR_BAD_SIZE;
    return SCR_OK;
}
scr_status scr_background_horizon(scr_visibility *v,uint8_t *planar,size_t capacity) {
    uint8_t *g;uint16_t height,top,bottom,boundary;const uint8_t *edge;
    size_t length,offset,rows,i;int right;unsigned y;scr_status status=valid(v,planar,capacity);
    if(status!=SCR_OK)return status;
    g=v->data;w16(g,0xd8b6,0x500);w16(g,0xd8b4,0xfb00);
    height=(uint16_t)(0u-asr3(r16(g,0xd542)));if(!(g[0xd468]&128u))height=(uint16_t)((unsigned)height-8u);
    w16(g,0xd9f4,height);w16(g,0xd9f6,height);
    status=scr_visibility_rotate(v,4,0);if(status!=SCR_OK)return status;
    status=scr_visibility_rotate(v,6,0);if(status!=SCR_OK)return status;
    w16(g,0x59a48,0);g[0xd477]=128;
    status=scr_visibility_line(v,4,6);g[0xd477]=0;if(status!=SCR_OK)return status;
    if(!(r32(v->queue,0)&0xffffffu))return SCR_OK;
    status=scr_visibility_edge(v,r32(v->queue,0),&edge,&length);if(status!=SCR_OK)return status;
    (void)length;top=r16(edge,0);offset=v->edge_used;
    if(offset>SCR_VIS_EDGE_STORAGE || SCR_VIS_EDGE_STORAGE-offset<2u)return SCR_BAD_SIZE;
    w16(v->edges,offset,top);w16(g,0xd558,top);
    if(top>=129u)return SCR_OK;
    bottom=r16(edge,2);w16(g,0xd556,bottom);if(bottom>=129u)return SCR_OK;
    rows=(size_t)(top-bottom);
    if(SCR_VIS_EDGE_STORAGE-offset<12u+rows*2u)return SCR_BAD_SIZE;
    w16(v->edges,offset+2u,bottom);
    right=s16((uint16_t)((unsigned)r16(g,0xd9f6)-r16(g,0xd9f4)))>=0;boundary=right?256u:0u;
    w16(v->edges,offset+4u,boundary);w16(v->edges,offset+6u,boundary);
    /* Source DBRA emits delta+1 samples. This temporary constant edge starts
     * at lineDrawingBufferPointer, but never advances that allocation pointer. */
    for(i=0;i<=rows;++i)w16(v->edges,offset+8u+i*2u,boundary);
    w16(v->edges,offset+10u+rows*2u,0x8000u);
    for(y=0;y<128u;++y)(void)scr_render_span(planar,capacity,32,288,y+16u,y>=bottom?13u:7u);
    g[0x57d75]=0x72;g[0x581a0]=0;
    if(top==0u)return SCR_OK;
    for(i=0;i<rows;++i) {
        unsigned x=r16(edge,8u+i*2u);unsigned left=right?x:0u,right_x=right?256u:x;
        if(right_x<left && (g[0xd438]&128u))return SCR_OK;
        if(left<right_x)(void)scr_render_span(planar,capacity,left+32u,right_x+32u,(unsigned)top-1u-(unsigned)i+16u,7);
        w16(g,0xd558,(uint16_t)((size_t)top-i-1u));
    }
    if(bottom!=0u)g[0x581a0]=255;
    return SCR_OK;
}
scr_status scr_background_mountains(scr_visibility *v,uint8_t *planar,size_t capacity) {
    static const size_t shapes[5]={0x5b09e,0x5b0c0,0x5b0e8,0x5b132,0x5b168};
    scr_trackdraw draw={0};scr_mountain_shape shape;uint8_t *g;unsigned segment;
    scr_status status=valid(v,planar,capacity);if(status!=SCR_OK)return status;
    g=v->data;if(!g[0x5b099] || g[0x5b099]>48u)return SCR_BAD_VERSION;
    w16(g,0x5b09c,(uint16_t)(0u-asr3(r16(g,0xd542))));
    draw.edges=v->edges;draw.edges_size=SCR_VIS_EDGE_STORAGE;draw.edge_base=SCR_VIS_EDGE_BASE;
    draw.planar=planar;draw.planar_size=capacity;draw.track_rendering_enable=g[0xd438];draw.game=g;draw.game_size=v->size;
    segment=g[0x5b099];
    while(segment--) {
        unsigned i,shape_index,index;size_t cursor;
        status=scr_mountains_shape(g,v->size,segment,&shape);if(status!=SCR_OK)return status;
        if(!shape.visible)continue;
        w16(g,0x5b09a,shape.screen_x);
        for(i=0;i<shape.vertices;++i) {
            w16(g,0xd8b0u+i*2u,(uint16_t)shape.vertex[i].x);w16(g,0xd9f0u+i*2u,(uint16_t)shape.vertex[i].y);
        }
        w16(g,0x59a48,0);g[0x5b097]=(uint8_t)shape.edges;
        for(i=0;i<shape.edges;++i) {
            status=scr_visibility_line(v,(uint16_t)((unsigned)shape.edge[i].a*2u),(uint16_t)((unsigned)shape.edge[i].b*2u));
            if(status!=SCR_OK)return status;
            w16(g,0x59a48,(uint16_t)((unsigned)r16(g,0x59a48)+4u));--g[0x5b097];
        }
        index=g[0x5b066u+segment];shape_index=index<14u?0u:index<16u?1u:index<20u?2u:index<24u?3u:4u;
        cursor=shapes[shape_index]+2u+shape.vertices*4u+1u+shape.edges*2u+1u;
        g[0x5b098]=(uint8_t)shape.polygons;
        for(i=0;i<shape.polygons;++i) {
            uint32_t handles[4],common=0xffffffffu;unsigned j,color,count;
            if(cursor>v->size || v->size-cursor<2u)return SCR_TRUNCATED;
            color=g[cursor++];g[0x57d75]=(uint8_t)((color<<4)+2u);count=g[cursor++];g[0x5b096]=(uint8_t)count;
            for(j=0;j<(count==3u?3u:4u);++j) {
                unsigned queue_index;
                if(cursor>=v->size)return SCR_TRUNCATED;
                queue_index=g[cursor++];
                if(queue_index>SCR_VIS_QUEUE_SIZE-4u)return SCR_BAD_SIZE;
                handles[j]=r32(v->queue,queue_index);common&=handles[j];
                /* Original branch leaves unread indices in the source stream. */
                if(!(handles[j]&0xffffffu))break;
            }
            if(j==(count==3u?3u:4u) && !(common&0x0f000000u)) {
                status=count==3u?scr_trackdraw_triangle(&draw,handles,color&15u):scr_trackdraw_quad(&draw,handles,color&15u);
                if(status!=SCR_OK)return status;
            }
            --g[0x5b098];
        }
    }
    return SCR_OK;
}
