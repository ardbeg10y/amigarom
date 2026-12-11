/* StuntCarRacer.s tag1.1 updateBoostFuelDisplay/updateTurboBoostSystem and
 * native byte-state binding for the independently verified input translation.
 */
#include "scr_controls.h"
#include "scr_physics.h"
#include <string.h>

enum {
    RATE=0xd3fe,TIMER=0xd43d,FLAGS=0xd447,BOOST=0xd462,
    TEXT_X=0xd46d,TEXT_Y=0xd46e,RACE_ACTIVE=0xd470,WHEEL=0xd47e,
    MAX_FUEL=0xd495,ACCEL=0xd4a8,STEERING=0xd4c6,THROTTLE=0xd4cd,
    START=0xd4df,WRECK=0xd5a2,GAS=0xd62a,VELOCITY_Z=0xd630,FUEL=0xe320,
    NETWORK=0x4953c,DISPLAY=0x4f024,BINDINGS=0x5143a,CIPHER=0x52586,
    KEYBOARD=0x3d6,JOYSTICK=0xd18e
};
static scr_status valid(uint8_t *g,size_t size,scr_controls_events *e) {
    if(!g || !e)return SCR_BAD_ARGUMENT;
    if(size<SCR_DATA_SIZE)return SCR_BAD_SIZE;
    memset(e,0,sizeof(*e));e->input_flags=g[FLAGS];return SCR_OK;
}
static uint8_t abcd(uint8_t a,uint8_t b) {
    unsigned value=(unsigned)a+b;
    if((a&15u)+(b&15u)>9u)value+=6u;
    if(value>0x99u)value+=0x60u;
    return (uint8_t)value;
}
static void fuel(uint8_t *g,uint8_t delta,uint32_t infinite,scr_controls_events *e) {
    uint8_t value;
    if(!infinite){
        value=abcd(delta,g[FUEL]);
        if(value>=g[MAX_FUEL])value=g[MAX_FUEL];
        g[FUEL]=value;
    }
    e->redraw_fuel=1;e->fuel_bcd=g[FUEL];
    e->hud_controls[0]=0x1f;e->hud_controls[1]=9;e->hud_controls[2]=0x16;
    e->hud_horizontal_offset=4;e->hud_y_offset=2;
    e->hud_digits[0]=g[FUEL]>>4;e->hud_digits[1]=g[FUEL]&15u;
    g[TEXT_X]=0;g[TEXT_Y]=0;
}
static void turbo(uint8_t *g,uint32_t infinite,scr_controls_events *e) {
    uint16_t gas;
    if(g[RACE_ACTIVE] || g[WRECK] || (!(g[ACCEL]&0x80u) && !(g[FLAGS]&3u)) || !g[FUEL]){
        g[BOOST]=0;return;
    }
    if(!(g[THROTTLE]&0x80u)){
        g[TIMER]=(uint8_t)(g[TIMER]-1u);
        if(g[TIMER]&0x80u){g[TIMER]=g[RATE];fuel(g,0x99,infinite,e);}
    }
    g[BOOST]=0x80;
    gas=(uint16_t)(((unsigned)g[GAS]<<8)|g[GAS+1]);gas=(uint16_t)(gas<<1);
    g[GAS]=(uint8_t)(gas>>8);g[GAS+1]=(uint8_t)gas;
}
scr_status scr_controls_fuel(uint8_t *g,size_t size,uint8_t delta,uint32_t infinite,scr_controls_events *e) {
    scr_status status=valid(g,size,e);
    if(status!=SCR_OK)return status;
    fuel(g,delta,infinite,e);return SCR_OK;
}
scr_status scr_controls_turbo(uint8_t *g,size_t size,uint32_t infinite,scr_controls_events *e) {
    scr_status status=valid(g,size,e);
    if(status!=SCR_OK)return status;
    turbo(g,infinite,e);return SCR_OK;
}
scr_status scr_controls_player(uint8_t *g,size_t size,uint8_t flags,uint32_t infinite,scr_controls_events *e) {
    scr_player_controls p;
    scr_status status=valid(g,size,e);
    if(status!=SCR_OK)return status;
    g[FLAGS]=flags;e->input_flags=flags;
    p.wheel_movement_active=g[WHEEL];p.race_start_timer=g[START];p.local_velocity_z=g[VELOCITY_Z];
    p.post_wreck=g[WRECK];p.acceleration_state=g[ACCEL];
    p.gas_input_intensity=g[0xd3fa];p.gas_input_accumulator=g[0xd3fb];
    p.steering_direction=g[STEERING];p.race_active=g[RACE_ACTIVE];
    p.gas_output_intensity=g[GAS+1];p.gas_output_accumulator=g[GAS];
    (void)scr_input_process_player(flags,&p);
    g[STEERING]=p.steering_direction;g[RACE_ACTIVE]=p.race_active;g[ACCEL]=p.acceleration_state;
    g[GAS+1]=p.gas_output_intensity;g[GAS]=p.gas_output_accumulator;
    turbo(g,infinite,e);return SCR_OK;
}
scr_status scr_controls_poll(uint8_t *g,size_t size,scr_input *input,uint32_t infinite,scr_controls_events *e) {
    scr_physics physics;
    uint8_t flags;
    uint16_t random_value;
    unsigned i;
    scr_status status=valid(g,size,e);
    if(status!=SCR_OK)return status;
    if(!input || g[NETWORK])return SCR_BAD_ARGUMENT;
    for(i=0;i<5u;++i)if(g[BINDINGS+i]>=SCR_KEYBOARD_SIZE)return SCR_BAD_ARGUMENT;
    memcpy(g+KEYBOARD,input->keyboard,SCR_KEYBOARD_SIZE);g[JOYSTICK]=input->joystick_active_low;
    status=scr_physics_init(&physics,g,size,0);if(status!=SCR_OK)return status;
    status=scr_physics_random(&physics,&random_value);if(status!=SCR_OK)return status;
    input->obfuscation_cipher_index=g[CIPHER];
    if(!scr_input_read_local(input,g+BINDINGS,g[DISPLAY],&flags))return SCR_BAD_ARGUMENT;
    g[CIPHER]=input->obfuscation_cipher_index;
    return scr_controls_player(g,size,flags,infinite,e);
}
