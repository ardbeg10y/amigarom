/* Contact translations from StuntCarRacer.s, Vesuri/stuntcarracer tag1.1.
 * Guest pointers are resolved by scr_track, never cast to native pointers.
 */
#include "scr_contact.h"

enum {
    FORWARD_BASE=0xd410, TEMP_LONG=0xd418, TEMP3=0xd41a,
    PLAYER_SEGMENT=0xd41c, OUT_OF_BOUNDS=0xd465,
    ORIENTATION_PRIMARY=0xd47b, MOVEMENT=0xd47e, CURRENT_SEGMENT=0xd485,
    SEGMENT_LIMIT=0xd497, MAX_SEGMENT_INDEX=0xd498, RENDER_ORDER=0xd49a,
    PLAYER_LATERAL=0xd4a1, DATA_INDEX=0xd4a3,
    ORIENTATION_ALTERNATE=0xd4d9, BOUNCE_PHASE=0xd4da, WHEEL_BASE=0xd4dd,
    WHEEL_OFFSET=0xd4f9, CONTROL_POINTS=0xd502, LATERAL_OUT=0xd522,
    REVERSE=0xd532, FORWARD=0xd540, BLEND=0xd541, LATERAL=0xd54d,
    LATERAL_ROAD=0xd55c, WHEEL_SPEED=0xd560, HEIGHTS=0xd5a4,
    ANGLE_X=0xd5e4, CORNER_X=0xd602, CORNER_Y=0xd608,
    CLAMPED_SUSPENSION=0xd614, LOCAL_Z_SPEED=0xd630, SPEED_MAGNITUDE=0xd65c,
    SINE=0xe342, TRACK_SEGMENTS=0xe31a,
    GRAPHICS=0x5ba6c, SPRITE_PENDING=0x5b841
};
enum {
    VIEW_X=0xd404, VIEW_Y=0xd406, SUBGRID_X=0xd407, SUBGRID_Z=0xd409,
    TEMP2=0xd419, BASE_X=0xd422, GRID_X_LOW=0xd423, BASE_Y=0xd426,
    GRID_Z_LOW=0xd427, GRID_X_HIGH=0xd42e, GRID_Z_HIGH=0xd432,
    RESTART=0xd441, STEERING=0xd44d, COMPLETE=0xd475, TYPE=0xd486,
    OFF_TRACK=0xd49c, OFF_ROAD=0xd4d1, SIDE=0xd4e1,
    HEIGHT_DIFFERENCE=0xd4f2, TEMP_WORD1=0xd4f6, TEMP_WORD2=0xd4f8,
    HEIGHT_BASELINE=0xd4fa, CURVE_ANGLE=0xd51c, YAW_PERSPECTIVE=0xd52e,
    CAMERA_ROTATION=0xd530, DEPTH=0xd536, INVERSION=0xd544, SLOPE=0xd54a,
    CENTER_OFFSET=0xd55a, GEOMETRY=0xd5bc,
    ROTATED_X=0xd5cc, CAR_HEIGHT=0xd5d0, ROTATED_Z=0xd5d4,
    WORLD_X=0xd5d8, WORLD_Y=0xd5dc, WORLD_Z=0xd5e0, ANGLE_Y=0xd5e6,
    AVERAGE_WHEEL=0xd638, TARGET_ANGLE=0xd65a,
    DEBRIS_Y=0xdcc0, COORDINATES=0xde88,
    RECIPROCAL=0xe546, ARCTAN=0xf546, PROPERTIES=0xdeec,
    PERSPECTIVE_PARAMETERS=0x4dfb8, GRID_TRANSFORM_X=0x577c0, GRID_TRANSFORM_Y=0x577c2
};
static uint16_t r16(const uint8_t *g, size_t p) {
    return (uint16_t)(((unsigned)g[p] << 8) | g[p+1]);
}
static uint32_t r32(const uint8_t *g, size_t p) {
    return ((uint32_t)r16(g,p) << 16) | r16(g,p+2);
}
static void w16(uint8_t *g, size_t p, uint16_t v) {
    g[p]=(uint8_t)(v>>8); g[p+1]=(uint8_t)v;
}
static void w32(uint8_t *g, size_t p, uint32_t v) {
    w16(g,p,(uint16_t)(v>>16)); w16(g,p+2,(uint16_t)v);
}
static int32_t s8(uint8_t v) {return v<128u ? v : (int32_t)v-256;}
static int32_t s16(uint16_t v) {return v<32768u ? v : (int32_t)v-65536;}
static int64_t s32(uint32_t v) {return v<UINT32_C(0x80000000) ? v : (int64_t)v-INT64_C(4294967296);}
static uint16_t add16(uint16_t a, uint16_t b) {return (uint16_t)((unsigned)a+b);}
static uint16_t sub16(uint16_t a, uint16_t b) {return (uint16_t)((unsigned)a-b);}
static uint16_t neg16(uint16_t a) {return sub16(0,a);}
static uint16_t asr16(uint16_t a,unsigned n) {
    uint32_t wide=a;
    if(a&0x8000u)wide|=UINT32_C(0xffff0000);
    return (uint16_t)(wide>>n);
}
static uint32_t asr32(uint32_t a,unsigned n) {
    return (a>>n)|((a&UINT32_C(0x80000000)) ? UINT32_MAX<<(32u-n) : 0u);
}
static uint16_t q15(uint16_t a,uint16_t b) {
    uint32_t product=(uint32_t)(s16(a)*s16(b));
    return (uint16_t)((product<<1)>>16);
}

static void wheel_speed(uint8_t *g) {
    uint16_t speed=r16(g,LOCAL_Z_SPEED);
    if(speed&0x8000u)speed=neg16(speed);
    w16(g,SPEED_MAGNITUDE,speed);
    if(!g[MOVEMENT]) {
        uint16_t old=r16(g,WHEEL_SPEED);
        w16(g,WHEEL_SPEED,sub16(old,(uint16_t)(old>>5)));
    } else if(s16(speed)<0x800)w16(g,WHEEL_SPEED,(uint16_t)((unsigned)speed<<3));
    else {
        uint16_t doubled=(uint16_t)((unsigned)speed<<1);
        uint32_t result=(uint32_t)doubled+0x3000u;
        w16(g,WHEEL_SPEED,result>65535u ? 0xff00u : (uint16_t)result);
    }
}

static void bilinear(uint8_t *g) {
    uint16_t p1=r16(g,CONTROL_POINTS),p2=r16(g,CONTROL_POINTS+2),
             p3=r16(g,CONTROL_POINTS+4),p4=r16(g,CONTROL_POINTS+6);
    uint32_t first=(uint32_t)(s16(sub16(p2,p1))*(int32_t)g[LATERAL])+
                   ((uint32_t)s16(p1)<<8);
    uint32_t second=(uint32_t)(s16(sub16(p4,p3))*(int32_t)g[LATERAL])+
                    ((uint32_t)s16(p3)<<8);
    uint32_t delta=second-first;
    uint32_t magnitude=(delta&UINT32_C(0x80000000)) ? 0u-delta : delta;
    uint32_t scaled;
    int reduce=s32(magnitude)>=0x8000;
    uint16_t low;
    if(reduce)delta=asr32(delta,3);
    low=(uint16_t)delta;
    if(low&0x8000u) {
        scaled=(uint32_t)neg16(low)*g[BLEND];
        scaled&=UINT32_C(0xffffff00); /* source clears product's low byte */
        scaled=0u-scaled;
    } else scaled=(uint32_t)low*g[BLEND];
    if(reduce)scaled<<=3;
    w32(g,TEMP_LONG,asr32(scaled,8)+first);
}

static void lateral_bounce(uint8_t *g) {
    uint16_t raw=r16(g,LATERAL_OUT),distance;
    uint32_t reduced;
    if(raw&0x8000u)distance=neg16(raw);
    else {
        distance=sub16(0x180u,raw);
        if(distance&0x8000u)distance=neg16(distance);
    }
    reduced=r32(g,TEMP_LONG)-((uint32_t)(distance&0xffu)<<4)-0x100u;
    if(s16(distance)<=0x30 && s32(reduced)>=0x1000) {
        g[BOUNCE_PHASE]=(uint8_t)(((g[REVERSE]^g[LATERAL_OUT])&0x80u) ? 0x80u:0x40u);
        w32(g,TEMP_LONG,reduced);
    } else {
        w32(g,TEMP_LONG,0x1000u);
        g[RENDER_ORDER]=(uint8_t)((g[RENDER_ORDER]>>1)|0x80u);
    }
}

static void store_wheel_height(uint8_t *g,unsigned wheel_offset) {
    size_t address=HEIGHTS+wheel_offset*2u;
    int out=(g[OUT_OF_BOUNDS]&0x80u)!=0;
    uint8_t pitch=g[ANGLE_X];
    g[OUT_OF_BOUNDS]&=0x7fu;
    if(out)lateral_bounce(g);
    if(pitch&0x80u)pitch=(uint8_t)(0u-pitch);
    if(s8(g[SPEED_MAGNITUDE])>=10 || s8(pitch)>5)w32(g,address,r32(g,TEMP_LONG));
    else {
        /* ADD.L then ROXR.L incorporates unsigned addition carry. */
        uint64_t sum=(uint64_t)r32(g,address)+r32(g,TEMP_LONG);
        w32(g,address,(uint32_t)(sum>>1));
    }
}

static void suspension_graphics(uint8_t *g) {
    unsigned wheel;
    for(wheel=0;wheel<2;++wheel) {
        uint16_t value=add16(r16(g,CLAMPED_SUSPENSION+wheel*2u),0x100u);
        uint16_t sine,rotated;
        uint8_t height,phase=g[BOUNCE_PHASE];
        unsigned row=wheel ? 0u:0x30u,j;
        size_t alternate;
        if(value&0x8000u)value=0;
        if(value>=0x800u)value=0x7ffu;
        value=(uint16_t)(value>>3);
        value=(uint16_t)((value^0xffu)<<1);
        sine=r16(g,(size_t)SINE+value);
        rotated=(uint16_t)(((unsigned)sine<<5)|(sine>>11));
        height=(uint8_t)((uint8_t)~(rotated&0x1fu)+g[WHEEL_BASE]);
        g[BOUNCE_PHASE]=(uint8_t)((unsigned)phase<<1);
        if((phase&0x80u)||height>=0xbau)height=0xb9u;
        if(height<0x97u)height=0x97u;
        height=(uint8_t)(height-0x32u);
        alternate=GRAPHICS+0x250u+(height<0x7eu ? 0x60u:0u);
        for(j=0;j<3;++j,row+=16u) {
            w16(g,GRAPHICS+row+10u,height);
            w16(g,alternate+row+10u,height);
            w16(g,GRAPHICS+row+6u,(uint16_t)(0x9eu-height));
        }
    }
    g[SPRITE_PENDING]=0x80;
}

static void camera_transform(uint8_t *g) {
    uint16_t rotation=(uint16_t)(add16(r16(g,ANGLE_Y),0x2000u)&0xc000u);
    uint16_t word,height,grid;
    uint32_t x,z,value;
    uint8_t quadrant=(uint8_t)(rotation>>8);
    w16(g,CAMERA_ROTATION,rotation);
    g[TEMP2]=quadrant;
    if(!r16(g,WORLD_X+2))w16(g,WORLD_X+2,1);
    x=r32(g,WORLD_X);
    word=(uint16_t)((x<<1)>>16);
    g[SUBGRID_X]=(uint8_t)word;g[VIEW_X]=(uint8_t)(word>>8);
    if(!r16(g,WORLD_Z+2))w16(g,WORLD_Z+2,1);
    z=r32(g,WORLD_Z);
    word=(uint16_t)((z<<1)>>16);
    g[SUBGRID_Z]=(uint8_t)word;g[VIEW_Y]=(uint8_t)(word>>8);
    switch(quadrant) {
    case 0:w32(g,ROTATED_X,x);w32(g,ROTATED_Z,z);break;
    case 0x40:w32(g,ROTATED_X,UINT32_C(0x08000000)-z);w32(g,ROTATED_Z,x);break;
    case 0x80:w32(g,ROTATED_X,UINT32_C(0x08000000)-x);w32(g,ROTATED_Z,UINT32_C(0x08000000)-z);break;
    default:w32(g,ROTATED_X,z);w32(g,ROTATED_Z,UINT32_C(0x08000000)-x);break;
    }
    height=(uint16_t)(r32(g,WORLD_Y)>>11);
    w16(g,CAR_HEIGHT,height);
    word=r16(g,AVERAGE_WHEEL);
    if(word>=0x500u)word=add16((uint16_t)((unsigned)word<<1),0x280u);
    else word=add16(word,0x780u);
    if(r16(g,ANGLE_X)&0x8000u)word=sub16(word,asr16(r16(g,ANGLE_X),1));
    w16(g,HEIGHT_BASELINE,add16(asr16(word,4),height));
    value=r32(g,ROTATED_X);
    grid=neg16((uint16_t)((value>>12)&0x7ffu));
    g[GRID_X_LOW]=(uint8_t)grid;g[GRID_X_HIGH]=(uint8_t)(grid>>8);
    value=r32(g,ROTATED_Z);
    grid=neg16((uint16_t)((value>>12)&0x7ffu));
    g[GRID_Z_LOW]=(uint8_t)grid;g[GRID_Z_HIGH]=(uint8_t)(grid>>8);
    w16(g,YAW_PERSPECTIVE,sub16((uint16_t)(add16(r16(g,ANGLE_Y),0x2000u)&0x3ffeu),0x2000u));
}

static void road_boundaries(scr_physics *physics) {
    uint8_t *g=physics->data;
    uint16_t offset=sub16(r16(g,LATERAL_ROAD),0xc0u),distance;
    unsigned i;
    g[OFF_ROAD]=0;
    if(g[REVERSE]&0x80u)offset=neg16(offset);
    w16(g,CENTER_OFFSET,offset);
    distance=(offset&0x8000u) ? neg16(offset):offset;
    if(s16(distance)>=0xc0)g[OFF_ROAD]=(uint8_t)((offset&0x8000u) ? 0x80u:2u);
    if(s16(distance)>=0x100) {
        if(!(g[OFF_TRACK]&0x80u)) {
            g[OFF_TRACK]=0x80;g[SIDE]=g[CENTER_OFFSET];
            g[RESTART]=(uint8_t)(16u*physics->frame_multiplier);
            for(i=0;i<64u;i+=2u)w16(g,DEBRIS_Y+i,0xd4u);
        }
    } else if(!(g[OFF_TRACK]&0x40u)) {
        g[OFF_TRACK]=0;g[COMPLETE]=0;
    }
}

static void camera_lateral_offset(uint8_t *g) {
    unsigned pass;
    for(pass=0;pass<2;++pass) {
        uint16_t component=r16(g,0xdb30u+(pass ? 6u:4u));
        uint16_t scale;
        uint32_t displacement;
        if(!pass)component=neg16(component);
        g[0xd4bb]=g[SIDE];
        g[TEMP3]=0xa0;
        scale=(g[0xd4bb]&0x80u) ? 0xb000u:0x5000u;
        displacement=(uint32_t)s16(q15(component,scale))<<6;
        w32(g,pass ? WORLD_X:WORLD_Z,r32(g,pass ? WORLD_X:WORLD_Z)+displacement);
    }
}

scr_status scr_contact_run(scr_physics *physics,scr_contact_operation operation) {
    uint8_t *g;
    if(!physics||!physics->data)return SCR_BAD_ARGUMENT;
    if(physics->size<SCR_DATA_SIZE)return SCR_BAD_SIZE;
    g=physics->data;
    switch(operation) {
    case SCR_CONTACT_WHEEL_SPEED:wheel_speed(g);break;
    case SCR_CONTACT_BILINEAR:bilinear(g);break;
    case SCR_CONTACT_SUSPENSION_GRAPHICS:suspension_graphics(g);break;
    case SCR_CONTACT_LATERAL_BOUNCE:lateral_bounce(g);break;
    case SCR_CONTACT_CAMERA_TRANSFORM:camera_transform(g);break;
    case SCR_CONTACT_ROAD_BOUNDARIES:
        if(physics->frame_multiplier!=6&&physics->frame_multiplier!=7)return SCR_BAD_ARGUMENT;
        road_boundaries(physics);break;
    case SCR_CONTACT_CAMERA_LATERAL_OFFSET:camera_lateral_offset(g);break;
    default:return SCR_BAD_ARGUMENT;
    }
    return SCR_OK;
}

static scr_status transition(scr_track_context *track) {
    uint8_t *g=track->data;
    uint8_t segment;
    int previous=((g[FORWARD]^g[REVERSE])&0x80u)!=0;
    scr_status status=scr_track_advance(track,previous,&segment);
    if(status!=SCR_OK)return status;
    status=scr_track_load_segment(track,segment);
    if(status!=SCR_OK)return status;
    /* After a retreat, forward geometry starts at the far end; after an
     * advance, reversed geometry does. The source handles at most one boundary.
     */
    if(previous ? !(g[REVERSE]&0x80u) : (g[REVERSE]&0x80u)) {
        g[DATA_INDEX]=(uint8_t)(g[SEGMENT_LIMIT]-4u);
        if(g[FORWARD]&0x80u)return SCR_OK;
    } else {
        g[DATA_INDEX]=0;
        if(!(g[FORWARD]&0x80u))return SCR_OK;
    }
    g[BLEND]=(uint8_t)(0u-g[BLEND]);
    if(!g[BLEND])g[BLEND]=0xff;
    g[LATERAL]=(uint8_t)(0u-g[LATERAL]);
    if(!g[LATERAL])g[LATERAL]=0xff;
    return SCR_OK;
}

scr_status scr_contact_update_heights(scr_track_context *track) {
    uint8_t *g;
    int wheel;
    scr_status status;
    if(!track||!track->data)return SCR_BAD_ARGUMENT;
    if(track->size<SCR_DATA_SIZE)return SCR_BAD_SIZE;
    g=track->data;
    if(!g[TRACK_SEGMENTS]||g[TRACK_SEGMENTS]>SCR_MAX_SEGMENTS||g[PLAYER_SEGMENT]>=g[TRACK_SEGMENTS])
        return SCR_BAD_TRACK;
    g[CURRENT_SEGMENT]=g[PLAYER_SEGMENT];
    status=scr_track_load_segment(track,g[PLAYER_SEGMENT]);
    if(status!=SCR_OK)return status;
    g[RENDER_ORDER]=0;
    for(wheel=4;wheel>=0;wheel-=2) {
        uint16_t lateral,forward,scale;
        uint8_t point;
        unsigned i;
        g[WHEEL_OFFSET]=(uint8_t)wheel;
        if(g[PLAYER_SEGMENT]!=g[CURRENT_SEGMENT]) {
            g[CURRENT_SEGMENT]=g[PLAYER_SEGMENT];
            status=scr_track_load_segment(track,g[PLAYER_SEGMENT]);
            if(status!=SCR_OK)return status;
        }
        g[TEMP3]=g[ORIENTATION_PRIMARY];
        lateral=add16(asr16(r16(g,CORNER_X+(unsigned)wheel),4),r16(g,LATERAL_ROAD));
        if(lateral>=0x180u) {
            g[OUT_OF_BOUNDS]|=0x80u;
            w16(g,LATERAL_OUT,lateral);
            lateral=(lateral&0x8000u) ? 0u:0xffu;
        } else {
            if(lateral&0x8000u)lateral=neg16(lateral);
            scale=(uint16_t)(((unsigned)g[TEMP3]<<7)&0x7fffu);
            lateral=q15(lateral,scale);
            if(s16(lateral)>=0x100)lateral=(uint16_t)((lateral&0xff00u)|0xffu);
        }
        g[LATERAL]=(uint8_t)lateral;
        if(g[REVERSE]&0x80u)lateral=(uint16_t)(lateral^0xffu);
        if(wheel==4)g[PLAYER_LATERAL]=(uint8_t)lateral;
        g[TEMP3]=g[ORIENTATION_ALTERNATE];
        scale=(uint16_t)(((unsigned)g[TEMP3]<<7)&0x7fffu);
        forward=q15(asr16(r16(g,CORNER_Y+(unsigned)wheel),3),scale);
        forward=add16(forward,r16(g,FORWARD_BASE));
        w16(g,FORWARD,forward);
        g[DATA_INDEX]=(uint8_t)((unsigned)g[FORWARD]<<1);
        if((g[DATA_INDEX]&0x80u)||s8(g[DATA_INDEX])>=s8(g[MAX_SEGMENT_INDEX])) {
            status=transition(track);
            if(status!=SCR_OK)return status;
        }
        point=(g[REVERSE]&0x80u) ?
              (uint8_t)((unsigned)g[SEGMENT_LIMIT]-g[DATA_INDEX]-4u):g[DATA_INDEX];
        for(i=0;i<4;++i) {
            uint16_t height;
            unsigned target=(g[REVERSE]&0x80u) ? 3u-i:i;
            status=scr_track_get_point(track,point,&height);
            if(status!=SCR_OK)return status;
            w16(g,CONTROL_POINTS+target*2u,height);
            point=(uint8_t)(point+1u);
        }
        bilinear(g);
        store_wheel_height(g,(unsigned)wheel);
    }
    return SCR_OK;
}

static uint16_t little_word(const uint8_t *p) {
    return (uint16_t)(((unsigned)p[1]<<8)|p[0]);
}

static void transform_segment(uint8_t *g,uint8_t segment) {
    uint8_t coordinate=g[COORDINATES+segment];
    uint8_t x=(uint8_t)((coordinate&15u)-g[VIEW_X]);
    uint8_t y=(uint8_t)((coordinate>>4)-g[VIEW_Y]);
    uint8_t temporary;
    switch(g[CAMERA_ROTATION]&0xc0u) {
    case 0:break;
    case 0x40:temporary=x;x=(uint8_t)(0u-y);y=temporary;break;
    case 0x80:x=(uint8_t)(0u-x);y=(uint8_t)(0u-y);break;
    default:temporary=x;x=y;y=(uint8_t)(0u-temporary);break;
    }
    g[GRID_TRANSFORM_X]=x;g[GRID_TRANSFORM_Y]=y;
    g[BASE_X]=(uint8_t)(((unsigned)x<<3)+g[GRID_X_HIGH]);
    g[BASE_Y]=(uint8_t)(((unsigned)y<<3)+g[GRID_Z_HIGH]);
}

static void direction_transform(uint8_t *g) {
    uint16_t x=r16(g,BASE_X),y=r16(g,BASE_Y),first,second;
    switch(g[HEIGHT_DIFFERENCE]&0xc0u) {
    case 0:first=neg16(x);second=neg16(y);break;
    case 0x40:first=neg16(y);second=add16(0x800u,x);break;
    case 0x80:first=add16(0x800u,x);second=add16(0x800u,y);break;
    default:first=add16(0x800u,y);second=neg16(x);break;
    }
    w16(g,TEMP_WORD1,first);w16(g,TEMP_WORD2,second);
}

static void curved_transform(uint8_t *g,const uint8_t *definition) {
    uint16_t x=r16(g,BASE_X),y=r16(g,BASE_Y);
    uint16_t first=little_word(definition+2),second=little_word(definition+4);
    switch(g[HEIGHT_DIFFERENCE]&0xc0u) {
    case 0:first=add16(x,first);second=add16(y,second);break;
    case 0x40:{uint16_t original_first=first;first=add16(sub16(x,second),0x800u);second=add16(y,original_first);break;}
    case 0x80:first=add16(sub16(x,first),0x800u);second=add16(sub16(y,second),0x800u);break;
    default:{uint16_t original_first=first;first=add16(x,second);second=add16(sub16(y,original_first),0x800u);break;}
    }
    w16(g,TEMP_WORD1,first);w16(g,TEMP_WORD2,second);
}

static scr_status division_and_magnitude(const uint8_t *g,uint16_t x,uint16_t y,
                                         uint16_t *angle,uint16_t *magnitude) {
    uint16_t ax=(x&0x8000u) ? neg16(x):x;
    uint16_t ay=(y&0x8000u) ? neg16(y):y;
    uint16_t ratio,lookup,minor,major;
    uint32_t quotient;
    int y_larger=s16(ay)>s16(ax);
    if(ax==ay){ratio=0xffffu;lookup=0x2000u;}
    else {
        uint16_t divisor=y_larger ? ay:ax;
        uint16_t numerator=y_larger ? ax:ay;
        if(!divisor)return SCR_BAD_TRACK; /* source would take divide-by-zero */
        quotient=((uint32_t)numerator<<16)/divisor;
        /* DIVU overflow leaves the swapped/cleared register unchanged. */
        ratio=quotient>65535u ? 0u:(uint16_t)quotient;
        lookup=r16(g,RECIPROCAL+((ratio>>4)&0xfffeu));
    }
    if(ax!=ay&&!y_larger) {
        if(!((x^y)&0x8000u))lookup=neg16(lookup);
        *angle=add16(lookup,(x&0x8000u) ? 0xc000u:0x4000u);
    } else {
        if((x^y)&0x8000u)lookup=neg16(lookup);
        *angle=add16(lookup,(y&0x8000u) ? 0x8000u:0u);
    }
    if(s16(ay)>=s16(ax)){minor=ax;major=ay;}else{minor=ay;major=ax;}
    lookup=r16(g,ARCTAN+((ratio>>4)&0xfffeu));
    *magnitude=add16((uint16_t)(((uint32_t)lookup*minor)>>16),major);
    return SCR_OK;
}

static uint32_t square(uint16_t v){int32_t value=s16(v);return(uint32_t)(value*value);}

static void perspective_adjustment(uint8_t *g) {
    uint32_t sum=square(r16(g,TEMP_WORD1))+square(r16(g,TEMP_WORD2))-square(r16(g,DEPTH));
    uint16_t low=(uint16_t)(sum>>8),scale;
    g[TEMP3]=g[PERSPECTIVE_PARAMETERS+g[TYPE]];
    scale=(uint16_t)(((unsigned)g[TEMP3]<<7)&0x7fffu);
    w16(g,DEPTH,add16(r16(g,DEPTH),asr16(q15(low,scale),4)));
}

scr_status scr_contact_apply_geometry(scr_track_context *track) {
    uint8_t *g;
    unsigned attempts;
    if(!track||!track->data)return SCR_BAD_ARGUMENT;
    if(track->size<SCR_DATA_SIZE)return SCR_BAD_SIZE;
    g=track->data;
    for(attempts=0;attempts<SCR_MAX_SEGMENTS;++attempts) {
        size_t offset;
        const uint8_t *definition;
        uint16_t value;
        scr_status status=scr_track_load_segment(track,g[CURRENT_SEGMENT]);
        if(status!=SCR_OK)return status;
        value=r16(g,GEOMETRY);
        value=(uint16_t)(((unsigned)value<<8)|(value>>8));
        offset=(size_t)track->geometry_base+((value-0xb100u)&0xffffu);
        if(offset>track->size||track->size-offset<11u)return SCR_BAD_TRACK;
        definition=g+offset;
        transform_segment(g,g[CURRENT_SEGMENT]);
        w16(g,HEIGHT_DIFFERENCE,sub16(r16(g,CAMERA_ROTATION),r16(g,SLOPE)));
        if(!(g[STEERING]&0x80u)) {
            direction_transform(g);
            if(!(g[STEERING]&0x40u)) {
                w16(g,LATERAL_ROAD,sub16(r16(g,TEMP_WORD1),little_word(definition+2)));
                w16(g,FORWARD_BASE,r16(g,TEMP_WORD2));
                w16(g,TARGET_ANGLE,r16(g,SLOPE));
            } else {
                g[TEMP3]=0xb5;
                value=q15(sub16(r16(g,TEMP_WORD1),r16(g,TEMP_WORD2)),
                          (uint16_t)(((unsigned)g[TEMP3]<<7)&0x7fffu));
                w16(g,LATERAL_ROAD,sub16(value,little_word(definition+2)));
                g[TEMP3]=definition[7];
                value=q15(add16(r16(g,TEMP_WORD1),r16(g,TEMP_WORD2)),
                          (uint16_t)(((unsigned)g[TEMP3]<<7)&0x7fffu));
                w16(g,FORWARD_BASE,value);
                w16(g,TARGET_ANGLE,add16(little_word(definition+4),r16(g,SLOPE)));
            }
            return SCR_OK;
        } else {
            uint16_t angle,magnitude,delta;
            uint8_t shift,subsegment;
            curved_transform(g,definition);
            status=division_and_magnitude(g,r16(g,TEMP_WORD1),r16(g,TEMP_WORD2),&angle,&magnitude);
            if(status!=SCR_OK)return status;
            w16(g,DEPTH,magnitude);
            value=add16(angle,r16(g,CAMERA_ROTATION));
            /* Source adds or subtracts 0x8000 according to sign; both have
             * this identical wrapping word result.
             */
            value=(uint16_t)(value^0x8000u);
            w16(g,CURVE_ANGLE,value);
            w16(g,TARGET_ANGLE,sub16(add16(value,0x4000u),r16(g,INVERSION)));
            shift=(uint8_t)(g[STEERING]&3u);
            delta=sub16(value,(uint16_t)((unsigned)little_word(definition+6)<<6));
            delta=sub16(delta,r16(g,SLOPE));
            if(delta&0x8000u)delta=neg16(delta);
            g[TEMP3]=definition[8];
            value=q15(delta,(uint16_t)(((unsigned)g[TEMP3]<<7)&0x7fffu));
            if(shift>1u)value=(uint16_t)((unsigned)value<<(shift-1u));
            else value=(uint16_t)(value>>(1u-shift));
            w16(g,FORWARD_BASE,value);
            subsegment=(uint8_t)((value>>7)+2u);
            if(s8(subsegment)>=s8(g[SEGMENT_LIMIT])&&(g[TYPE]==1u||g[TYPE]==3u)) {
                uint8_t previous=g[CURRENT_SEGMENT],next;
                g[TEMP2]=previous;
                status=scr_track_advance(track,g[REVERSE]!=0,&next);
                if(status!=SCR_OK)return status;
                if((g[PROPERTIES+next]&15u)==4u)continue;
                g[CURRENT_SEGMENT]=previous;
            }
            perspective_adjustment(g);
            value=sub16(little_word(definition+9),r16(g,DEPTH));
            if(g[INVERSION]&0x80u)value=neg16(value);
            w16(g,LATERAL_ROAD,value);
            return SCR_OK;
        }
    }
    return SCR_BAD_TRACK; /* Bound malformed cyclic transition data. */
}

enum {
    GRIND_ID=0xc60, GRIND_PERIOD=0xcfe2, GROUND_PERIOD=0xd032,
    PARTICLE_COUNT=0xd4a7, FRAME_COUNTER=0xd4ac, IMPACT_LEVEL=0xd4d7,
    TEMP5=0xd4e4, LIFT_VELOCITY=0xd4e9, CHAIN_Y=0xd4ea,
    PARTICLE_X=0xdc80, PARTICLE_VX=0xdd00, NETWORK_MODE=0x4953c,
    DUST_OFFSETS=0x5289c, DUST_ANIMATION=0x528ac, GRIND_COOLDOWN=0x539b7,
    CHAIN_PARAMS=0x5bba6
};

static void event(scr_contact_events *events,unsigned kind,unsigned value,uint16_t x,uint16_t y) {
    scr_contact_event *next=&events->command[events->count++];
    next->kind=(uint8_t)kind;next->value=(uint8_t)value;next->x=x;next->y=y;
}

static void masked_event(const uint8_t *g,scr_contact_events *events,unsigned object) {
    event(events,SCR_CONTACT_EVENT_MASKED_OBJECT,object,
          r16(g,GRAPHICS+object*16u+8u),r16(g,GRAPHICS+object*16u+10u));
}

static uint16_t random_word(scr_physics *physics) {
    uint16_t value=0;
    (void)scr_physics_random(physics,&value);
    return value;
}

static void initialize_particles(uint8_t *g) {
    unsigned offset;
    for(offset=0;offset<64;offset+=2)w16(g,PARTICLE_X+64u+offset,0xd4);
}

static int validate_particle(uint8_t *g,unsigned offset,scr_contact_events *events) {
    uint16_t x=r16(g,PARTICLE_X+offset),y=r16(g,PARTICLE_X+64u+offset);
    g[TEMP5]=(uint8_t)offset;
    if(y>=128u||x>=256u||y<1u) {
        w16(g,PARTICLE_X+64u+offset,0xd2);return 0;
    }
    if(g[OFF_TRACK]&0x80u) {
        uint8_t frame=(uint8_t)((offset>>1)+g[FRAME_COUNTER]);
        uint8_t animation=g[DUST_ANIMATION+(frame&15u)];
        uint8_t doubled=(uint8_t)((unsigned)animation<<1);
        uint16_t render_x=add16(sub16(x,r16(g,(size_t)DUST_OFFSETS+doubled)),0x20u);
        if(render_x<254u)event(events,SCR_CONTACT_EVENT_GRAPHIC,
                               (doubled>>1)+0x1du,render_x,add16(y,0x10u));
    } else {
        if(x>=254u){w16(g,PARTICLE_X+64u+offset,0xd2);return 0;}
        event(events,SCR_CONTACT_EVENT_SPARK,0,x,y);
    }
    /* Original .done sets D0=0 after leaf drawing; invalid paths leave Z clear. */
    return 1;
}

static void particle_loop(scr_physics *physics,unsigned initial_count,scr_contact_events *events) {
    uint8_t *g=physics->data;
    int offset;
    g[PARTICLE_COUNT]=(uint8_t)(initial_count*2u);
    if(!g[MOVEMENT]){initialize_particles(g);return;}
    if(!g[GRIND_COOLDOWN])event(events,SCR_CONTACT_EVENT_SAMPLE,g[GRIND_ID],0,0);
    g[GRIND_COOLDOWN]=(uint8_t)(g[GRIND_COOLDOWN]+1u);
    if(s8(g[GRIND_COOLDOWN])>physics->frame_multiplier)g[GRIND_COOLDOWN]=0;
    for(offset=g[PARTICLE_COUNT];offset>=0;offset-=2) {
        unsigned point=(unsigned)offset;
        if(validate_particle(g,point,events)) {
            uint16_t vy=add16(r16(g,PARTICLE_VX+64u+point),1);
            w16(g,PARTICLE_VX+64u+point,vy);
            w16(g,PARTICLE_X+64u+point,add16(r16(g,PARTICLE_X+64u+point),vy));
            w16(g,PARTICLE_X+point,add16(r16(g,PARTICLE_X+point),r16(g,PARTICLE_VX+point)));
        }
    }
    for(offset=g[PARTICLE_COUNT];offset>=0;offset-=2) {
        unsigned point=(unsigned)offset;
        if(r16(g,PARTICLE_X+64u+point)>=128u) {
            uint16_t random=(uint16_t)(random_word(physics)&7u);
            uint16_t velocity=(uint16_t)(g[IMPACT_LEVEL]>>2);
            uint16_t x;
            if(!(g[OFF_TRACK]&0x80u))velocity=(uint16_t)(velocity>>1);
            velocity=(uint16_t)~add16(velocity,random);
            w16(g,PARTICLE_VX+64u+point,velocity);
            if(g[OFF_TRACK]&0x80u) {
                x=(uint16_t)(random_word(physics)&0xffu);
                w16(g,PARTICLE_X+point,x);
                w16(g,PARTICLE_X+64u+point,add16((uint16_t)(random_word(physics)&7u),0x76u));
            } else {
                x=add16((uint16_t)(random_word(physics)&0x7fu),0x40u);
                w16(g,PARTICLE_X+point,x);
                w16(g,PARTICLE_X+64u+point,add16((uint16_t)(random_word(physics)|0xfff8u),0x7fu));
            }
            w16(g,PARTICLE_VX+point,asr16(sub16(x,0x80u),4));
            (void)validate_particle(g,point,events);
        }
    }
}

scr_status scr_contact_collision_run(scr_physics *physics,
                                      scr_contact_collision_operation operation,
                                      scr_contact_events *events) {
    uint8_t *g;
    uint8_t impact;
    if(!physics||!physics->data||!events)return SCR_BAD_ARGUMENT;
    if(physics->size<SCR_DATA_SIZE)return SCR_BAD_SIZE;
    if(physics->frame_multiplier!=6&&physics->frame_multiplier!=7)return SCR_BAD_ARGUMENT;
    g=physics->data;events->count=0;
    impact=g[SPEED_MAGNITUDE];
    if(operation==SCR_CONTACT_COLLISION_GROUND) {
        g[GRIND_ID]=6;
        if(s8(impact)>=16)impact=16;
        g[IMPACT_LEVEL]=impact;
        w16(g,GROUND_PERIOD,add16((uint16_t)(random_word(physics)&0x1cu),0x1c2u));
        particle_loop(physics,g[NETWORK_MODE] ? 3u:15u,events);
    } else if(operation==SCR_CONTACT_COLLISION_EDGE) {
        uint8_t half;
        g[GRIND_ID]=1;
        if((!g[BOUNCE_PHASE]&&!g[0xd5a2])||(g[OFF_TRACK]&0x80u)||s8(impact)<1) {
            if(!(g[OFF_TRACK]&0x80u))g[GRIND_COOLDOWN]=0;
            return SCR_OK;
        }
        if(s8(impact)>=50)impact=50;
        g[IMPACT_LEVEL]=impact;
        (void)random_word(physics);
        half=(uint8_t)(impact>>1);
        if(half>=31u)half=31;
        w16(g,GRIND_PERIOD,(uint16_t)(((unsigned)(half^31u)<<2)+0xaau));
        particle_loop(physics,31,events);
    } else return SCR_BAD_ARGUMENT;
    return SCR_OK;
}

scr_status scr_contact_chain(scr_physics *physics,scr_contact_events *events) {
    uint8_t *g;
    uint8_t y;
    if(!physics||!physics->data||!events)return SCR_BAD_ARGUMENT;
    if(physics->size<SCR_DATA_SIZE)return SCR_BAD_SIZE;
    if(physics->frame_multiplier!=6&&physics->frame_multiplier!=7)return SCR_BAD_ARGUMENT;
    g=physics->data;events->count=0;
    y=g[CHAIN_Y];
    if(!g[0xd4df]) {
        if(y<=0x60u)return SCR_OK;
        y=(uint8_t)(y-g[LIFT_VELOCITY]);g[CHAIN_Y]=y;
        g[LIFT_VELOCITY]=(uint8_t)(g[LIFT_VELOCITY]+8u/physics->frame_multiplier);
    }
    for(;;) {
        uint16_t first=sub16(y,0x30u),second=add16(first,8);
        w16(g,CHAIN_PARAMS,first);w16(g,CHAIN_PARAMS+0x20u,first);
        w16(g,CHAIN_PARAMS+0x10u,second);w16(g,CHAIN_PARAMS+0x30u,second);
        if(s16(second)<16)return SCR_OK;
        masked_event(g,events,0x14);
        masked_event(g,events,0x16);
        if(s16(first)<16)return SCR_OK;
        masked_event(g,events,0x13);
        masked_event(g,events,0x15);
        y=(uint8_t)(y-16u);
    }
}
