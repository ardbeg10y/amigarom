/* Source translations: Vesuri/stuntcarracer tag1.1, StuntCarRacer.s.
 * Exact wrapping operations use unsigned storage; signed comparisons convert
 * mathematically, without implementation-defined casts or signed shifts.
 */
#include "scr_physics.h"

enum {
    TEMP1=0xd4f6, TEMP3=0xd41a, TEMP4=0xd41b,
    RAW_DISPLACEMENT=0xd42b, TEMP_ATTENUATED=0xd42c, ATTENUATED=0xd42d,
    RACE_COMPLETE=0xd475, WHEEL_MOVEMENT=0xd47e, RENDER_ORDER=0xd49a,
    OFF_TRACK=0xd49c, ANGLE_FLAG=0xd4ab, OPPONENT_AHEAD=0xd4b8,
    SIDE_COPY=0xd4bb, ROLL_TRANSITION=0xd4c1, DRAFTING=0xd4c7,
    START_TIMER=0xd4df, VIEWPORT_Y=0xd542, POST_WRECK=0xd5a2,
    SURFACE_LEFT=0xd594, SURFACE_RIGHT=0xd598, SURFACE_REAR=0xd59c,
    TRAVEL_LEFT=0xd5b0, TRAVEL_RIGHT=0xd5b4, TRAVEL_REAR=0xd5b8,
    WORLD=0xd5d8, ANGLES=0xd5e4, SPEED=0xd5ea, ROTATION=0xd5f0,
    ACCELERATION=0xd5f6, ANGULAR_ACCELERATION=0xd5fc, CORNERS=0xd602,
    BASE_TARGET_ROLL=0xd60e, BASE_ROLL=0xd610, ADDITIONAL_YAW=0xd612,
    TARGET_PITCH=0xd626, TARGET_ROLL=0xd628, GAS=0xd62a,
    LOCAL_SPEED=0xd62c, ADJUSTED_ROLL=0xd632, ADJUSTED_PITCH=0xd634,
    ADJUSTED_YAW=0xd636, AVERAGE_WHEEL=0xd638, TRANSFORMED_ROTATION=0xd63a,
    ROLL_SPRING=0xd640, PITCH_SPRING=0xd642, YAW_SPRING=0xd644,
    YAW_REFERENCE=0xd646, ROLL_DISPLACEMENT=0xd648, PITCH_ZERO=0xd64a,
    PITCH_DISPLACEMENT=0xd64c, ROLL_COMPONENT=0xd64e,
    PITCH_COMPONENT=0xd650, YAW_COMPONENT=0xd652,
    MATRIX=0xdb30, SINE=0xe342, ATTENUATION_TABLE=0x107ca,
    ANGLE_LIMITS=0x533d4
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
static int32_t s16(uint16_t v) { return v<0x8000u ? v : (int32_t)v-65536; }
static uint16_t add(uint16_t a, uint16_t b) { return (uint16_t)((unsigned)a+b); }
static uint16_t sub(uint16_t a, uint16_t b) { return (uint16_t)((unsigned)a-b); }
static uint16_t neg(uint16_t a) { return sub(0,a); }
static uint16_t asr16(uint16_t v, unsigned n) {
    uint32_t extended=v;
    if (v&0x8000u) extended|=UINT32_C(0xffff0000);
    return (uint16_t)(extended>>n);
}
static uint32_t asr32(uint32_t v, unsigned n) {
    return (v>>n) | ((v&UINT32_C(0x80000000)) ? UINT32_MAX<<(32u-n) : 0u);
}
static uint16_t ror16(uint16_t v, unsigned n) {
    return (uint16_t)(((unsigned)v>>n) | ((unsigned)v<<(16u-n)));
}
static uint16_t q15(uint16_t a, uint16_t b) {
    uint32_t product=(uint32_t)(s16(a)*s16(b));
    return (uint16_t)((product<<1)>>16);
}
static uint16_t step(uint16_t v, uint8_t timestep) {
    uint32_t product=(uint32_t)(s16(v)*(int32_t)timestep);
    return (uint16_t)asr32(product,8);
}

scr_status scr_physics_init(scr_physics *p, uint8_t *g, size_t size, int ntsc) {
    if (!p || !g) return SCR_BAD_ARGUMENT;
    if (size<SCR_DATA_SIZE) return SCR_BAD_SIZE;
    p->data=g; p->size=size;
    p->frame_multiplier=(uint8_t)(ntsc ? 7 : 6);
    p->timestep=(uint8_t)(238u/p->frame_multiplier);
    return SCR_OK;
}

scr_status scr_physics_trig(const scr_physics *p, uint16_t angle, int cosine, uint16_t *result) {
    uint16_t phase, rotated, index, delta, output, flag=(uint16_t)(cosine ? 0x4000 : 0);
    uint32_t product;
    if (!p || !p->data || !result) return SCR_BAD_ARGUMENT;
    if (p->size<SCR_DATA_SIZE) return SCR_BAD_SIZE;
    phase=(uint16_t)(angle&0x3fffu);
    if (((angle&0x4000u)^flag)==0) phase=add((uint16_t)(phase^0x3fffu),1);
    rotated=ror16(phase,5); index=(uint16_t)(rotated&0x3feu);
    delta=sub(r16(p->data,(size_t)SINE+index),r16(p->data,(size_t)SINE+index+2u));
    product=(uint32_t)delta*(ror16(rotated,1)&0xfc00u);
    output=(uint16_t)(sub(r16(p->data,(size_t)SINE+index),(uint16_t)(product>>16))>>1);
    if (((unsigned)angle^(((unsigned)angle&flag)<<1))&0x8000u) output=neg(output);
    *result=output;
    return SCR_OK;
}
static uint16_t trig(scr_physics *p, uint16_t angle, int cosine) {
    uint16_t result=0;
    (void)scr_physics_trig(p,angle,cosine,&result);
    return result;
}
scr_status scr_physics_random(scr_physics *p, uint16_t *result) {
    uint8_t *g;
    uint16_t value, other;
    uint32_t shifted;
    if(!p || !p->data || !result) return SCR_BAD_ARGUMENT;
    if(p->size<SCR_DATA_SIZE) return SCR_BAD_SIZE;
    g=p->data;
    value=(uint16_t)(r16(g,0x53ea4)>>4);
    other=(uint16_t)(r16(g,0x53ea2)>>1);
    value=(uint16_t)((value&0xff00u)|((value^other)&0xffu));
    shifted=(r32(g,0x53ea2)<<8)|g[0x53ea6];
    w32(g,0x53ea2,shifted);g[0x53ea6]=(uint8_t)value;
    *result=value;
    return SCR_OK;
}
static void integrate(scr_physics *p, unsigned acceleration, unsigned velocity) {
    unsigned i;
    for (i=0;i<6;i+=2) w16(p->data,velocity+i,
        add(r16(p->data,velocity+i),step(r16(p->data,acceleration+i),p->timestep)));
}
static void clamp_angle(uint8_t *g, unsigned angle_offset, unsigned speed_offset, unsigned limits) {
    uint16_t angle=r16(g,angle_offset), limit;
    int clamp;
    if (!(angle&0x8000u)) {
        limit=r16(g,ANGLE_LIMITS+limits); clamp=limit<angle;
    } else {
        limit=r16(g,ANGLE_LIMITS+limits+4u); clamp=limit>=angle;
    }
    if (clamp) {
        w16(g,angle_offset,limit);
        if (!((limit^r16(g,speed_offset))&0x8000u)) w16(g,speed_offset,0);
    }
}
static void world_position(scr_physics *p) {
    uint8_t *g=p->data;
    unsigned i, limits=(g[RACE_COMPLETE]&0x80u) && g[RENDER_ORDER]==0xe0u ? 2u:0u;
    for (i=0;i<3;++i) {
        uint16_t scaled=step(r16(g,SPEED+i*2u),p->timestep);
        uint32_t displacement=(uint32_t)s16(scaled) << (i==1 ? 7u:6u);
        w32(g,WORLD+i*4u,r32(g,WORLD+i*4u)+displacement);
    }
    /* MOVE.W to a longword field clamps only its high word. */
    if (s16(r16(g,WORLD+4))>=1000) w16(g,WORLD+4,1000);
    for (i=0;i<3;++i) w16(g,ANGLES+i*2u,
        add(r16(g,ANGLES+i*2u),step(r16(g,TRANSFORMED_ROTATION+i*2u),p->timestep)));
    clamp_angle(g,ANGLES,ROTATION,limits);
    clamp_angle(g,ANGLES+4,ROTATION+4,limits);
    g[ANGLE_FLAG]&=0x7fu;
    {
        uint8_t high=g[ANGLES];
        if (high&0x80u) high=(uint8_t)(0u-high);
        if (!(high&0x80u) && high>=15u) g[ANGLE_FLAG]|=0x80u;
    }
    w16(g,VIEWPORT_Y,neg(r16(g,ANGLES)));
}
static void damping(uint8_t *g) {
    unsigned shift=g[WHEEL_MOVEMENT] ? 1u:4u;
    uint16_t x=sub(r16(g,TARGET_PITCH),asr16(r16(g,ROTATION),shift));
    if (g[WHEEL_MOVEMENT]) x=add(x,asr16(r16(g,ADJUSTED_YAW),2));
    w16(g,ANGULAR_ACCELERATION,x);
    w16(g,ANGULAR_ACCELERATION+4,sub(r16(g,TARGET_ROLL),asr16(r16(g,ROTATION+4),shift)));
}
static void wheel_corners(uint8_t *g) {
    uint16_t x=asr16(sub(asr16(r16(g,MATRIX+0x3e),1),asr16(r16(g,MATRIX+0x34),1)),5);
    /* The legacy label suffixes are not reliable offsets: transformMatrix44
     * is at +0x42, transformMatrix46 at +0x44 and transformMatrix48 at +0x46.
     */
    uint16_t y=asr16(sub(asr16(r16(g,MATRIX+0x38),1),asr16(r16(g,MATRIX+0x42),1)),5);
    uint16_t center_x=asr16(r16(g,MATRIX+0x44),5), center_y=asr16(r16(g,MATRIX+0x46),5);
    w16(g,CORNERS,sub(center_x,x)); w16(g,CORNERS+2,add(center_x,x));
    w16(g,CORNERS+4,neg(center_x));
    w16(g,CORNERS+6,sub(center_y,y)); w16(g,CORNERS+8,add(center_y,y));
    w16(g,CORNERS+10,neg(center_y));
}
static void multiply_matrix(uint8_t *g, unsigned start, unsigned end, unsigned stride, uint16_t value) {
    unsigned i;
    for (i=start;i<=end;i+=stride) w16(g,MATRIX+i,q15(r16(g,MATRIX+i),value));
}
static void matrices(scr_physics *p) {
    uint8_t *g=p->data;
    uint16_t sy=trig(p,r16(g,ANGLES+2),0), cy=trig(p,r16(g,ANGLES+2),1);
    uint16_t relative=sub(r16(g,ANGLES+2),r16(g,0xd65a)); /* segmentTargetAngle */
    uint16_t sr=trig(p,relative,0), cr=trig(p,relative,1);
    unsigned i;
    const unsigned sy_slots[]={4,12,14,20,22}, cy_slots[]={6,16,18,24,26};
    for(i=0;i<5;++i) {w16(g,MATRIX+sy_slots[i],sy);w16(g,MATRIX+cy_slots[i],cy);}
    w16(g,MATRIX+0x34,sr);w16(g,MATRIX+0x42,sr);w16(g,MATRIX+0x44,sr);
    w16(g,MATRIX+0x38,cr);w16(g,MATRIX+0x3e,cr);w16(g,MATRIX+0x46,cr);
    w16(g,MATRIX+8,trig(p,r16(g,ANGLES),0));
    {
        uint16_t cx=trig(p,r16(g,ANGLES),1);
        w16(g,MATRIX+10,cx);w16(g,MATRIX+28,cx);w16(g,MATRIX+30,cx);
    }
    w16(g,MATRIX+0x22,trig(p,r16(g,ANGLES+4),1));
    w16(g,MATRIX+0x20,trig(p,r16(g,ANGLES+4),0));
    multiply_matrix(g,0xc,0x12,2,r16(g,MATRIX+8));
    multiply_matrix(g,0x34,0x38,4,r16(g,MATRIX+8));
    w16(g,MATRIX,r16(g,MATRIX+0xc));w16(g,MATRIX+2,r16(g,MATRIX+0x10));
    multiply_matrix(g,4,6,2,r16(g,MATRIX+0xa));
    multiply_matrix(g,0x44,0x46,2,r16(g,MATRIX+0xa));
    multiply_matrix(g,0xc,0x1c,4,r16(g,MATRIX+0x20));
    multiply_matrix(g,0x34,0x38,4,r16(g,MATRIX+0x20));
    multiply_matrix(g,0xe,0x1e,4,r16(g,MATRIX+0x22));
    multiply_matrix(g,0x3e,0x42,4,r16(g,MATRIX+0x22));
    w16(g,MATRIX+0x28,sub(r16(g,MATRIX+0x18),r16(g,MATRIX+0xe)));
    w16(g,MATRIX+0x2a,sub(neg(r16(g,MATRIX+0x12)),r16(g,MATRIX+0x14)));
    w16(g,MATRIX+0x2c,add(r16(g,MATRIX+0x1a),r16(g,MATRIX+0xc)));
    w16(g,MATRIX+0x2e,sub(r16(g,MATRIX+0x10),r16(g,MATRIX+0x16)));
    w16(g,MATRIX+0x30,neg(r16(g,MATRIX+0x1c)));
    w16(g,MATRIX+0x24,neg(r16(g,MATRIX+0x20)));
}
static void expected_heights(scr_physics *p) {
    uint8_t *g=p->data;
    uint16_t pitch=trig(p,r16(g,ANGLES),0);
    uint32_t roll=(uint32_t)s16(trig(p,r16(g,ANGLES+4),0))<<3;
    uint32_t forward=(uint32_t)s16(pitch)<<4;
    w16(g,TEMP1,pitch);
    w32(g,SURFACE_REAR,asr32(r32(g,WORLD+4)-forward,8));
    w32(g,SURFACE_RIGHT,asr32(r32(g,WORLD+4)+forward-roll,8));
    w32(g,SURFACE_LEFT,asr32(r32(g,WORLD+4)+forward+roll,8));
}
static uint16_t steering_multiplier(uint8_t *g) {
    return g[WHEEL_MOVEMENT] ? (uint16_t)((unsigned)r16(g,PITCH_SPRING)<<1) : 0;
}
static void orientation(uint8_t *g) {
    uint16_t d0,d3,d4,m;
    w16(g,ADJUSTED_PITCH,add(r16(g,BASE_ROLL),r16(g,PITCH_SPRING)));
    d0=(uint16_t)(g[GAS]|g[LOCAL_SPEED+4]);
    if (!(d0&0x80u) && g[GAS+1]) w16(g,GAS,sub(r16(g,GAS),d0));
    d3=r16(g,GAS);if(d3&0x8000u)d3=neg(d3);
    m=steering_multiplier(g);
    if(d3>=m) { d0=(g[GAS]&0x80u) ? neg(m):m; w16(g,GAS,d0); }
    w16(g,ADJUSTED_YAW,add(add(r16(g,GAS),r16(g,YAW_SPRING)),r16(g,ADDITIONAL_YAW)));
    d4=add(r16(g,BASE_TARGET_ROLL),r16(g,ROLL_SPRING));
    d3=sub(d4,r16(g,LOCAL_SPEED));if(d3&0x8000u)d3=neg(d3);
    if(d3>=m) {
        d0=(g[LOCAL_SPEED]&0x80u) ? neg(m):m;
        w16(g,ADJUSTED_ROLL,sub(d4,d0));g[ROLL_TRANSITION]=0x80;
    } else {w16(g,ADJUSTED_ROLL,sub(r16(g,ROLL_SPRING),r16(g,LOCAL_SPEED)));g[ROLL_TRANSITION]=0;}
}
static void collision_drag(uint8_t *g) {
    unsigned shift=1,i;
    uint16_t factor=0x6000u;
    int fixed=0;
    if(g[WHEEL_MOVEMENT]) {
        uint8_t angle=g[YAW_REFERENCE];if(angle&0x80u)angle^=0xffu;
        if(angle>=3u || (g[OFF_TRACK]&0x80u)) fixed=1;
        else if(g[POST_WRECK]) {shift=3;fixed=1;}
    }
    if(!fixed && g[START_TIMER]) {shift=3;fixed=1;}
    if(!fixed) {
        uint16_t a=r16(g,LOCAL_SPEED),b=r16(g,LOCAL_SPEED+2),c=r16(g,LOCAL_SPEED+4);
        if(a&0x8000u)a=neg(a);
        if(b&0x8000u)b=neg(b);
        if(c&0x8000u)c=neg(c);
        if(s16(a)<s16(b))a=b;
        if(s16(a)<s16(c))a=c;
        factor=a;shift=5;
        if((g[DRAFTING]&0x80u) && !(g[OPPONENT_AHEAD]&0x80u)) factor=factor>=0xa00u ? sub(factor,0xa00u):0;
    }
    for(i=0;i<6;i+=2) {
        uint32_t product=(uint32_t)(s16(r16(g,SPEED+i))*s16(factor));
        w16(g,ACCELERATION+i,sub(r16(g,ACCELERATION+i),asr16((uint16_t)(product>>16),shift)));
    }
}
static void attenuate(uint8_t *g,uint16_t value) {
    uint8_t raw;
    if(value&0x8000u)value=neg(value);
    raw=s16(value)>=256 ? 255u:(uint8_t)value;
    g[RAW_DISPLACEMENT]=raw;g[ATTENUATED]=g[ATTENUATION_TABLE+(raw>>1)];
}
static uint8_t multiply_byte(uint8_t *g,uint8_t value) {
    unsigned product=(unsigned)value*g[TEMP3];
    g[TEMP4]=(uint8_t)product;
    return (uint8_t)(product>>8);
}
static uint16_t spring_angle(uint8_t *g,unsigned component,unsigned side) {
    uint16_t v=(uint16_t)g[component];
    g[TEMP3]=g[component];g[SIDE_COPY]=g[side];
    if(g[SIDE_COPY]&0x80u)v=neg(v);
    v=(uint16_t)((unsigned)v<<7);
    return q15(r16(g,AVERAGE_WHEEL),v);
}
static void spring_forces(uint8_t *g) {
    uint32_t pitch=asr32(asr32(r32(g,TRAVEL_LEFT)+r32(g,TRAVEL_RIGHT),1)-r32(g,TRAVEL_REAR),4);
    uint32_t roll=asr32(r32(g,TRAVEL_LEFT)-r32(g,TRAVEL_RIGHT),3);
    w16(g,PITCH_ZERO,0);w16(g,PITCH_DISPLACEMENT,(uint16_t)(pitch^0x8000u));
    attenuate(g,(uint16_t)pitch);g[TEMP_ATTENUATED]=g[ATTENUATED];g[YAW_COMPONENT]=g[RAW_DISPLACEMENT];
    w16(g,ROLL_DISPLACEMENT,(uint16_t)roll);attenuate(g,(uint16_t)roll);
    g[TEMP3]=g[TEMP_ATTENUATED];
    g[PITCH_COMPONENT]=multiply_byte(g,g[ATTENUATED]);
    g[ROLL_COMPONENT]=multiply_byte(g,g[RAW_DISPLACEMENT]);
    w16(g,ROLL_SPRING,spring_angle(g,ROLL_COMPONENT,ROLL_DISPLACEMENT));
    w16(g,PITCH_SPRING,spring_angle(g,PITCH_COMPONENT,PITCH_ZERO));
    w16(g,YAW_SPRING,spring_angle(g,YAW_COMPONENT,PITCH_DISPLACEMENT));
}
/* transformationMatrix is a byte table of indexes into the word matrix;
 * it is not a native C matrix of floating-point coefficients. */
static uint16_t indexed_product(uint8_t *g,uint16_t value,unsigned index) {
    return q15(value,r16(g,(size_t)MATRIX+(size_t)g[0x10546u+index]*2u));
}
static void world_to_local(uint8_t *g) {
    unsigned axis;
    /* The original loop subtracts TWO, leaving local Y untouched. */
    for(axis=0;axis<=2;axis+=2) {
        uint16_t sum=indexed_product(g,r16(g,SPEED),axis);
        sum=add(sum,indexed_product(g,r16(g,SPEED+2),axis+3u));
        sum=add(sum,indexed_product(g,r16(g,SPEED+4),axis+6u));
        w16(g,LOCAL_SPEED+axis*2u,sum);
    }
}
static void view_angles(uint8_t *g) {
    w16(g,BASE_ROLL,q15(0xfec3,r16(g,MATRIX+15u*2u)));
    w16(g,ADDITIONAL_YAW,q15(0xfec3,r16(g,MATRIX+4u*2u)));
    w16(g,BASE_TARGET_ROLL,q15(0x013d,r16(g,MATRIX+14u*2u)));
}
static void secondary_coordinates(uint8_t *g) {
    unsigned axis;
    for(axis=0;axis<3;++axis) {
        uint16_t sum=indexed_product(g,r16(g,ADJUSTED_ROLL),axis+9u);
        sum=add(sum,indexed_product(g,r16(g,ADJUSTED_PITCH),axis+12u));
        sum=add(sum,indexed_product(g,r16(g,ADJUSTED_YAW),axis+15u));
        w16(g,ACCELERATION+axis*2u,sum);
    }
}
static void tertiary_coordinates(uint8_t *g) {
    unsigned axis;
    for(axis=0;axis<2;++axis) {
        uint16_t sum=indexed_product(g,r16(g,ROTATION),axis+18u);
        sum=add(sum,indexed_product(g,r16(g,ROTATION+2),axis+20u));
        w16(g,TRANSFORMED_ROTATION+axis*2u,sum);
    }
    w16(g,TRANSFORMED_ROTATION+4,
        add(q15(r16(g,TRANSFORMED_ROTATION+2),r16(g,MATRIX+8)),r16(g,ROTATION+4)));
}

scr_status scr_physics_run(scr_physics *p, scr_physics_operation op) {
    if(!p || !p->data) return SCR_BAD_ARGUMENT;
    if(p->size<SCR_DATA_SIZE) return SCR_BAD_SIZE;
    if(!((p->frame_multiplier==6 && p->timestep==39) || (p->frame_multiplier==7 && p->timestep==34)))
        return SCR_BAD_ARGUMENT;
    switch(op) {
    case SCR_PHYSICS_VELOCITY: integrate(p,ACCELERATION,SPEED);break;
    case SCR_PHYSICS_ANGULAR_VELOCITY: integrate(p,ANGULAR_ACCELERATION,ROTATION);break;
    case SCR_PHYSICS_WORLD_POSITION: world_position(p);break;
    case SCR_PHYSICS_DAMPING: damping(p->data);break;
    case SCR_PHYSICS_WHEEL_CORNERS: wheel_corners(p->data);break;
    case SCR_PHYSICS_MATRICES: matrices(p);break;
    case SCR_PHYSICS_EXPECTED_HEIGHTS: expected_heights(p);break;
    case SCR_PHYSICS_ORIENTATION: orientation(p->data);break;
    case SCR_PHYSICS_COLLISION_DRAG: collision_drag(p->data);break;
    case SCR_PHYSICS_SPRING_FORCES: spring_forces(p->data);break;
    case SCR_PHYSICS_WORLD_TO_LOCAL: world_to_local(p->data);break;
    case SCR_PHYSICS_VIEW_ANGLES: view_angles(p->data);break;
    case SCR_PHYSICS_SECONDARY_COORDINATES: secondary_coordinates(p->data);break;
    case SCR_PHYSICS_TERTIARY_COORDINATES: tertiary_coordinates(p->data);break;
    default:return SCR_BAD_ARGUMENT;
    }
    return SCR_OK;
}
