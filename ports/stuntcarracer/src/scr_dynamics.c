/* Full suspension/countdown/collision state calculations from the tag1.1
 * source. playSample calls become ordered output events; hardware effects are
 * owned by the audio backend. All fields below are original data offsets.
 */
#include "scr_dynamics.h"

static uint16_t r16(const uint8_t *g,size_t p) {return (uint16_t)(((unsigned)g[p]<<8)|g[p+1]);}
static uint32_t r32(const uint8_t *g,size_t p) {return ((uint32_t)r16(g,p)<<16)|r16(g,p+2);}
static void w16(uint8_t *g,size_t p,uint16_t v) {g[p]=(uint8_t)(v>>8);g[p+1]=(uint8_t)v;}
static void w32(uint8_t *g,size_t p,uint32_t v) {w16(g,p,(uint16_t)(v>>16));w16(g,p+2,(uint16_t)v);}
static int32_t s16(uint16_t v) {return v<32768u?v:(int32_t)v-65536;}
static int s8(uint8_t v) {return v<128u?v:(int)v-256;}
static uint16_t add(uint16_t a,uint16_t b) {return (uint16_t)((unsigned)a+b);}
static uint16_t sub(uint16_t a,uint16_t b) {return (uint16_t)((unsigned)a-b);}
static uint16_t asr16(uint16_t v,unsigned n) {return (uint16_t)(((v&0x8000u)?UINT32_C(0xffff0000)|v:v)>>n);}
static uint32_t asr32(uint32_t v,unsigned n) {return (v>>n)|((v&UINT32_C(0x80000000))?UINT32_MAX<<(32u-n):0u);}
static uint16_t scale(uint16_t v,unsigned factor) {return (uint16_t)asr32((uint32_t)(s16(v)*(int32_t)factor),8);}

static void multiplayer_track_swap(uint8_t *g) {
    if(g[0x4953c] && (g[0xd4c4]&0x80u) && (g[0xd4e0]&0x80u) &&
       g[0xd41c]==g[0xd41d] && !((((unsigned)g[0xd4e0]<<1)^g[0xd4e1])&0x80u))
        g[0xd4e1]^=0x80u;
}
static uint8_t adjust_height(uint8_t *g,uint8_t amount) {
    uint16_t distance=sub(sub(r16(g,0xd5d0),r16(g,0xd55e)),(uint16_t)((unsigned)amount<<8));
    uint16_t change=sub(asr16(distance,3),0x100);
    if((change&0x8000u) && change<0xfe00u)change=0xfe00;
    w16(g,0xd642,sub(r16(g,0xd642),change));
    return (uint8_t)((distance>>8)+2u);
}
static int update_start_roll(scr_physics *p,uint8_t amount) {
    uint8_t *g=p->data;
    uint8_t target=0x0c;
    uint16_t delta,offset;
    if(g[0xd4e1]&0x80u) {amount=(uint8_t)(0u-amount);target=0xf4;}
    delta=scale((uint16_t)((unsigned)amount<<8),p->timestep);
    offset=(uint16_t)((unsigned)r16(g,0xd55a)<<5);
    if(g[0xd500]!=target)w16(g,0xd500,add(r16(g,0xd500),delta));
    w16(g,0xd5e8,sub(r16(g,0xd500),offset));
    w16(g,0xd626,0);
    return g[0xd500]==target;
}
static void countdown(scr_physics *p) {
    uint8_t *g=p->data,timer=g[0xd4df];
    if(!timer)return;
    if(timer>=0xe6u) {
        multiplayer_track_swap(g);
        g[0xd500]=(g[0xd4e1]&0x80u)?0xd8:0x28;g[0xd501]=0;
        if(!(g[0xd4cd]&0x80u))--g[0xd4df];
    } else if(timer==0xe5u) {
        (void)update_start_roll(p,0);
        if(!(adjust_height(g,3)&0x80u) && !(g[0xd4cd]&0x80u))--g[0xd4df];
    } else if(timer==0xe4u) {
        uint16_t random;
        uint8_t message;
        (void)adjust_height(g,4);
        if(!update_start_roll(p,0xff))return;
        (void)scr_physics_random(p,&random);
        timer=(uint8_t)((random&31u)+0xa0u);
        message=(g[0xd4c4]&0x80u)?0x3c:0x2c;
        if(!(g[0xe322]&0x80u))timer=0x8c;
        g[0xd4df]=timer;
        if(g[0xd474])g[0xd474]=0x32;
        g[0xd48e]=0x80;g[0x4ff5b]=message;g[0x4ff5a]=4;
    } else {
        (void)update_start_roll(p,0);(void)adjust_height(g,2);
        if(!(g[0xd4cd]&0x80u)) {--g[0xd4df];if(!g[0xd4df])++g[0xd4df];}
        if((!g[0xd4c4] && !(g[0xd4df]&0x80u)) || (g[0xd4c4] && !g[0xd470])) {
            g[0xd4df]=0;g[0xd49c]=0;g[0xd48e]=0;g[0xd4c4]=0x80;
        }
    }
}
static void emit(scr_dynamics_events *events,uint8_t sample) {
    if(events->count<2u)events->sample[events->count++]=sample;
}
static void opponent_collision(scr_physics *p,scr_dynamics_events *events) {
    uint8_t *g=p->data;
    unsigned i;
    uint16_t v;
    if(g[0x557e0])--g[0x557e0];
    if(!g[0xd446])return;
    g[0xd446]=0;
    v=sub(r16(g,0xd4ee),r16(g,0xd658));if(v&0x8000u)v=0;
    w16(g,0xd4ee,v);
    v=asr16(r16(g,0xd656),4);
    for(i=0;i<6;i+=2)w16(g,0xd676u+i,sub(r16(g,0xd676u+i),v));
    for(i=0;i<6;i+=2) {
        w16(g,0xd640u+i,add(r16(g,0xd640u+i),r16(g,0xd654u+i)));
        w16(g,0xd654u+i,0);
    }
    if(!g[0x557e0]) {emit(events,2);g[0x557e0]=(uint8_t)(5u*p->frame_multiplier);}
}
static void suspension(scr_physics *p,scr_dynamics_events *events) {
    uint8_t *g=p->data;
    unsigned wheel;
    uint16_t average,front_average,diff,roll;
    g[0xd47d]=0;g[0xd53a]=0; /* MOVE.B preserves low byte of this word */
    for(wheel=0;wheel<3;++wheel) {
        uint32_t travel=r32(g,0xd5a4u+wheel*4u)-r32(g,0xd594u+wheel*4u)-r32(g,0xd5a0);
        uint32_t clamped=travel;
        uint16_t height,velocity,old;
        w32(g,0xd5b0u+wheel*4u,travel);
        if(travel&UINT32_C(0x80000000)) {if(travel<UINT32_C(0xfffffd00))clamped=UINT32_C(0xfffffd00);}
        else if(travel>=0x1400u)clamped=0x1400u;
        height=(uint16_t)clamped;
        w16(g,0xd614u+wheel*2u,height);
        velocity=add(scale(sub(height,r16(g,0xd61au+wheel*2u)),276u*p->frame_multiplier),height);
        old=r16(g,0xd620u+wheel*2u);
        if(velocity&0x8000u) {
            w16(g,0xd620u+wheel*2u,0);g[0xd456]=0;
        } else {
            uint16_t compression;
            w16(g,0xd620u+wheel*2u,velocity);
            if(s16(velocity)>=0x400 && s16(old)<0x200)++g[0xd47d];
            compression=sub(velocity,(uint16_t)((unsigned)g[0xd401]<<8));
            if((compression&0x8000u) || s16(compression)<0x700)g[0xd456]=0;
            else {
                if(compression>=r16(g,0xd53a))w16(g,0xd53a,compression);
                compression=sub(compression,0x600);
                if(!(g[0xd4cd]&0x80u)) {
                    ++g[0xd456];
                    if(s8(g[0xd456])<s8(g[0x555e2])) {
                        unsigned v=compression>>8;
                        v=(v+(v>>1))&255u;
                        v+=g[0xd44fu+wheel];if(v>255u)v=255;
                        g[0xd44fu+wheel]=(uint8_t)v;g[0xd454]=0x80;
                    }
                }
                if(velocity>=0x1200u)w16(g,0xd620u+wheel*2u,0x11ff);
            }
        }
        w16(g,0xd61au+wheel*2u,height);
    }
    front_average=asr16(add(r16(g,0xd620),r16(g,0xd622)),1);
    w16(g,0xd4f6,front_average);
    average=asr16(add(front_average,r16(g,0xd624)),1);w16(g,0xd638,average);
    (void)scr_physics_run(p,SCR_PHYSICS_SPRING_FORCES);
    diff=sub(r16(g,0xd620),r16(g,0xd622));roll=add((uint16_t)((unsigned)diff<<1),diff);
    if(roll&0x8000u)roll=sub(0,roll);
    if(s16(roll)>=0x1000)roll=0x1000;
    if(diff&0x8000u)roll=sub(0,roll);
    w16(g,0xd628,roll);w16(g,0xd626,sub(r16(g,0xd4f6),r16(g,0xd624)));
    g[0xd47e]=(uint8_t)(g[0xd638]|g[0xd639]);
    if(!g[0xd47e] && !g[0xd4df]) {
        uint16_t pitch=0xff80;
        int check=1;
        if(r16(g,0xd5e4)&0x8000u) {
            if(g[0xe333]!=7u) {if(g[0xe333]==4u)pitch=0xfff8;else check=0;}
        } else if(s16(r16(g,0xd5e4))>=0x1000)pitch=0xff00;
        if(check) {
            pitch=sub(pitch,r16(g,0xd626));
            if((pitch&0x8000u) && (!(g[0xd5f0]&0x80u) || g[0xd5f0]==0xffu))w16(g,0xd626,pitch);
        }
    }
    countdown(p);w16(g,0xd646,r16(g,0xd644));opponent_collision(p,events);
    if(g[0x539b6])--g[0x539b6];
    if(g[0xd47d]) {
        uint8_t volume=g[0xd53a];if(volume<7u)volume=7;
        volume=(uint8_t)((unsigned)volume<<2);if(volume>=64u)volume=64;
        g[0xd005]=volume;
        if(!g[0x539b6]) {emit(events,3);g[0x539b6]=(uint8_t)(5u*p->frame_multiplier);}
    }
}

scr_status scr_dynamics_run(scr_physics *p,scr_dynamics_operation operation,scr_dynamics_events *events) {
    if(!p || !p->data || !events)return SCR_BAD_ARGUMENT;
    if(p->size<SCR_DATA_SIZE)return SCR_BAD_SIZE;
    if(!((p->frame_multiplier==6u && p->timestep==39u) || (p->frame_multiplier==7u && p->timestep==34u)))
        return SCR_BAD_ARGUMENT;
    events->count=0;
    switch(operation) {
    case SCR_DYNAMICS_COUNTDOWN:countdown(p);break;
    case SCR_DYNAMICS_OPPONENT_COLLISION:opponent_collision(p,events);break;
    case SCR_DYNAMICS_SUSPENSION:suspension(p,events);break;
    default:return SCR_BAD_ARGUMENT;
    }
    return SCR_OK;
}

scr_status scr_dynamics_steering(scr_physics *p,scr_track_context *track) {
    uint8_t *g,index,byte,direction;
    uint16_t d0,d3,d4,absolute;
    unsigned offset=0;
    scr_status status;
    if(!p || !track || !p->data || p->data!=track->data)return SCR_BAD_ARGUMENT;
    if(p->size<SCR_DATA_SIZE || track->size<SCR_DATA_SIZE)return SCR_BAD_SIZE;
    if(!((p->frame_multiplier==6u && p->timestep==39u)||(p->frame_multiplier==7u && p->timestep==34u)))
        return SCR_BAD_ARGUMENT;
    g=p->data;index=g[0xd41c];g[0xd485]=index;
    status=scr_track_load_segment(track,index);if(status!=SCR_OK)return status;
    d4=(uint16_t)(sub(r16(g,0xd65a),r16(g,0xd5e6))^r16(g,0xd532));
    if(g[0xd44d]&0x80u) {
        offset=2;
        if((r16(g,0xd544)^r16(g,0xd532))&0x8000u)offset+=2;
    }
    d4=add(d4,r16(g,0x52b5au+offset));
    absolute=(d4&0x8000u)?sub(0,d4):d4;
    w16(g,0xd52a,absolute);w16(g,0xd4f6,d4);
    w16(g,0xd53c,absolute>=0x800u?0x7fff:(uint16_t)((unsigned)absolute<<4));
    if((uint8_t)(g[0xd46a]-g[0xd40a])<2u) {
        status=scr_track_advance(track,0,&index);if(status!=SCR_OK)return status;
        status=scr_track_load_segment(track,index);if(status!=SCR_OK)return status;
    }
    direction=(uint8_t)(g[0xd544]^g[0xd532]);g[0xd45d]=direction;
    byte=g[0xd4c6];
    if(byte) {
        g[0xd41b]=(uint8_t)(byte^g[0xd4f6]);
        if(g[0xd44d]&0x80u) {
            if((byte^direction)&0x80u) {
                g[0xd4c6]=direction;byte=(uint8_t)(g[0xd4d4]-0x23u);
            } else {
                byte=(uint8_t)(g[0xd4d4]+0x2du);
                if(!(g[0xd41b]&0x80u))byte=(uint8_t)(byte+g[0xd53c]);
            }
        } else {
            byte=g[0xd4d4];if(!(g[0xd41b]&0x80u))byte=(uint8_t)(byte+g[0xd53c]);
        }
        goto user_math;
    }
    d4=0;
    if(g[0xd44d]&0x80u) {g[0xd4c6]=direction;byte=g[0xd4d4];goto user_math;}
    goto auto_steer;

user_math:
    g[0xd41a]=byte;
    d3=(uint16_t)(((unsigned)byte<<7)&0x7fffu);
    d0=(uint16_t)(((uint32_t)(s16(r16(g,0xd630))*s16(d3))<<1)>>16);
    if(g[0xd4c6]&0x80u)d0=sub(0,d0);
    d4=asr16(d0,3);
    if(g[0xd52a]<0x1eu)goto done;
auto_steer:
    g[0xd4c6]=g[0xd4f6];d0=r16(g,0xd52a);byte=(uint8_t)d0;
    if(g[0xd52a]) {
        d0=sub(d0,0x1e00);
        if(!(d0&0x8000u))goto turn;
        byte=0xff;
    }
    g[0xd41a]=byte;
    d0=r16(g,0xd630);if(d0&0x8000u)d0=sub(0,d0);
    d0=add(d0,0xa00);if(d0&0x8000u)d0=0x7f00;
    d3=(uint16_t)(((unsigned)g[0xd41a]<<7)&0x7fffu);
    d0=(uint16_t)(((uint32_t)(s16(d0)*s16(d3))<<1)>>16);
    d0=(uint16_t)(d0>>7);if(!(d0&255u))d0=add(d0,1);
turn:
    if(g[0xd4f6]&0x80u)d0=sub(0,d0);
    w16(g,0xd5e6,add(r16(g,0xd5e6),scale(d0,p->timestep)));
done:
    d4=sub(d4,r16(g,0xd5f2));if(!g[0xd47e])d4=0;
    w16(g,0xd5fe,d4);
    return SCR_OK;
}
