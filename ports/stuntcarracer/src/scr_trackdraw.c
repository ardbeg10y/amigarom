#include "scr_trackdraw.h"
#include "scr_render.h"
#include <string.h>

#define MAX_EDGES 128u
typedef struct { uint16_t top,bottom,x0,x1; size_t offset,count; } edge;
typedef struct { int height; size_t left,right; } peak;
typedef struct { size_t left,right,lc,rc; int y; } strip;
static uint16_t be16(const uint8_t *p) { return (uint16_t)((uint16_t)p[0]*256u+p[1]); }
static uint32_t be32(const uint8_t *p) { return (uint32_t)be16(p)*65536u+be16(p+2); }
static void put16(uint8_t *p,uint16_t n) { p[0]=(uint8_t)(n>>8);p[1]=(uint8_t)n; }
static int s16(uint16_t n) { return n<32768u?(int)n:(int)n-65536; }
static void state8(scr_trackdraw *d,size_t offset,uint8_t n) {
    if(d->game && offset<d->game_size)d->game[offset]=n;
}
static void state16(scr_trackdraw *d,size_t offset,uint16_t n) {
    if(d->game && offset<d->game_size && d->game_size-offset>=2u)put16(d->game+offset,n);
}
static scr_status valid(const scr_trackdraw *d,unsigned color) {
    if(!d || !d->edges || !d->planar || color>15u || d->edge_base>0xffffffu)return SCR_BAD_ARGUMENT;
    if(d->planar_size<SCR_PLANAR_SIZE)return SCR_BAD_SIZE;
    return SCR_OK;
}
static scr_status get_edge(const scr_trackdraw *d,uint32_t handle,edge *e) {
    uint32_t h=handle&0xffffffu;size_t i;
    if(h<d->edge_base)return SCR_BAD_ARGUMENT;
    e->offset=(size_t)(h-d->edge_base);
    if(e->offset>d->edges_size || d->edges_size-e->offset<10u)return SCR_TRUNCATED;
    e->top=be16(d->edges+e->offset);e->bottom=be16(d->edges+e->offset+2);
    e->x0=be16(d->edges+e->offset+4);e->x1=be16(d->edges+e->offset+6);
    if(e->top>128u || e->bottom>e->top || e->x0>256u || e->x1>256u)return SCR_BAD_ARGUMENT;
    e->count=(size_t)(e->top-e->bottom);
    if(d->edges_size-e->offset<10u+e->count*2u)return SCR_TRUNCATED;
    for(i=0;i<e->count;++i)if(be16(d->edges+e->offset+8u+i*2u)>256u)return SCR_BAD_ARGUMENT;
    if(be16(d->edges+e->offset+8u+e->count*2u)<32768u)return SCR_BAD_ARGUMENT;
    return SCR_OK;
}
static int sample(const scr_trackdraw *d,const edge *e,size_t *cursor) {
    if(*cursor>=e->count)return -1;
    return (int)be16(d->edges+e->offset+8u+(*cursor)++*2u);
}
static void span(scr_trackdraw *d,int left,int right,int y,unsigned color) {
    if(left<right && left>=0 && right<=256 && y>=0 && y<128) {
        (void)scr_render_span(d->planar,d->planar_size,(unsigned)left+32u,
                              (unsigned)right+32u,(unsigned)y+16u,color);
        d->pixels+=(size_t)(right-left);
    }
}
static scr_status simple_polygon(scr_trackdraw *d,const uint32_t *handles,unsigned color,int triangle) {
    edge e[4];size_t a[4]={0,1,2,3},i,lc=0,rc=0,t;int y,budget=2;
    scr_status status=valid(d,color);if(status!=SCR_OK)return status;
    if(!handles)return SCR_BAD_ARGUMENT;
    for(i=0;i<(triangle?3u:4u);++i){status=get_edge(d,handles[i],e+i);if(status!=SCR_OK)return status;}
    if(triangle) {
        budget=1;
        if(e[0].top==e[2].top){a[3]=2;a[2]=1;}
        else if(e[0].top==e[1].top){a[3]=0;a[0]=1;a[1]=2;a[2]=2;}
        else {a[3]=1;a[1]=0;a[0]=2;a[2]=0;}
    } else if(e[a[0]].top==e[a[3]].top) {
        if(e[a[2]].top==e[a[1]].top && e[a[0]].top<e[a[2]].top) {
            t=a[0];a[0]=a[2];a[2]=t;t=a[1];a[1]=a[3];a[3]=t;
        }
    } else if(e[a[0]].top>e[a[3]].top) {
        if(e[a[2]].top==e[a[1]].top){t=a[0];a[0]=a[2];a[2]=t;t=a[1];a[1]=a[3];a[3]=t;}
        else {t=a[0];a[0]=a[1];a[1]=a[2];a[2]=a[3];a[3]=t;}
    } else {
        if(e[a[2]].top==e[a[1]].top){t=a[0];a[0]=a[2];a[2]=t;t=a[1];a[1]=a[3];a[3]=t;}
        else {t=a[3];a[3]=a[2];a[2]=a[1];a[1]=a[0];a[0]=t;}
    }
    state8(d,0x581a0,(uint8_t)budget);
    if(e[a[0]].top!=e[a[3]].top)return SCR_OK;
    y=(int)e[a[0]].top;
    state16(d,0xd558,(uint16_t)y);
    while(y>0) {
        int left=sample(d,e+a[0],&lc),right;unsigned transitions=0;
        while(left<0) {
            if(transitions++==2u)return SCR_OK;
            --budget;state8(d,0x581a0,(uint8_t)budget);
            if(budget<0)return SCR_OK;
            a[0]=a[1];a[1]=a[2];lc=0;
            if(e[a[0]].top!=(unsigned)y)return SCR_OK;
            left=sample(d,e+a[0],&lc);
        }
        right=sample(d,e+a[3],&rc);transitions=0;
        while(right<0) {
            if(transitions++==2u)return SCR_OK;
            --budget;state8(d,0x581a0,(uint8_t)budget);
            if(budget<0)return SCR_OK;
            a[3]=a[2];a[2]=a[1];rc=0;
            if(e[a[3]].top!=(unsigned)y)return SCR_OK;
            right=sample(d,e+a[3],&rc);
        }
        if(right<left && (d->track_rendering_enable&128u))return SCR_OK;
        --y;span(d,left,right,y,color);state16(d,0xd558,(uint16_t)y);
    }
    return SCR_OK;
}
scr_status scr_trackdraw_quad(scr_trackdraw *d,const uint32_t handles[4],unsigned color) {
    return simple_polygon(d,handles,color,0);
}
scr_status scr_trackdraw_triangle(scr_trackdraw *d,const uint32_t handles[3],unsigned color) {
    return simple_polygon(d,handles,color,1);
}
static int find_peak(peak *p,size_t count,size_t left,size_t right) {
    size_t i;int best=-1,height=-1;
    for(i=count;i>0u;--i) {
        size_t j=i-1u,r=p[j].right;
        int inside=left<=right?(r>=left && r<=right):(r>left || r<=right);
        if(inside && p[j].height>height){best=(int)j;height=p[j].height;}
    }
    if(best>=0)p[(size_t)best].height=-1;
    return best;
}
scr_status scr_trackdraw_polygon(scr_trackdraw *d,const uint32_t *handles,size_t count,
                                 size_t pivot,uint8_t orientation,unsigned color) {
    edge e[MAX_EDGES];peak p[MAX_EDGES];strip stack[MAX_EDGES],s;
    size_t i,previous=pivot,n=0,depth=0;unsigned direction=(orientation&64u)^64u;
    int selected,next=-1,next_y=-1;size_t next_left=0,next_right=0;unsigned steps=0;
    scr_status status=valid(d,color);if(status!=SCR_OK)return status;
    if(!handles || count<2u || count>MAX_EDGES || pivot>=count)return SCR_BAD_ARGUMENT;
    for(i=0;i<count;++i){status=get_edge(d,handles[i],e+i);if(status!=SCR_OK)return status;}
    for(i=1;i<=count;++i) {
        size_t current=(pivot+i)%count;int turn=0;
        if(e[current].top==e[current].bottom) {
            if(current==pivot && (orientation&64u))turn=1;
        } else if(e[current].top==e[previous].bottom)turn=1;
        else if(e[current].bottom==e[previous].top)direction=64u;
        else {direction^=64u;if(direction==0u)turn=2;}
        if(turn==1 && direction!=0u){direction^=64u;turn=2;}
        if(turn==2){p[n].height=(int)e[current].top;p[n].left=current;
            p[n].right=(current+count-1u)%count;++n;}
        previous=current;
    }
    if(n==0u)return SCR_OK;
    selected=find_peak(p,n,0,count-1u);
    if(selected<0)return SCR_OK;
    s.left=p[(size_t)selected].left;s.right=p[(size_t)selected].right;s.lc=0;s.rc=0;
    if(e[s.left].top!=e[s.right].top || e[s.left].top==0u)return SCR_OK;
    s.y=(int)e[s.left].top;
    next=find_peak(p,n,s.left,s.right);
    if(next>=0){next_y=(int)e[p[(size_t)next].left].top;next_left=p[(size_t)next].left;next_right=p[(size_t)next].right;}
    while(++steps<65536u) {
        int left,right;
        if(s.y==next_y) {
            if(depth>=MAX_EDGES)return SCR_BAD_ARGUMENT;
            stack[depth]=s;stack[depth].left=next_left;stack[depth].lc=0;++depth;
            s.right=next_right;s.rc=0;
            next=find_peak(p,n,s.left,s.right);next_y=-1;
            if(next>=0){next_y=(int)e[p[(size_t)next].left].top;next_left=p[(size_t)next].left;next_right=p[(size_t)next].right;}
            continue;
        }
        left=sample(d,e+s.left,&s.lc);
        while(left<0) {
            s.left=(s.left+1u)%count;s.lc=0;
            if(s.left==s.right)goto finished_strip;
            if(e[s.left].top!=(unsigned)s.y)return SCR_OK;
            left=sample(d,e+s.left,&s.lc);
        }
        right=sample(d,e+s.right,&s.rc);
        while(right<0) {
            s.right=(s.right+count-1u)%count;s.rc=0;
            if(s.left==s.right)goto finished_strip;
            if(e[s.right].top!=(unsigned)s.y)return SCR_OK;
            right=sample(d,e+s.right,&s.rc);
        }
        --s.y;span(d,left,right,s.y,color);
        if(s.y>0)continue;
finished_strip:
        if(depth==0u)return SCR_OK;
        s=stack[--depth];next=find_peak(p,n,s.left,s.right);next_y=-1;
        if(next>=0){next_y=(int)e[p[(size_t)next].left].top;next_left=p[(size_t)next].left;next_right=p[(size_t)next].right;}
    }
    return SCR_BAD_ARGUMENT;
}
scr_status scr_trackdraw_edge(scr_trackdraw *d,uint32_t handle,unsigned color) {
    edge e;size_t cursor=0;int x,y,next,direction,terminal=0;unsigned steps=0;
    scr_status status=valid(d,color);if(status!=SCR_OK)return status;
    status=get_edge(d,handle,&e);if(status!=SCR_OK)return status;
    if(e.bottom>=128u)return SCR_OK;
    x=(int)e.x0;y=(int)e.top-1;
    if(x==0 || x==256) {
        int boundary=x;if(x==256)x=255;
        for(;;) {
            next=sample(d,&e,&cursor);
            if(next==boundary){--y;continue;}
            if(next<0){++cursor;next=(int)e.x1;if(next==boundary)return SCR_OK;}
            break;
        }
    } else {next=sample(d,&e,&cursor);if(next<0){++cursor;next=(int)e.x1;}}
    if(y<0 || y>=128 || x<0 || x>=256)return SCR_OK;
    if(cursor>0u)--cursor;
    direction=e.x0<e.x1?1:-1;
    next=sample(d,&e,&cursor);
    if(next<0){terminal=1;next=(int)e.x1;}
    if(next==0)next=65535;
    while(++steps<65536u) {
        (void)scr_render_pixel(d->planar,d->planar_size,(unsigned)x+32u,(unsigned)y+16u,color);++d->pixels;
        if(next==x) {
            next=sample(d,&e,&cursor);
            if(next<0){if(terminal)return SCR_OK;terminal=1;next=(int)e.x1;}
            if(next==0)next=65535;
            if(--y<0)return SCR_OK;
            if(next==x)continue;
        }
        x+=direction;if(x<0 || x>=256)return SCR_OK;
    }
    return SCR_BAD_ARGUMENT;
}
static scr_status record(const scr_scene_source_queue *q,int offset,unsigned slot,uint32_t *out) {
    size_t pos;
    if(offset<0 || !q->records)return SCR_BAD_ARGUMENT;
    pos=(size_t)offset+slot;
    if(pos>q->records_size || q->records_size-pos<4u)return SCR_TRUNCATED;
    *out=be32(q->records+pos);return SCR_OK;
}
static scr_status add_constant(scr_trackdraw *d,uint32_t *list,size_t *begin,size_t *end,
                               int reverse,int x,int y0,int y1) {
    size_t rows,pos=d->edge_used,i;uint32_t handle;
    if(pos>10000u)return SCR_BAD_SIZE;
    if(y0<0 || y1<0 || y0>128 || y1>128)return SCR_BAD_ARGUMENT;
    if(y0<y1){int t=y0;y0=y1;y1=t;}rows=(size_t)(y0-y1);
    if(pos>d->edges_size || d->edges_size-pos<10u+rows*2u)return SCR_TRUNCATED;
    if(pos>0xffffffu-d->edge_base)return SCR_BAD_SIZE;
    handle=d->edge_base+(uint32_t)pos;
    put16(d->edges+pos,(uint16_t)y0);put16(d->edges+pos+2,(uint16_t)y1);
    put16(d->edges+pos+4,(uint16_t)x);put16(d->edges+pos+6,(uint16_t)x);
    for(i=0;i<rows;++i)put16(d->edges+pos+8u+i*2u,(uint16_t)x);
    put16(d->edges+pos+8u+rows*2u,0x8000u);d->edge_used+=10u+rows*2u;
    if(*end-*begin>=MAX_EDGES)return SCR_BAD_SIZE;
    if(reverse){if(*begin==0u)return SCR_BAD_SIZE;list[--*begin]=handle;}
    else {if(*end>=MAX_EDGES*2u)return SCR_BAD_SIZE;list[(*end)++]=handle;}
    return SCR_OK;
}
static int perimeter(int x,int y) {
    if(y==0)return x;
    if(x==256)return 256+y;
    if(y==128)return 640-x;
    return 768-y;
}
/* checkEdgeClippingRequired and its four clockwise perimeter helpers. */
static scr_status close_edges(scr_trackdraw *d,uint32_t *list,size_t *begin,size_t *end,
                               uint8_t flags_left,uint8_t flags_right,int rendering,int *failed) {
    edge a,b;int x,y,tx,ty,delta,reverse=0,saved,iteration=0,stage;
    scr_status status=get_edge(d,list[*end-1u],&a);if(status!=SCR_OK)return status;
    status=get_edge(d,list[*begin],&b);if(status!=SCR_OK)return status;
    if(flags_right&64u){x=(int)a.x0;y=(int)a.top;}else{x=(int)a.x1;y=(int)a.bottom;}
    if(flags_left&64u){tx=(int)b.x0;ty=(int)b.top;}else{tx=(int)b.x1;ty=(int)b.bottom;}
    delta=perimeter(tx,ty)-perimeter(x,y);
    if((delta<0 && -delta<384) || delta>=384) {
        int swap=1,off=d->game[0xd4d1];
        if(rendering==0){if(off==0)swap=0;}
        else if(off!=0 && (off^rendering)==0) {
            int center=s16(be16(d->game+0xd55a));if(center<0)center=-center;
            if(center>=197 && center<576) {
                if(rendering==2) {if((ty==0 || (tx==0 && ty<64)) && y>ty)swap=0;}
                else {if((y==0 || (x==256 && y<64)) && ty>y)swap=0;}
            }
        }
        if(swap){int t=x;x=tx;tx=t;t=y;y=ty;ty=t;reverse=1;}
    }
    saved=x;
    if(x==256)stage=0;else if(x==0)stage=2;else if(y==128)stage=1;else if(y==0)stage=3;
    else {*failed=1;return SCR_OK;}
    while(iteration<=2) {
        if(stage==0) {
            int finish=tx==256 && y<=ty;
            status=add_constant(d,list,begin,end,reverse,256,y,finish?ty:128);
            if(status==SCR_BAD_SIZE){*failed=1;return SCR_OK;}
            if(status!=SCR_OK)return status;
            if(finish)return SCR_OK;
            y=128;
        } else if(stage==1) {
            if(ty==128 && saved>=tx)return SCR_OK;
            saved=0;
        } else if(stage==2) {
            int finish=tx==0 && y>=ty;
            status=add_constant(d,list,begin,end,reverse,0,y,finish?ty:0);
            if(status==SCR_BAD_SIZE){*failed=1;return SCR_OK;}
            if(status!=SCR_OK)return status;
            if(finish)return SCR_OK;
            y=0;
        } else {
            if(ty==0 && saved<=tx)return SCR_OK;
            saved=256;
        }
        ++stage;if(stage==4){stage=0;++iteration;}
    }
    *failed=1;return SCR_OK;
}
static scr_status queue_fill(scr_trackdraw *d,scr_scene_source_queue *q,int kind) {
    uint32_t list[MAX_EDGES*2u],raw,common;size_t begin=MAX_EDGES,end=MAX_EDGES,pivot=MAX_EDGES;
    unsigned initial=kind==0?24u:(kind==1?16u:20u),append=kind==0?4u:(kind==1?0u:12u);
    unsigned prepend=kind==0?0u:(kind==1?8u:4u),color;
    uint8_t first_flags,left_flags,right_flags;int offset=(int)q->queue_offset,closure=0,failed=0;
    scr_status status;
    if(kind==0){d->game[0xd461]=0;d->game[0xd4d2]=128;}
restart:
    q->barrier_offset=(uint16_t)offset;
    status=record(q,offset,initial,&raw);if(status!=SCR_OK)goto exit;
    if((raw&0xffffffu)==0u) {
        if(kind==0)goto exit;
        do {offset-=32;if(offset<=(int)q->current_offset)goto exit;
            status=record(q,offset,initial,&raw);if(status!=SCR_OK)goto exit;
        } while((raw&0xffffffu)==0u);
        goto restart;
    }
    common=raw;first_flags=(uint8_t)(raw>>24);left_flags=first_flags;right_flags=first_flags^64u;
    list[end++]=raw&0xffffffu;
    if(kind==0) {
        color=(q->records[(size_t)offset+28u]&1u)?2u:1u;
        d->game[0xd461]=q->records[(size_t)offset+30u];
        if(d->game[0xd461]&32u)color=0;
    } else {
        color=(q->records[(size_t)offset+28u]&1u)?d->game[0x5aab2]:15u;
        if(d->game[0xd466])color=d->game[0x5aab3];
    }
    if(q->barrier_offset==32u)closure=1;
    while(!closure) {
        status=record(q,offset,append,&raw);if(status!=SCR_OK)goto exit;common&=raw;
        if((raw&0xffffffu)==0u)break;
        if(end-begin>=MAX_EDGES){status=SCR_BAD_SIZE;goto exit;}
        right_flags=(uint8_t)(raw>>24);list[end++]=raw&0xffffffu;
        status=record(q,offset,prepend,&raw);if(status!=SCR_OK)goto exit;common&=raw;
        if((raw&0xffffffu)==0u){--end;break;}
        if(end-begin>=MAX_EDGES || begin==0u){status=SCR_BAD_SIZE;goto exit;}
        left_flags=(uint8_t)(raw>>24);list[--begin]=raw&0xffffffu;
        offset-=32;if(offset==(int)q->current_offset)goto finish;
        if(offset==32){closure=1;break;}
    }
    if(!closure && offset==(int)q->queue_offset)goto exit;
finish:
    if(closure) {
        status=record(q,offset,append,&raw);if(status!=SCR_OK)goto exit;common&=raw;
        if(raw&0xffffffu){if(end-begin>=MAX_EDGES){status=SCR_BAD_SIZE;goto exit;}
            right_flags=(uint8_t)(raw>>24);list[end++]=raw&0xffffffu;}
        status=record(q,offset,prepend,&raw);if(status!=SCR_OK)goto exit;common&=raw;
        if(raw&0xffffffu){if(end-begin>=MAX_EDGES || begin==0u){status=SCR_BAD_SIZE;goto exit;}
            left_flags=(uint8_t)(raw>>24);list[--begin]=raw&0xffffffu;}
        status=close_edges(d,list,&begin,&end,left_flags,right_flags,kind==0?0:(kind==1?128:2),&failed);
        if(status!=SCR_OK || failed)goto exit;
    } else {
        status=record(q,offset,initial,&raw);if(status!=SCR_OK)goto exit;common&=raw;
        if((raw&0xffffffu)==0u)goto exit;
        if(end-begin>=MAX_EDGES){status=SCR_BAD_SIZE;goto exit;}list[end++]=raw&0xffffffu;
    }
    if((common&0x0f000000u)==0u)status=scr_trackdraw_polygon(d,list+begin,end-begin,pivot-begin,first_flags,color);
exit:
    if(kind==0) {
        d->game[0xd4d2]=0;
        if(status==SCR_OK && (d->game[0xd461]&1u)) {
            status=record(q,(int)q->queue_offset,24u,&raw);
            if(status==SCR_OK && (raw&0xffffffu))status=scr_trackdraw_edge(d,raw,15);
        }
    }
    return status;
}
scr_status scr_trackdraw_queue(scr_scene_source_queue *q,scr_scene_draw_operation operation,void *user) {
    scr_trackdraw *d=(scr_trackdraw *)user;uint32_t handles[4],raw,common=0xffffffffu;
    unsigned i,slot=0;int offset;unsigned color;scr_status status=valid(d,0);
    if(status!=SCR_OK)return status;
    if(!q || !q->records || !d->game)return SCR_BAD_ARGUMENT;
    if(d->game_size<SCR_DATA_SIZE)return SCR_BAD_SIZE;
    if(q->queue_offset%32u || q->current_offset%32u || q->queue_offset<q->current_offset)return SCR_BAD_ARGUMENT;
    if((size_t)q->queue_offset>q->records_size || q->records_size-(size_t)q->queue_offset<32u)return SCR_TRUNCATED;
    d->track_rendering_enable=d->game[0xd438];
    if(operation==SCR_SCENE_TRACK_SURFACE)return queue_fill(d,q,0);
    if(operation==SCR_SCENE_RIGHT_BARRIER)return queue_fill(d,q,1);
    if(operation==SCR_SCENE_LEFT_BARRIER)return queue_fill(d,q,2);
    if(operation==SCR_SCENE_LEFT_SIDE_PANEL || operation==SCR_SCENE_RIGHT_SIDE_PANEL) {
        static const int offsets[2][4]={{12,-12,4,20},{8,16,0,-16}};
        unsigned side=operation==SCR_SCENE_RIGHT_SIDE_PANEL?1u:0u;
        for(i=0;i<4u;++i){status=record(q,(int)q->queue_offset+offsets[side][i],0,&raw);
            if(status!=SCR_OK)return status;
            if((raw&0xffffffu)==0u)return SCR_OK;
            common&=raw;handles[i]=raw;}
        if(common&0x0f000000u)return SCR_OK;
        if((size_t)q->queue_offset+28u>=q->records_size)return SCR_TRUNCATED;
        color=(q->records[(size_t)q->queue_offset+28u]&1u)?d->game[0x5aab2]:15u;
        return scr_trackdraw_quad(d,handles,color);
    }
    if(operation==SCR_SCENE_RIGHT_BARRIER_EDGES)slot=16;
    else if(operation==SCR_SCENE_LEFT_BARRIER_EDGES)slot=20;
    else if(operation==SCR_SCENE_LEFT_ROAD_EDGE)slot=0;
    else if(operation==SCR_SCENE_RIGHT_ROAD_EDGE)slot=4;
    else return SCR_BAD_ARGUMENT;
    for(offset=(int)q->queue_offset;offset!=(int)q->current_offset;offset-=32) {
        if((size_t)offset+29u>=q->records_size)return SCR_TRUNCATED;
        color=q->records[(size_t)offset+29u];if(color&128u)continue;
        if(slot>=16u){if(color==3u)continue;color=d->game[0x5aab3];}
        status=record(q,offset,slot,&raw);if(status!=SCR_OK)return status;
        if(raw&0xffffffu){status=scr_trackdraw_edge(d,raw,color);if(status!=SCR_OK)return status;}
    }
    return SCR_OK;
}
