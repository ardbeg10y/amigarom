/* Vesuri tag1.1: loadMountainData/renderMountainHorizon and its silhouette
 * pointer table. Native offsets replace relocated pointers; no assets bundled.
 */
#include "scr_mountains.h"
#include "scr_render.h"
#include "scr_trackdraw.h"
#include <string.h>
#include <stdlib.h>

static const uint32_t shapes[5]={0x5b09e,0x5b0c0,0x5b0e8,0x5b132,0x5b168};
static const uint32_t variables[25]={
    0x5b18a,0x5b194,0x5b19e,0x5b1a8,0x5b1b2,0x5b1bc,0x5b1c6,
    0x5b1d0,0x5b1da,0x5b1e4,0x5b1ee,0x5b1f8,0x5b202,0x5b20c,
    0x5b202,0x5b20c,0x5b236,0x5b248,0x5b25a,0x5b26c,
    0x5b27e,0x5b28c,0x5b29a,0x5b2a8,0x5b18a
};
static uint16_t r16(const uint8_t *g,size_t p){return (uint16_t)(((unsigned)g[p]<<8)|g[p+1u]);}
static void w16(uint8_t *g,size_t p,uint16_t v){g[p]=(uint8_t)(v>>8);g[p+1u]=(uint8_t)v;}
static int32_t signed16(uint16_t n){return n<32768u?n:(int32_t)n-65536;}
static uint16_t asr3(uint16_t n){return (uint16_t)((n>>3)|((n&0x8000u)?0xe000u:0));}
scr_status scr_mountains_load(uint8_t *g,size_t size) {
    unsigned i,count;
    if(!g)return SCR_BAD_ARGUMENT;
    if(size<SCR_DATA_SIZE)return SCR_BAD_SIZE;
    count=g[0x5b388];if(!count || count>48u)return SCR_BAD_VERSION;
    g[0x5b099]= (uint8_t)count;
    for(i=0;i<count;++i){g[0x5b036u+i]=g[0x5b389u+i*2u];g[0x5b066u+i]=g[0x5b38au+i*2u];}
    return SCR_OK;
}
scr_status scr_mountains_shape(const uint8_t *g,size_t size,unsigned segment,scr_mountain_shape *out) {
    uint8_t delta,index;uint16_t x,y;
    size_t cursor,variable;unsigned i,shape_index;
    if(!g || !out)return SCR_BAD_ARGUMENT;
    if(size<SCR_DATA_SIZE)return SCR_BAD_SIZE;
    if(segment>=g[0x5b099] || segment>=48u)return SCR_BAD_ARGUMENT;
    memset(out,0,sizeof(*out));
    delta=(uint8_t)(g[0x5b036u+segment]-(uint8_t)(g[0xd5e6]-0x1cu));
    if(delta>=0x2cu)return SCR_OK;
    out->visible=1;out->screen_y=(uint16_t)(0u-asr3(r16(g,0xd542)));
    x=(uint16_t)((unsigned)(uint8_t)(delta-0x1cu)<<8);
    out->screen_x=asr3((uint16_t)((unsigned)x-(g[0xd5e7]&0xfeu)));
    index=g[0x5b066u+segment];if(index>=25u)return SCR_BAD_VERSION;
    shape_index=index<14u?0u:index<16u?1u:index<20u?2u:index<24u?3u:4u;
    cursor=shapes[shape_index];variable=variables[index];out->vertices=r16(g,cursor);cursor+=2u;
    if(!out->vertices || out->vertices>SCR_MOUNTAIN_VERTICES)return SCR_BAD_VERSION;
    for(i=0;i<out->vertices;++i) {
        uint16_t sx,sy;scr_status status;
        x=r16(g,cursor);cursor+=2u;if(x&0x8000u){x=r16(g,variable);variable+=2u;}
        y=r16(g,cursor);cursor+=2u;if(y&0x8000u){y=r16(g,variable);variable+=2u;}
        x=(uint16_t)((unsigned)x+out->screen_x);y=(uint16_t)((unsigned)out->screen_y-y);
        status=scr_render_rotate_vertex(x,y,r16(g,0xdb50),r16(g,0xdb52),&sx,&sy);
        if(status!=SCR_OK)return status;
        out->vertex[i].x=signed16(sx);out->vertex[i].y=signed16(sy);
    }
    out->edges=g[cursor++];if(out->edges>SCR_MOUNTAIN_EDGES)return SCR_BAD_VERSION;
    for(i=0;i<out->edges;++i) {
        unsigned a=g[cursor++],b=g[cursor++];
        if((a|b)&1u || a/2u>=out->vertices || b/2u>=out->vertices)return SCR_BAD_VERSION;
        out->edge[i].a=(uint8_t)(a/2u);out->edge[i].b=(uint8_t)(b/2u);
    }
    out->polygons=g[cursor++];if(out->polygons>SCR_MOUNTAIN_POLYGONS)return SCR_BAD_VERSION;
    for(i=0;i<out->polygons;++i) {
        unsigned j;scr_mountain_polygon *p=&out->polygon[i];
        p->color=g[cursor++];p->count=g[cursor++];
        if(p->color>=16u || (p->count!=3u && p->count!=4u))return SCR_BAD_VERSION;
        for(j=0;j<p->count;++j) {
            unsigned edge=g[cursor++];if(edge&3u || edge/4u>=out->edges)return SCR_BAD_VERSION;
            p->edge[j]=(uint8_t)(edge/4u);
        }
    }
    return SCR_OK;
}
scr_status scr_mountains_render(const uint8_t *g,size_t size,uint8_t *planar,size_t capacity) {
    scr_mountain_shape shape;unsigned segment;uint8_t *pool;
    scr_trackdraw draw={0};scr_status status=SCR_OK;
    if(!g || !planar)return SCR_BAD_ARGUMENT;
    if(size<SCR_DATA_SIZE || capacity<SCR_PLANAR_SIZE)return SCR_BAD_SIZE;
    if(!g[0x5b099] || g[0x5b099]>48u)return SCR_BAD_VERSION;
    pool=malloc(SCR_MOUNTAIN_EDGES*266u);if(!pool)return SCR_NO_MEMORY;
    draw.edges=pool;draw.edges_size=SCR_MOUNTAIN_EDGES*266u;draw.edge_base=0x1000;
    draw.planar=planar;draw.planar_size=capacity;draw.track_rendering_enable=g[0xd438];
    segment=g[0x5b099];
    while(segment--) {
        uint32_t handles[SCR_MOUNTAIN_EDGES];unsigned i;size_t used=0;
        status=scr_mountains_shape(g,size,segment,&shape);if(status!=SCR_OK)goto done;
        for(i=0;i<shape.edges;++i) {
            scr_scene_source_edge edge;const scr_mountain_edge *e=&shape.edge[i];size_t j;
            status=scr_scene_build_source_edge(shape.vertex[e->a].x,shape.vertex[e->a].y,
                shape.vertex[e->b].x,shape.vertex[e->b].y,0,&edge);
            if(status!=SCR_OK)goto done;
            handles[i]=((uint32_t)edge.flags<<24)|(uint32_t)(0x1000u+used);
            w16(pool,used,edge.top_y);w16(pool,used+2u,edge.bottom_y);
            w16(pool,used+4u,edge.start_x);w16(pool,used+6u,edge.end_x);
            for(j=0;j<edge.count;++j)w16(pool,used+8u+j*2u,edge.samples[j]);
            w16(pool,used+8u+edge.count*2u,0x8000);used+=10u+edge.count*2u;
        }
        draw.edge_used=used;
        for(i=0;i<shape.polygons;++i) {
            const scr_mountain_polygon *poly=&shape.polygon[i];
            uint32_t parts[4];unsigned j,common=15u;
            for(j=0;j<poly->count;++j) {
                parts[j]=handles[poly->edge[j]];common&=parts[j]>>24;
            }
            if(common)continue;
            status=poly->count==3u?scr_trackdraw_triangle(&draw,parts,poly->color):scr_trackdraw_quad(&draw,parts,poly->color);
            if(status!=SCR_OK)goto done;
        }
    }
done:
    free(pool);return status;
}
