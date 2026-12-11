#include "scr_scene.h"
#include "scr_render.h"
#include "scr_physics.h"
#include <stdlib.h>
#include <string.h>

#define VIEW_W 256
#define VIEW_H 128
#define FIX INT32_C(65536)
#define MAX_POLY 32u
#define NEAR_Z 32

scr_scene_backend_mode scr_scene_backend(void) { return SCR_SCENE_PARTIAL_NATIVE_ROAD; }

static uint16_t be16(const uint8_t *p) { return (uint16_t)(((unsigned)p[0]<<8)|p[1]); }
static uint16_t le16(const uint8_t *p) { return (uint16_t)(((unsigned)p[1]<<8)|p[0]); }
static uint32_t be32(const uint8_t *p) {
    return ((uint32_t)p[0]<<24)|((uint32_t)p[1]<<16)|((uint32_t)p[2]<<8)|p[3];
}
static int32_t signed16(uint16_t n) { return n<0x8000u?(int32_t)n:(int32_t)n-65536; }
static int32_t floor_div(int32_t n, int32_t d) {
    return n>=0?n/d:(int32_t)(-((-(int64_t)n+d-1)/d));
}
static uint16_t raw16(int32_t n) { return (uint16_t)(uint32_t)n; }
static int range(size_t size,size_t offset,size_t count) { return offset<=size && count<=size-offset; }

static unsigned outcode(int32_t x,int32_t y) {
    return (x<0?8u:(x>=256?4u:0u)) | (y<0?2u:(y>=128?1u:0u));
}
static int32_t clamp(int32_t value,int32_t low,int32_t high) {
    return value<low?low:(value>high?high:value);
}
static uint32_t absolute(int32_t n) { return (uint32_t)(n<0?-n:n); }
/* Original clipping uses two DIVU/MULU paths, so a direct n*d/den changes
 * rounding. This preserves the intermediate 16-bit quotient quantization.
 */
static uint32_t source_offset(uint32_t numerator,uint32_t denominator,uint32_t distance) {
    if(denominator>numerator)return (uint32_t)((((uint64_t)numerator<<16)/denominator)*distance>>16);
    if(denominator==numerator)return distance;
    if(distance>=denominator)return numerator;
    return (uint32_t)((((uint64_t)distance<<16)/denominator)*numerator>>16);
}
static void source_common(scr_scene_source_edge *edge,unsigned common,int32_t x0,int32_t y0,int32_t x1,int32_t y1) {
    unsigned i;
    edge->flags|=(uint8_t)(common|0x80u);
    edge->start_x=(uint16_t)clamp(x0,0,256);edge->end_x=(uint16_t)clamp(x1,0,256);
    if(common&1u){edge->top_y=128;edge->bottom_y=128;return;}
    if(common&2u){edge->top_y=0;edge->bottom_y=0;return;}
    edge->top_y=(uint16_t)clamp(y0,0,128);edge->bottom_y=(uint16_t)clamp(y1,0,128);
    edge->count=(size_t)(edge->top_y-edge->bottom_y);
    for(i=0;i<edge->count;++i)edge->samples[i]=(common&4u)?256u:0u;
}
scr_status scr_scene_build_source_edge(int32_t x0,int32_t y0,int32_t x1,int32_t y1,
                                        uint8_t mode,scr_scene_source_edge *edge) {
    unsigned a,b,common;uint32_t dx,dy,error;int32_t old_y;size_t suffix=0;uint16_t suffix_x=0;
    if(!edge || x0< -4096 || x0>4095 || x1< -4096 || x1>4095 ||
       y0< -4096 || y0>4095 || y1< -4096 || y1>4095)return SCR_BAD_ARGUMENT;
    memset(edge,0,sizeof(*edge));
    if(y0<y1){int32_t swap=x0;x0=x1;x1=swap;swap=y0;y0=y1;y1=swap;edge->flags=0x40u;}
    a=outcode(x0,y0);b=outcode(x1,y1);common=a&b;
    if(common){source_common(edge,common,x0,y0,x1,y1);return SCR_OK;}
    if(a&1u){
        uint32_t amount=source_offset(absolute(x1-x0),absolute(y1-y0),(uint32_t)(y0-128));
        x0+=x1<x0?-(int32_t)amount:(int32_t)amount;y0=128;
        a=outcode(x0,0)&12u;common=a&b;
        if(common){source_common(edge,common,x0,y0,x1,y1);return SCR_OK;}
    }
    if(b&2u){
        uint32_t amount=source_offset(absolute(x1-x0),absolute(y1-y0),(uint32_t)-y1);
        x1+=x1<x0?(int32_t)amount:-(int32_t)amount;y1=0;
        b=outcode(x1,0)&12u;common=a&b;
        if(common){source_common(edge,common,x0,y0,x1,y1);return SCR_OK;}
    }
    edge->top_y=(uint16_t)y0;edge->bottom_y=(uint16_t)y1;
    if(a&12u){
        uint32_t amount;int32_t boundary=(a&8u)?0:256;
        old_y=y0;amount=source_offset(absolute(y1-y0),absolute(x1-x0),absolute(x0-boundary));
        y0-=(int32_t)amount;x0=boundary;
        if(mode&0x80u)edge->top_y=(uint16_t)y0;
        else while(old_y-->y0){if(edge->count>=128u)return SCR_BAD_ARGUMENT;edge->samples[edge->count++]=(uint16_t)boundary;}
    }
    if(b&12u){
        uint32_t amount;int32_t boundary=(b&8u)?0:256;
        old_y=y1;amount=source_offset(absolute(y1-y0),absolute(x1-x0),absolute(x1-boundary));
        y1+=(int32_t)amount;x1=boundary;
        if(mode&0x80u)edge->bottom_y=(uint16_t)y1;
        else{suffix=(size_t)(y1-old_y);suffix_x=(uint16_t)boundary;}
    }
    edge->start_x=(uint16_t)x0;edge->end_x=(uint16_t)x1;
    dx=absolute(x0-x1);dy=(uint32_t)(y0-y1);error=(~((dx>=dy?dx:dy)>>1))&0xffffu;
    if(dx>=dy){
        while(x0!=x1){uint32_t sum;x0+=x0<x1?1:-1;sum=error+dy;error=sum&0xffffu;
            if(sum>0xffffu){error=(error-dx)&0xffffu;--y0;
                if(edge->count>=128u)return SCR_BAD_ARGUMENT;
                edge->samples[edge->count++]=(uint16_t)x0;
            }
        }
    }else{
        while(y0!=y1){uint32_t sum;--y0;
            if(edge->count>=128u)return SCR_BAD_ARGUMENT;
            edge->samples[edge->count++]=(uint16_t)x0;
            sum=error+dx;error=sum&0xffffu;
            if(sum>0xffffu){error=(error-dy)&0xffffu;x0+=x0<x1?1:-1;}
        }
    }
    while(suffix--){if(edge->count>=128u)return SCR_BAD_ARGUMENT;edge->samples[edge->count++]=suffix_x;}
    return SCR_OK;
}

scr_status scr_scene_fill_source_polygon(uint8_t *planar,size_t capacity,const scr_scene_point *points,
                                         size_t count,unsigned color,size_t *pixels) {
    scr_scene_source_edge edges[16];size_t i;unsigned y;int64_t area=0;
    if(!planar || !points || !pixels || count<3u || count>16u || color>=16u)return SCR_BAD_ARGUMENT;
    if(capacity<SCR_PLANAR_SIZE)return SCR_BAD_SIZE;
    for(i=0;i<count;++i){scr_status status=scr_scene_build_source_edge(points[i].x,points[i].y,
            points[(i+1u)%count].x,points[(i+1u)%count].y,0,edges+i);if(status!=SCR_OK)return status;
        area+=(int64_t)points[i].x*points[(i+1u)%count].y-(int64_t)points[(i+1u)%count].x*points[i].y;
    }
    *pixels=0;
    for(y=0;y<128u;++y){uint16_t xs[16],left=0,right=0;size_t n=0,lc=0,rc=0;
        for(i=0;i<count;++i)if(y<edges[i].top_y && y>=edges[i].bottom_y){
            size_t index=edges[i].top_y-1u-y;
            if(index<edges[i].count){uint16_t value=edges[i].samples[index];xs[n++]=value;
                if(((edges[i].flags&0x40u)!=0)==(area>0)){right=value;++rc;}
                else{left=value;++lc;}
            }
        }
        /* Original scanlinePolygonFill retains left/right chain identity.
         * Rounded edges can cross by a pixel near a vertex; sorting those
         * samples would incorrectly invent a one-pixel span.
         */
        if(lc==1u && rc==1u){
            if(left<right){(void)scr_render_span(planar,capacity,(unsigned)left+32u,(unsigned)right+32u,y+16u,color);*pixels+=(size_t)(right-left);}
            continue;
        }
        for(i=1;i<n;++i){size_t j=i;uint16_t value=xs[i];while(j && xs[j-1u]>value){xs[j]=xs[j-1u];--j;}xs[j]=value;}
        for(i=0;i+1u<n;i+=2u)if(xs[i]<xs[i+1u]){
            (void)scr_render_span(planar,capacity,(unsigned)xs[i]+32u,(unsigned)xs[i+1u]+32u,y+16u,color);
            *pixels+=(size_t)(xs[i+1u]-xs[i]);
        }
    }
    return SCR_OK;
}

scr_status scr_scene_source_horizon(uint8_t *planar,size_t capacity,uint16_t center_y,
                                     uint16_t sine,uint16_t cosine,uint8_t preview) {
    uint16_t x0,y0,x1,y1,height;
    scr_scene_source_edge edge;scr_status status;unsigned y;size_t i;
    if(!planar)return SCR_BAD_ARGUMENT;
    if(capacity<SCR_PLANAR_SIZE)return SCR_BAD_SIZE;
    height=raw16(-floor_div(signed16(center_y),8));
    if(!(preview&0x80u))height=(uint16_t)((unsigned)height-8u);
    (void)scr_render_rotate_vertex(0xfb00u,height,sine,cosine,&x0,&y0);
    (void)scr_render_rotate_vertex(0x500u,height,sine,cosine,&x1,&y1);
    status=scr_scene_build_source_edge(signed16(x0),signed16(y0),signed16(x1),signed16(y1),0x80,&edge);
    if(status!=SCR_OK)return status;
    for(y=0;y<128u;++y)(void)scr_render_span(planar,capacity,32,288,y+16u,y>=edge.bottom_y?13u:7u);
    for(i=0;i<edge.count;++i){
        unsigned scan=(unsigned)edge.top_y-1u-(unsigned)i;
        if(scan>=128u)continue;
        if(signed16((uint16_t)((unsigned)y1-y0))>=0)
            (void)scr_render_span(planar,capacity,(unsigned)edge.samples[i]+32u,288,scan+16u,7);
        else (void)scr_render_span(planar,capacity,32,(unsigned)edge.samples[i]+32u,scan+16u,7);
    }
    return SCR_OK;
}

static scr_status draw_operation(scr_scene_source_queue *q,scr_scene_draw_callback draw,
                                  void *user,scr_scene_draw_operation op) {
    return draw(q,op,user);
}
/* Original renderOpponentCarIfAhead / IfBehind / IfOccluded. */
static scr_status draw_opponent(scr_scene_source_queue *q,scr_scene_draw_callback draw,void *user,unsigned gate) {
    int eligible=gate==0?(q->opponent_relative>0 && q->opponent_relative<0x80u):
                 (gate==1?(q->opponent_relative>=0x80u):(q->opponent_relative==0));
    scr_status status;
    if(!eligible || signed16(q->current_offset)>signed16(q->opponent_offset))return SCR_OK;
    status=draw(q,SCR_SCENE_OPPONENT,user);
    if(status==SCR_OK)q->opponent_offset=0xffffu;
    return status;
}
static int valid_queue(const scr_scene_source_queue *q) {
    return q && q->records && q->records_size>=32u && q->records_size<=65504u &&
           !(q->records_size&31u) && q->queue_offset<=q->records_size && !(q->queue_offset&31u) &&
           q->minimum_offset<=q->records_size && !(q->minimum_offset&31u) &&
           q->far_offset<=q->records_size && !(q->far_offset&31u);
}
#define DRAW(op) do { status=draw_operation(q,draw,user,(op));if(status!=SCR_OK)return status; } while(0)
#define OPP(gate) do { status=draw_opponent(q,draw,user,(gate));if(status!=SCR_OK)return status; } while(0)
scr_status scr_scene_source_near(scr_scene_source_queue *q,scr_scene_draw_callback draw,void *user) {
    size_t iterations=0;scr_status status;uint16_t previous,saved;
    if(!valid_queue(q) || !draw)return SCR_BAD_ARGUMENT;
    q->queue_offset=(uint16_t)((unsigned)q->queue_offset-32u);
    if(signed16(q->queue_offset)<64)return SCR_OK;
    do {
        if(++iterations>q->records_size/32u+1u)return SCR_BAD_ARGUMENT;
        previous=q->queue_offset;
        do {
            if(previous<32u)return SCR_BAD_ARGUMENT;
            previous=(uint16_t)((unsigned)previous-32u);
            if(!previous)break;
            if(!range(q->records_size,(size_t)previous+30u,1))return SCR_BAD_ARGUMENT;
        }while(q->records[(size_t)previous+30u]&0x80u);
        q->current_offset=previous;
        if(signed16(previous)<signed16(q->minimum_offset))return SCR_OK;
        if(!q->order_mode){
            DRAW(SCR_SCENE_RIGHT_BARRIER);DRAW(SCR_SCENE_RIGHT_BARRIER_EDGES);
            DRAW(SCR_SCENE_LEFT_BARRIER);DRAW(SCR_SCENE_LEFT_BARRIER_EDGES);
            OPP(0);OPP(1);DRAW(SCR_SCENE_TRACK_SURFACE);
            DRAW(SCR_SCENE_LEFT_ROAD_EDGE);DRAW(SCR_SCENE_RIGHT_ROAD_EDGE);OPP(2);
        }else if(q->road_center&0x8000u){
            OPP(0);DRAW(SCR_SCENE_LEFT_BARRIER);DRAW(SCR_SCENE_LEFT_BARRIER_EDGES);
            DRAW(SCR_SCENE_TRACK_SURFACE);DRAW(SCR_SCENE_RIGHT_ROAD_EDGE);OPP(2);
            DRAW(SCR_SCENE_RIGHT_BARRIER);DRAW(SCR_SCENE_RIGHT_BARRIER_EDGES);
            saved=q->queue_offset;
            if(q->queue_offset!=q->barrier_offset && !q->race_timer)q->queue_offset=q->barrier_offset;
            DRAW(SCR_SCENE_LEFT_ROAD_EDGE);q->queue_offset=saved;OPP(1);
        }else{
            OPP(1);DRAW(SCR_SCENE_RIGHT_BARRIER);DRAW(SCR_SCENE_RIGHT_BARRIER_EDGES);
            DRAW(SCR_SCENE_TRACK_SURFACE);DRAW(SCR_SCENE_LEFT_ROAD_EDGE);OPP(2);
            DRAW(SCR_SCENE_LEFT_BARRIER);DRAW(SCR_SCENE_LEFT_BARRIER_EDGES);
            saved=q->queue_offset;
            if(q->queue_offset!=q->barrier_offset && !q->race_timer)q->queue_offset=q->barrier_offset;
            DRAW(SCR_SCENE_RIGHT_ROAD_EDGE);q->queue_offset=saved;OPP(0);
        }
        q->queue_offset=q->current_offset;
    }while(q->queue_offset);
    return SCR_OK;
}
scr_status scr_scene_source_far(scr_scene_source_queue *q,scr_scene_draw_callback draw,void *user) {
    size_t iterations=0;scr_status status;
    if(!valid_queue(q) || !draw)return SCR_BAD_ARGUMENT;
    for(;;){
        if(++iterations>q->records_size/32u+2u)return SCR_BAD_ARGUMENT;
        q->queue_offset=(uint16_t)((unsigned)q->queue_offset-32u);
        if(signed16(q->queue_offset)<signed16(q->far_offset))return SCR_OK;
        q->current_offset=(uint16_t)((unsigned)q->queue_offset-32u);
        if(!q->order_mode){DRAW(SCR_SCENE_RIGHT_SIDE_PANEL);DRAW(SCR_SCENE_LEFT_SIDE_PANEL);
            OPP(0);OPP(1);DRAW(SCR_SCENE_TRACK_SURFACE);OPP(2);
        }else if(q->road_center&0x8000u){OPP(0);DRAW(SCR_SCENE_LEFT_SIDE_PANEL);
            DRAW(SCR_SCENE_TRACK_SURFACE);OPP(2);DRAW(SCR_SCENE_RIGHT_SIDE_PANEL);OPP(1);
        }else{OPP(1);DRAW(SCR_SCENE_RIGHT_SIDE_PANEL);DRAW(SCR_SCENE_TRACK_SURFACE);
            OPP(2);DRAW(SCR_SCENE_LEFT_SIDE_PANEL);OPP(0);
        }
    }
}
#undef DRAW
#undef OPP

/* StuntCarRacer.s: setupTrackGeometryForFrame2 (14354), source horizontal
 * interpolation (6079), and generateTrackSegmentData (14690). Coordinates
 * remain in original geometry units; only the grid translation is widened.
 */
scr_status scr_scene_geometry_point(scr_track_context *track,unsigned segment,
                                    unsigned point,scr_scene_vertex *vertex) {
    scr_track_segment s;
    scr_status status;
    unsigned header,index,rotation;
    size_t horizontal,curve;
    uint16_t x,z,height,base;
    if(!track || !track->data || !vertex || segment>=SCR_MAX_SEGMENTS)return SCR_BAD_ARGUMENT;
    status=scr_track_get_segment(track,(uint8_t)segment,&s);
    if(status!=SCR_OK)return status;
    if(point>=s.point_limit || s.point_limit<4u || (s.point_limit&1u))return SCR_BAD_TRACK;
    if(!range(track->size,s.geometry_definition,1))return SCR_BAD_TRACK;
    header=(unsigned)track->data[s.geometry_definition]+7u;
    index=(s.properties&0x10u)?(unsigned)s.point_limit-1u-point:point;
    horizontal=(size_t)s.geometry_definition+header+index*4u;
    if(!range(track->size,horizontal,4))return SCR_BAD_TRACK;
    x=le16(track->data+horizontal);z=le16(track->data+horizontal+2u);
    rotation=(0u-(s.properties&0xc0u))&0xc0u;
    if(rotation==0x40u){uint16_t old=x;x=(uint16_t)(0x800u-z);z=old;}
    else if(rotation==0x80u){x=(uint16_t)(0x800u-x);z=(uint16_t)(0x800u-z);}
    else if(rotation==0xc0u){uint16_t old=x;x=z;z=(uint16_t)(0x800u-old);}
    curve=(point&1u)?s.alternate_curve:s.primary_curve;
    base=(point&1u)?s.height_alternate:s.height_primary;
    if(s.geometry_index&0x80u) {
        curve+=(point/2u)*2u;
        if(!range(track->size,curve,2))return SCR_BAD_TRACK;
        height=(uint16_t)(((unsigned)(track->data[curve]&0x7fu)<<8)|track->data[curve+1u]);
    } else {
        uint8_t b;
        curve+=point/2u;
        if(!range(track->size,curve,1))return SCR_BAD_TRACK;
        b=track->data[curve];height=(uint16_t)((((unsigned)b<<1)&0xe0u)|((unsigned)(b&15u)<<8));
    }
    height=(uint16_t)((unsigned)height+base);
    vertex->x=(int32_t)(s.grid_coordinate&15u)*2048+signed16(x);
    vertex->z=(int32_t)(s.grid_coordinate>>4)*2048+signed16(z);
    vertex->height=signed16(height);
    return SCR_OK;
}

void scr_scene_free(scr_scene_mesh *mesh) {
    if(mesh){free(mesh->vertices);free(mesh->quads);memset(mesh,0,sizeof(*mesh));}
}
scr_status scr_scene_build(scr_track_context *track,scr_scene_mesh *mesh) {
    size_t vertices=0,quads=0,vbase=0,qindex=0;
    unsigned segment,count,point;
    scr_scene_mesh result={0};
    if(!track || !track->data || !mesh)return SCR_BAD_ARGUMENT;
    if(mesh->vertices || mesh->quads || mesh->vertex_count || mesh->quad_count)return SCR_BAD_ARGUMENT;
    if(track->size<SCR_DATA_SIZE)return SCR_BAD_SIZE;
    count=track->data[0xe31a];
    if(!count || count>SCR_MAX_SEGMENTS)return SCR_BAD_TRACK;
    for(segment=0;segment<count;++segment){
        scr_track_segment s;scr_status status=scr_track_get_segment(track,(uint8_t)segment,&s);
        if(status!=SCR_OK)return status;
        if(s.point_limit<4u || s.point_limit>64u || (s.point_limit&1u))return SCR_BAD_TRACK;
        vertices+=s.point_limit;quads+=s.point_limit/2u-1u;
    }
    result.vertices=malloc(vertices*sizeof(*result.vertices));
    result.quads=malloc(quads*sizeof(*result.quads));
    if(!result.vertices || !result.quads){scr_scene_free(&result);return SCR_BAD_SIZE;}
    for(segment=0;segment<count;++segment){
        scr_track_segment s;scr_status status=scr_track_get_segment(track,(uint8_t)segment,&s);
        if(status!=SCR_OK){scr_scene_free(&result);return status;}
        for(point=0;point<s.point_limit;++point){
            status=scr_scene_geometry_point(track,segment,point,result.vertices+vbase+point);
            if(status!=SCR_OK){scr_scene_free(&result);return status;}
        }
        for(point=0;point+3u<s.point_limit;point+=2u){
            scr_scene_quad *q=result.quads+qindex++;
            q->vertex[0]=(uint32_t)(vbase+point);q->vertex[1]=(uint32_t)(vbase+point+1u);
            q->vertex[2]=(uint32_t)(vbase+point+3u);q->vertex[3]=(uint32_t)(vbase+point+2u);
            q->segment=(uint8_t)segment;
        }
        vbase+=s.point_limit;
    }
    result.vertex_count=vertices;result.quad_count=quads;*mesh=result;return SCR_OK;
}

/* The native camera helper retains the source calculateCameraTransform eye
 * baseline and original fixed-point world scales. No game state is changed.
 */
scr_status scr_scene_camera_from_game(const uint8_t *game,size_t size,scr_scene_camera *camera) {
    uint16_t average,adjustment,angle;
    int32_t pitch;
    if(!game || !camera)return SCR_BAD_ARGUMENT;
    if(size<SCR_DATA_SIZE)return SCR_BAD_SIZE;
    camera->x=(int32_t)(be32(game+0xd5d8)>>12);camera->z=(int32_t)(be32(game+0xd5e0)>>12);
    camera->pitch=be16(game+0xd5e4);camera->yaw=be16(game+0xd5e6);camera->roll=be16(game+0xd5e8);
    average=be16(game+0xd638);adjustment=0x780u;
    if(average>=0x500u){average=(uint16_t)((unsigned)average*2u);adjustment=0x280u;}
    angle=(uint16_t)((unsigned)average+adjustment);pitch=signed16(camera->pitch);
    if(pitch<0)angle=(uint16_t)((unsigned)angle-raw16(floor_div(pitch,2)));
    camera->height=signed16((uint16_t)((be32(game+0xd5dc)>>11)+
                                      raw16(floor_div(signed16(angle),16))));
    return SCR_OK;
}

scr_status scr_scene_inspection_camera(const scr_scene_mesh *mesh,const uint8_t *game,size_t size,
                                       scr_scene_camera *camera) {
    int32_t dx,dz;
    uint16_t angle,length;
    scr_status status;
    const scr_scene_vertex *a,*b,*c,*d;
    if(!mesh || !mesh->vertices || mesh->vertex_count<4u || !camera || !game)return SCR_BAD_ARGUMENT;
    if(size<SCR_DATA_SIZE)return SCR_BAD_SIZE;
    a=mesh->vertices;b=a+1;c=a+2;d=a+3;
    dx=(c->x+d->x-a->x-b->x)/2;dz=(c->z+d->z-a->z-b->z)/2;
    status=scr_render_angle_magnitude(raw16(dx),raw16(dz),game+0xe546,4096,game+0xf546,4096,&angle,&length);
    if(status!=SCR_OK)return status;
    camera->yaw=angle;camera->pitch=0;camera->roll=0;
    camera->x=(a->x+b->x)/2-dx*3;camera->z=(a->z+b->z)/2-dz*3;
    camera->height=(a->height+b->height)/2+800;
    return SCR_OK;
}

typedef struct { int32_t x,y; } fixed_point;
static int inside(fixed_point p,unsigned edge) {
    if(edge==0)return p.x>=0;
    if(edge==1)return p.x<=VIEW_W*FIX;
    if(edge==2)return p.y>=0;
    return p.y<=VIEW_H*FIX;
}
static fixed_point intersection(fixed_point a,fixed_point b,unsigned edge) {
    fixed_point out;
    int32_t boundary=(edge==1?VIEW_W:(edge==3?VIEW_H:0))*FIX;
    if(edge<2){
        out.x=boundary;out.y=a.y+(int32_t)((int64_t)(b.y-a.y)*(boundary-a.x)/(b.x-a.x));
    }else{
        out.y=boundary;out.x=a.x+(int32_t)((int64_t)(b.x-a.x)*(boundary-a.y)/(b.y-a.y));
    }
    return out;
}
static size_t clip_polygon(fixed_point *points,size_t count) {
    fixed_point temp[MAX_POLY];unsigned edge;
    for(edge=0;edge<4 && count;++edge){
        size_t i,n=0;fixed_point previous=points[count-1u];int was=inside(previous,edge);
        for(i=0;i<count;++i){
            fixed_point next=points[i];int now=inside(next,edge);
            if(was!=now){if(n>=MAX_POLY)return 0;temp[n++]=intersection(previous,next,edge);}
            if(now){if(n>=MAX_POLY)return 0;temp[n++]=next;}
            previous=next;was=now;
        }
        memcpy(points,temp,n*sizeof(*points));count=n;
    }
    return count;
}
static int32_t center_ceiling(int32_t x) { return -floor_div(-(x-FIX/2),FIX); }
static size_t fill_fixed(uint8_t *planar,fixed_point *points,size_t count,unsigned color) {
    unsigned y;size_t pixels=0;
    count=clip_polygon(points,count);
    for(y=0;y<VIEW_H && count>=3u;++y){
        int32_t xs[MAX_POLY],scan=(int32_t)y*FIX+FIX/2;size_t i,n=0;
        for(i=0;i<count;++i){
            fixed_point a=points[i],b=points[(i+1u)%count];
            if((a.y<=scan && scan<b.y)||(b.y<=scan && scan<a.y))
                xs[n++]=a.x+(int32_t)((int64_t)(b.x-a.x)*(scan-a.y)/(b.y-a.y));
        }
        for(i=1;i<n;++i){int32_t value=xs[i];size_t j=i;while(j && xs[j-1u]>value){xs[j]=xs[j-1u];--j;}xs[j]=value;}
        for(i=0;i+1u<n;i+=2u){
            int32_t begin=center_ceiling(xs[i]),end=center_ceiling(xs[i+1u]);
            if(begin<0)begin=0;
            if(end>VIEW_W)end=VIEW_W;
            if(begin<end){(void)scr_render_span(planar,SCR_PLANAR_SIZE,(unsigned)begin+32u,(unsigned)end+32u,y+16u,color);pixels+=(size_t)(end-begin);}
        }
    }
    return pixels;
}
scr_status scr_scene_fill_polygon(uint8_t *planar,size_t capacity,const scr_scene_point *points,
                                  size_t count,unsigned color,size_t *pixels) {
    fixed_point fixed[MAX_POLY];size_t i;
    if(!planar || !points || !pixels || count<3u || count>16u || color>=16u)return SCR_BAD_ARGUMENT;
    if(capacity<SCR_PLANAR_SIZE)return SCR_BAD_SIZE;
    for(i=0;i<count;++i){
        if(points[i].x< -8192 || points[i].x>8191 || points[i].y< -8192 || points[i].y>8191)return SCR_BAD_ARGUMENT;
        fixed[i].x=points[i].x*FIX;fixed[i].y=points[i].y*FIX;
    }
    *pixels=fill_fixed(planar,fixed,count,color);return SCR_OK;
}

typedef struct { scr_scene_vertex v[4];int32_t depth;uint8_t segment;size_t order; } command;
static int compare_command(const void *lhs,const void *rhs) {
    const command *a=lhs,*b=rhs;
    if(a->depth!=b->depth)return a->depth>b->depth?-1:1;
    return a->order<b->order?-1:(a->order>b->order?1:0);
}
static size_t clip_near(scr_scene_vertex *v,size_t count) {
    scr_scene_vertex temp[8],a=v[count-1u];size_t i,n=0;int previous=a.z>=NEAR_Z;
    for(i=0;i<count;++i){scr_scene_vertex b=v[i];int now=b.z>=NEAR_Z;
        if(previous!=now){scr_scene_vertex p;p.z=NEAR_Z;
            p.x=a.x+(int32_t)((int64_t)(b.x-a.x)*(NEAR_Z-a.z)/(b.z-a.z));
            p.height=a.height+(int32_t)((int64_t)(b.height-a.height)*(NEAR_Z-a.z)/(b.z-a.z));temp[n++]=p;
        }
        if(now)temp[n++]=b;
        a=b;previous=now;
    }
    memcpy(v,temp,n*sizeof(*v));return n;
}
static void view_vertex(const scr_scene_vertex *world,const scr_scene_camera *camera,scr_scene_vertex *view) {
    int32_t x=world->x-camera->x,z=world->z-camera->z;unsigned quadrant=((unsigned)camera->yaw+0x2000u)&0xc000u;
    *view=*world;
    if(quadrant==0x4000u){view->x=-z;view->z=x;}
    else if(quadrant==0x8000u){view->x=-x;view->z=-z;}
    else if(quadrant==0xc000u){view->x=z;view->z=-x;}
    else{view->x=x;view->z=z;}
}
static scr_status project(const scr_scene_vertex *v,const scr_scene_camera *camera,
                           const uint8_t *game,uint16_t sine,uint16_t cosine,fixed_point *out) {
    uint16_t angle,divisor,unused,x,y,sx,sy;
    uint16_t yaw=(uint16_t)((((unsigned)camera->yaw+0x2000u)&0x3ffeu)-0x2000u);
    scr_status status;
    int32_t vx=floor_div(v->x,2),vz=floor_div(v->z,2);
    if(vx< -32767 || vx>32767 || vz<1 || vz>32767)return SCR_BAD_ARGUMENT;
    status=scr_render_angle_magnitude(raw16(vx),raw16(vz),game+0xe546,4096,game+0xf546,4096,&angle,&divisor);
    if(status!=SCR_OK)return status;
    x=raw16(floor_div(signed16((uint16_t)((unsigned)angle-yaw)),8));
    y=raw16(floor_div(signed16((uint16_t)((unsigned)raw16(camera->height)-raw16(v->height))),8));
    status=scr_render_angle_magnitude(y,divisor,game+0xe546,4096,game+0xf546,4096,&angle,&unused);
    if(status!=SCR_OK)return status;
    y=raw16(floor_div(signed16((uint16_t)((unsigned)angle+camera->pitch)),8));
    status=scr_render_rotate_vertex(x,y,sine,cosine,&sx,&sy);
    if(status!=SCR_OK)return status;
    out->x=signed16(sx)*FIX;out->y=signed16(sy)*FIX;return SCR_OK;
}

scr_status scr_scene_render_background(const scr_scene_mesh *mesh,const scr_scene_camera *camera,
                            const uint8_t *game,size_t size,uint8_t *planar,size_t capacity,scr_scene_stats *stats,
                            scr_scene_background background,void *user) {
    command *commands;size_t i,n=0,consumed;
    scr_physics physics;uint16_t sine,cosine;
    scr_scene_stats result={0};scr_status status;
    if(!mesh || !mesh->vertices || !mesh->quads || !camera || !game || !planar || !stats)return SCR_BAD_ARGUMENT;
    if(size<SCR_DATA_SIZE || capacity<SCR_PLANAR_SIZE || mesh->quad_count>10000u || mesh->vertex_count>20000u)return SCR_BAD_SIZE;
    if(camera->x< -65536 || camera->x>65536 || camera->z< -65536 || camera->z>65536 || camera->height< -32767 || camera->height>32767)return SCR_BAD_ARGUMENT;
    status=scr_decode_image(game+0x11aa4u,0x15532u-0x11aa4u,planar,capacity,&consumed);if(status!=SCR_OK)return status;
    physics.data=(uint8_t *)game;physics.size=size;physics.frame_multiplier=6;physics.timestep=39;
    status=scr_physics_trig(&physics,camera->roll,0,&sine);if(status!=SCR_OK)return status;
    status=scr_physics_trig(&physics,camera->roll,1,&cosine);if(status!=SCR_OK)return status;
    status=scr_scene_source_horizon(planar,capacity,(uint16_t)(0u-camera->pitch),sine,cosine,0);
    if(status!=SCR_OK)return status;
    if(background){status=background(game,size,planar,capacity,user);if(status!=SCR_OK)return status;}
    commands=malloc((mesh->quad_count?mesh->quad_count:1u)*sizeof(*commands));if(!commands)return SCR_BAD_SIZE;
    for(i=0;i<mesh->quad_count;++i){unsigned j;command c;int visible=0;int64_t depth=0;
        for(j=0;j<4;++j){const scr_scene_vertex *world;
            if(mesh->quads[i].vertex[j]>=mesh->vertex_count){free(commands);return SCR_BAD_ARGUMENT;}
            world=mesh->vertices+mesh->quads[i].vertex[j];
            if(world->x< -32768 || world->x>65536 || world->z< -32768 || world->z>65536 || world->height< -32768 || world->height>32767){free(commands);return SCR_BAD_ARGUMENT;}
            view_vertex(world,camera,c.v+j);depth+=c.v[j].z;if(c.v[j].z>=NEAR_Z)visible=1;
        }
        ++result.quads_considered;if(!visible)continue;c.depth=(int32_t)(depth/4);c.segment=mesh->quads[i].segment;c.order=i;commands[n++]=c;
    }
    qsort(commands,n,sizeof(*commands),compare_command);
    for(i=0;i<n;++i){scr_scene_vertex near[8];fixed_point polygon[MAX_POLY];size_t j,count;int good=1;
        memcpy(near,commands[i].v,sizeof(commands[i].v));
        for(j=0;j<4;++j)if(near[j].z<NEAR_Z){++result.near_clipped;break;}
        count=clip_near(near,4);
        if(count<3u)continue;
        for(j=0;j<count;++j)if(project(near+j,camera,game,sine,cosine,polygon+j)!=SCR_OK){good=0;break;}
        if(!good)continue;
        {size_t pixels=0;scr_scene_point original_points[8];
            for(j=0;j<count;++j){original_points[j].x=polygon[j].x/FIX;original_points[j].y=polygon[j].y/FIX;}
            status=scr_scene_fill_source_polygon(planar,capacity,original_points,count,(commands[i].segment&1u)?1u:2u,&pixels);
            if(status==SCR_OK && pixels){++result.quads_drawn;result.pixels_filled+=pixels;}
        }
    }
    free(commands);*stats=result;return SCR_OK;
}
scr_status scr_scene_render(const scr_scene_mesh *mesh,const scr_scene_camera *camera,
                            const uint8_t *game,size_t size,uint8_t *planar,size_t capacity,scr_scene_stats *stats) {
    return scr_scene_render_background(mesh,camera,game,size,planar,capacity,stats,NULL,NULL);
}
