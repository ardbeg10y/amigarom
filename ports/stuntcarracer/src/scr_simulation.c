#include "scr_simulation.h"
#include <string.h>

static uint16_t r16(const uint8_t *g,size_t p) {return (uint16_t)(((unsigned)g[p]<<8)|g[p+1]);}
static uint32_t r32(const uint8_t *g,size_t p) {return ((uint32_t)r16(g,p)<<16)|r16(g,p+2);}
static void w16(uint8_t *g,size_t p,uint16_t v) {g[p]=(uint8_t)(v>>8);g[p+1]=(uint8_t)v;}
static void w32(uint8_t *g,size_t p,uint32_t v) {w16(g,p,(uint16_t)(v>>16));w16(g,p+2,(uint16_t)v);}

scr_status scr_simulation_init(scr_simulation *s,uint8_t *game,size_t size,int ntsc) {
    scr_status status;
    if(!s)return SCR_BAD_ARGUMENT;
    status=scr_physics_init(&s->physics,game,size,ntsc);if(status!=SCR_OK)return status;
    status=scr_track_init(&s->track,game,size);if(status!=SCR_OK)return status;
    s->last_stage=0;
    return SCR_OK;
}

scr_status scr_simulation_spawn(scr_simulation *s,uint8_t segment,scr_dynamics_events *events) {
    uint8_t *g,coordinate,yaw;
    unsigned attempts,feature;
    uint32_t rear;
    scr_status status;
    if(!s || !events || !s->physics.data || s->physics.data!=s->track.data)return SCR_BAD_ARGUMENT;
    if(s->physics.size<SCR_DATA_SIZE || s->track.size<SCR_DATA_SIZE)return SCR_BAD_SIZE;
    g=s->physics.data;
    if(!g[0xe31a] || g[0xe31a]>SCR_MAX_SEGMENTS || segment>=g[0xe31a] || g[0xe32f]>32u)return SCR_BAD_TRACK;
    for(attempts=0;attempts<g[0xe31a];++attempts) {
        int unsuitable=(g[0x109c2u+(g[0xdeecu+segment]&15u)]&0x80u)!=0;
        g[0xd485]=segment;g[0xd41c]=segment;
        for(feature=0;feature<g[0xe32f];++feature)if(g[0xe1e8u+feature]==segment)unsuitable=1;
        if(!unsuitable)break;
        status=scr_track_advance(&s->track,1,&segment);if(status!=SCR_OK)return status;
    }
    if(attempts==g[0xe31a])return SCR_BAD_TRACK;
    memset(g+0xd5cc,0,0xd65eu-0xd5ccu);
    g[0xd4df]=0xf0;
    status=scr_track_load_segment(&s->track,segment);if(status!=SCR_OK)return status;
    coordinate=g[0xde88u+segment];g[0xd4d5]=coordinate&15u;g[0xd4d6]=coordinate>>4;
    w16(g,0xd5da,0);w16(g,0xd5e2,0);
    w16(g,0xd5d8,(uint16_t)((unsigned)(coordinate&15u)*128u+64u));
    w16(g,0xd5e0,(uint16_t)((unsigned)(coordinate>>4)*128u+64u));
    g[0xd5dc]=4;
    yaw=(uint8_t)(g[0xd54a]^g[0xd532]);
    if(g[0xd486]==4u || g[0xd486]==10u)yaw=(uint8_t)(yaw+0x20u);
    g[0xd5e6]=yaw;
    status=scr_contact_run(&s->physics,SCR_CONTACT_CAMERA_TRANSFORM);if(status!=SCR_OK)return status;
    status=scr_contact_apply_geometry(&s->track);if(status!=SCR_OK)return status;
    status=scr_contact_run(&s->physics,SCR_CONTACT_ROAD_BOUNDARIES);if(status!=SCR_OK)return status;
    status=scr_simulation_physics(s,events);if(status!=SCR_OK)return status;
    w16(g,0xd5de,0);w16(g,0xd5dc,0x10);rear=r32(g,0xd5ac);
    if(g[0xd4c4]) {w32(g,0xd5dc,(rear<<9)+0x180000u);g[0xd4df]=0xe6;}
    w16(g,0xd55e,(uint16_t)(rear>>2));
    status=scr_contact_run(&s->physics,SCR_CONTACT_CAMERA_LATERAL_OFFSET);if(status!=SCR_OK)return status;
    for(feature=0;feature<3;++feature) {w32(g,0xd5a4u+feature*4u,0x1000);w32(g,0xd594u+feature*4u,0x1000);}
    w32(g,0xd61a,0);w16(g,0xd61e,0);
    status=scr_contact_run(&s->physics,SCR_CONTACT_CAMERA_TRANSFORM);if(status!=SCR_OK)return status;
    g[0xd4ea]=0xb0;g[0xd4e9]=(uint8_t)(8u/s->physics.frame_multiplier);
    return SCR_OK;
}

scr_status scr_simulation_prepare_local_frame(scr_simulation *s,
    scr_simulation_opponent_frame opponent,void *context) {
    uint8_t *g,coordinate=0,segment=0;
    int outside;
    scr_status status;
    if(!s || !s->physics.data || s->physics.data!=s->track.data)return SCR_BAD_ARGUMENT;
    if(s->physics.size<SCR_DATA_SIZE || s->track.size<SCR_DATA_SIZE)return SCR_BAD_SIZE;
    g=s->physics.data;
    if(g[0x4953c] || ((g[0xe322]&0x80u) && !opponent))return SCR_BAD_ARGUMENT;
    status=scr_contact_run(&s->physics,SCR_CONTACT_CAMERA_TRANSFORM);if(status!=SCR_OK)return status;
    g[0xd4ae]=0;g[0xd45c]=0;g[0xd47f]=0;w16(g,0xd512,0xffff);g[0xd4ba]=0;
    g[0xd4d5]=0;g[0xd4d6]=0;
    status=scr_track_lookup_grid(&s->track,&coordinate,&segment,&outside);if(status!=SCR_OK)return status;
    if(!outside && segment==0xffu) {
        status=scr_track_adjust_grid(&s->track,coordinate,g[0xd407],g[0xd409],&coordinate,&segment);
        if(status!=SCR_OK)return status;
    }
    if(outside || segment==0xffu) {
        g[0xd49c]=0xc0;
        if(g[0xe322]&0x80u){status=opponent(context,1);if(status!=SCR_OK)return status;}
        g[0xd40e]=g[0xd49f];w16(g,0xd526,r16(g,0xd528));g[0xd458]=g[0xd49e];
    } else {
        g[0xd485]=segment;
        status=scr_contact_apply_geometry(&s->track);if(status!=SCR_OK)return status;
        status=scr_contact_run(&s->physics,SCR_CONTACT_ROAD_BOUNDARIES);if(status!=SCR_OK)return status;
        g[0xd41c]=g[0xd485];if(!(g[0xd49c]&0x40u))g[0xd49b]=g[0xd485];
        status=scr_track_position(&s->track);if(status!=SCR_OK)return status;
        g[0xd49f]=g[0xd40e];w16(g,0xd528,r16(g,0xd526));g[0xd49e]=g[0xd458];
        if(g[0xe322]&0x80u){status=opponent(context,0);if(status!=SCR_OK)return status;}
    }
    return SCR_OK;
}

scr_status scr_simulation_prepare_frame(scr_simulation *s) {
    return scr_simulation_prepare_local_frame(s,NULL,NULL);
}

scr_status scr_simulation_physics(scr_simulation *s,scr_dynamics_events *events) {
    scr_status status;
    if(!s || !events || !s->physics.data || s->track.data!=s->physics.data)return SCR_BAD_ARGUMENT;
    if(s->physics.size<SCR_DATA_SIZE || s->track.size<SCR_DATA_SIZE)return SCR_BAD_SIZE;
    if(!s->physics.data[0xe31a] || s->physics.data[0xe31a]>SCR_MAX_SEGMENTS ||
        s->physics.data[0xd41c]>=s->physics.data[0xe31a])return SCR_BAD_TRACK;
    events->count=0;s->last_stage=0;
#define RUN(call) do {++s->last_stage;status=(call);if(status!=SCR_OK)return status;}while(0)
#define PHYSICS(operation) RUN(scr_physics_run(&s->physics,(operation)))
    PHYSICS(SCR_PHYSICS_MATRICES);
    PHYSICS(SCR_PHYSICS_WHEEL_CORNERS);
    RUN(scr_contact_update_heights(&s->track));
    PHYSICS(SCR_PHYSICS_EXPECTED_HEIGHTS);
    PHYSICS(SCR_PHYSICS_WORLD_TO_LOCAL);
    RUN(scr_contact_run(&s->physics,SCR_CONTACT_WHEEL_SPEED));
    PHYSICS(SCR_PHYSICS_VIEW_ANGLES);
    RUN(scr_dynamics_run(&s->physics,SCR_DYNAMICS_SUSPENSION,events));
    if(s->physics.data[0xd472]) {
        PHYSICS(SCR_PHYSICS_ORIENTATION);
        RUN(scr_dynamics_steering(&s->physics,&s->track));
        PHYSICS(SCR_PHYSICS_SECONDARY_COORDINATES);
        PHYSICS(SCR_PHYSICS_COLLISION_DRAG);
        PHYSICS(SCR_PHYSICS_DAMPING);
        PHYSICS(SCR_PHYSICS_ANGULAR_VELOCITY);
        PHYSICS(SCR_PHYSICS_TERTIARY_COORDINATES);
    }
    PHYSICS(SCR_PHYSICS_VELOCITY);
    PHYSICS(SCR_PHYSICS_WORLD_POSITION);
#undef PHYSICS
#undef RUN
    return SCR_OK;
}
