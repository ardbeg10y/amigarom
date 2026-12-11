/* Original StuntCarRacer.s tag1.1 once-per-display race state. Font/masked-object
 * drawing and pixel-dependent damage feedback are explicit command boundaries.
 */
#include "scr_race.h"
#include <string.h>
enum {
    TEMP3=0xd41a,TEMP4=0xd41b,SEGMENTS=0xd41c,CROSSING=0xd41e,LAPS=0xd420,
    FORCE=0xd44f,DAMAGE_ACTIVE=0xd454,BLINK_TIMER=0xd46c,TEXT_X=0xd46d,TEXT_Y=0xd46e,
    SYNC=0xd46f,MAJOR_TIMER=0xd473,RACE_CHECK=0xd475,CONNECTION=0xd476,WHEEL=0xd47e,
    BLINK=0xd488,UNUSED2=0xd48c,MESSAGE_ACTIVE=0xd48e,MAX_LAPS=0xd499,OFF_TRACK=0xd49c,
    FRAMES=0xd4a9,COMPLETE=0xd4af,DISPLAY_FLAGS=0xd4b1,WINNER=0xd4b2,OUTCOME=0xd4b4,
    DAMAGE_TARGET=0xd4b6,GLOBAL_FRAME=0xd4c9,LAP_DISPLAY=0xd4cc,THROTTLE=0xd4cd,
    THROTTLE_ACC=0xd4cf,UNUSED1=0xd4de,START=0xd4df,TEMP5=0xd4e4,
    COMPRESSION=0xd53a,DISTANCE=0xd53e,HOLE=0xe2cf,FINISH=0xe31d,SELECTED=0xe322,
    BEST_LAP=0xe323,BEST_RACE=0xe324,OPPONENT_ID=0xe329,LAP_LINE=0xe332,
    PACKET=0x4953a,NETWORK=0x4953c,MINUTES=0xe208,SECONDS=0xe220,SUBSECONDS=0xe238,
    PLAYER_ID=0x50479,NAMES=0x105ab,MENU_NAMES=0x5047f,CREAK_TIMER=0x52fdb,
    MESSAGE_MODE=0x4ff5a,MESSAGE_INDEX=0x4ff5b,SAMPLE4_VOLUME=0xd015
};
static uint16_t r16(const uint8_t *g,size_t p){return (uint16_t)(((unsigned)g[p]<<8)|g[p+1]);}
static int neg8(uint8_t v){return (v&0x80u)!=0;}
static uint8_t bcdadd(uint8_t a,uint8_t b,unsigned *carry) {
    unsigned value=(unsigned)a+b+*carry;
    if((a&15u)+(b&15u)+*carry>9u)value+=6u;
    *carry=value>0x99u;if(*carry)value+=0x60u;return (uint8_t)value;
}
static uint8_t bcdsub(uint8_t a,uint8_t b) {
    int value=(int)a-b;
    if((a&15u)<(b&15u))value-=6;
    if(value<0)value-=0x60;
    return (uint8_t)value;
}
static scr_status begin(scr_race *r,scr_race_events *events) {
    if(!r || !r->data || !events)return SCR_BAD_ARGUMENT;
    if(r->size<SCR_DATA_SIZE)return SCR_BAD_SIZE;
    r->fault=SCR_OK;memset(events,0,sizeof(*events));return SCR_OK;
}
static void emit(scr_race *r,scr_race_events *e,scr_race_event_kind kind,unsigned d0,unsigned d1,unsigned d2) {
    scr_race_event *event;
    if(e->count>=SCR_RACE_MAX_EVENTS){r->fault=SCR_BAD_SIZE;return;}
    event=&e->event[e->count++];event->kind=kind;event->d0=(uint8_t)d0;event->d1=(uint8_t)d1;event->d2=(uint8_t)d2;
    event->horizontal_offset=r->data[TEXT_X];event->y_offset=r->data[TEXT_Y];
    event->cursor_column=r->data[0x4b13e];event->cursor_row=r->data[0x4b13f];
    event->transparency=r->data[0xd4d3];event->rendering_index=r->data[0xd4e8];
    event->text_control_state=r->data[0x4b143];
    if(kind==SCR_RACE_CHARACTER || kind==SCR_RACE_DIGIT || kind==SCR_RACE_LAP_TIME || kind==SCR_RACE_CAR_ICON)e->gaps|=SCR_RACE_GAP_FONT_PIXELS;
}
scr_status scr_race_init(scr_race *r,uint8_t *g,size_t size,int ntsc) {
    if(!r || !g)return SCR_BAD_ARGUMENT;
    if(size<SCR_DATA_SIZE)return SCR_BAD_SIZE;
    r->data=g;r->size=size;r->frame_multiplier=(uint8_t)(ntsc?7:6);
    r->timestep=(uint8_t)(238u/r->frame_multiplier);r->fault=SCR_OK;return SCR_OK;
}
static void hud_lap(scr_race *r,scr_race_events *e) {
    emit(r,e,SCR_RACE_LAP_TIME,r->data[LAP_DISPLAY]?0x80u:0u,2,0);
}
static void lap_completion_timing(scr_race *r,scr_race_events *e,unsigned player) {
    uint8_t *g=r->data,icon=g[WINNER]?0x0bu:7u;
    g[UNUSED2]=icon;emit(r,e,SCR_RACE_CAR_ICON,icon==7u?0x11u:0x12u,player,icon);
    emit(r,e,SCR_RACE_LAP_TIME,0x80,3,2);
}
static void increment(scr_race *r,unsigned player,uint8_t delta,scr_race_events *e) {
    uint8_t *g=r->data,value;unsigned carry=0;
    value=bcdadd(delta,g[SUBSECONDS+player],&carry);g[SUBSECONDS+player]=value;
    if(!carry)return;
    value=bcdadd(g[SECONDS+player],0,&carry);g[SECONDS+player]=value;
    if(value>=0x60u){
        g[SECONDS+player]=0;carry=0;value=bcdadd(g[MINUTES+player],1,&carry);
        if(neg8(value) || value<10u)g[MINUTES+player]=value;
    }
    if(!player && !g[LAP_DISPLAY] && g[LAPS])hud_lap(r,e);
}
static void update_lap(scr_race *r,unsigned player,scr_race_events *e) {
    unsigned i,carry=0;uint8_t delta=0x14;
    if(r->data[THROTTLE])return;
    for(i=1;i<r->data[FRAMES];++i)delta=bcdadd(delta,0x14,&carry);
    increment(r,player,delta,e);
}
static void save_lap(uint8_t *g){g[0x4956b]=g[MINUTES];g[0x4956c]=g[SECONDS];g[0x4956d]=g[SUBSECONDS];}
static int compare_copy(uint8_t *g,unsigned from,unsigned to) {
    const unsigned table[3]={MINUTES,SECONDS,SUBSECONDS};unsigned i;
    for(i=0;i<3u;++i){
        uint8_t a=g[table[i]+from],b=g[table[i]+to];
        if(a<b)break;
        if(a>b)return 0;
    }
    if(i==3u)return 0;
    for(i=0;i<3u;++i)g[table[i]+to]=g[table[i]+from];
    return 1;
}
static void add_lap(uint8_t *g,unsigned from,unsigned to) {
    unsigned carry=0;uint8_t value;
    g[SUBSECONDS+to]=bcdadd(g[SUBSECONDS+to],g[SUBSECONDS+from],&carry);
    value=bcdadd(g[SECONDS+to],g[SECONDS+from],&carry);
    if(carry || value>=0x60u){value=bcdsub(value,0x60);carry=1;}else carry=0;
    g[SECONDS+to]=value;g[MINUTES+to]=bcdadd(g[MINUTES+to],g[MINUTES+from],&carry);
}
static void copy_name(uint8_t *g,unsigned position) {
    unsigned i,source=(uint8_t)(g[PLAYER_ID]*16u);
    g[TEMP4]=12;
    for(i=0;i<12u;++i){g[MENU_NAMES+(uint8_t)(position+i)]=g[NAMES+(uint8_t)(source+i)];--g[TEMP4];}
}
static void records(scr_race *r,unsigned player) {
    uint8_t *g=r->data;unsigned id=g[PLAYER_ID],slot;
    if(id>=12u){r->fault=SCR_BAD_ARGUMENT;return;}
    if(compare_copy(g,player,12))g[BEST_LAP]=(uint8_t)id;
    if(compare_copy(g,player,14)){copy_name(g,0xc9);g[DISPLAY_FLAGS]|=0x41u;}
    (void)compare_copy(g,player,id);slot=id+12u;add_lap(g,player,slot);
    if(g[LAPS]!=4u)return;
    if(compare_copy(g,slot,13))g[BEST_RACE]=(uint8_t)id;
    if(compare_copy(g,slot,15)){copy_name(g,0xd6);g[DISPLAY_FLAGS]|=0x81u;}
}
static void opponent_lap(scr_race *r,unsigned player,scr_race_events *e) {
    uint8_t *g=r->data,value;unsigned product;
    if(g[0xd40au+player*2u])return;
    value=(uint8_t)(g[0xd40bu+player*2u]^0xffu);g[TEMP3]=value;
    product=(unsigned)value*13u;g[TEMP4]=(uint8_t)product;value=(uint8_t)(product>>8);
    if(value>=10u)value=(uint8_t)(value+6u);
    increment(r,player,value,e);
}
static void check_lap(scr_race *r,unsigned player,scr_race_events *e) {
    uint8_t *g=r->data,value;
    if(!player && (g[OFF_TRACK]&0x40u))return;
    value=g[SEGMENTS+player];
    if(g[CROSSING+player]&0x80u){if(value==g[FINISH])g[CROSSING+player]=0;return;}
    if(value!=g[LAP_LINE])return;
    g[CROSSING+player]=0x80;++g[LAPS+player];
    if(g[LAPS+player]!=1u && (!g[NETWORK] || !player || !g[CONNECTION]))opponent_lap(r,player,e);
    if(g[NETWORK] && player==1u && g[LAPS+1]!=1u){
        g[0x499d6]=g[LAPS];g[0x499d7]=g[PLAYER_ID];g[LAPS]=g[LAPS+1];g[PLAYER_ID]=g[OPPONENT_ID];
        records(r,player);g[LAPS]=g[0x499d6];g[PLAYER_ID]=g[0x499d7];
    }
    if(!player){
        if(g[LAPS]!=1u){records(r,0);g[LAP_DISPLAY]=(uint8_t)(27u*r->frame_multiplier);hud_lap(r,e);save_lap(g);}
        g[TEMP5]=(uint8_t)player;
        emit(r,e,SCR_RACE_CHARACTER,31,player,0);emit(r,e,SCR_RACE_CHARACTER,6,player,0);emit(r,e,SCR_RACE_CHARACTER,22,player,0);
        g[TEXT_X]=2;g[TEXT_Y]=2;emit(r,e,SCR_RACE_DIGIT,g[LAPS],player,0);g[TEXT_X]=0;g[TEXT_Y]=0;
    }
    if(g[LAPS+player]!=1u && compare_copy(g,player,2)){
        /* LSR.B #1 followed by ROXR.B #2: original player bit0 -> bit6. */
        g[WINNER]=(uint8_t)(player<<6);
        if(g[WINNER]){g[LAP_DISPLAY]=0;lap_completion_timing(r,e,player);}
    }
    g[MINUTES+player]=0;g[SECONDS+player]=0;g[SUBSECONDS+player]=0;
}
static int tie_negative(const uint8_t *g) {
    uint8_t value=(uint8_t)(g[LAPS+1]-g[LAPS]),player,opponent;
    uint16_t distance;
    if(value)return neg8(value);
    player=(uint8_t)(g[SEGMENTS]-g[LAP_LINE]);if(g[SEGMENTS]<g[LAP_LINE])player=(uint8_t)(player+g[0xe31a]);
    opponent=(uint8_t)(g[SEGMENTS+1]-g[LAP_LINE]);if(g[SEGMENTS+1]<g[LAP_LINE])opponent=(uint8_t)(opponent+g[0xe31a]);
    value=(uint8_t)(opponent-player);if(value)return neg8(value);
    distance=r16(g,DISTANCE);if(distance)return (distance&0x8000u)!=0;
    return neg8(g[NETWORK]);
}
static void check_completion(scr_race *r,scr_race_events *e) {
    uint8_t *g=r->data;int player;
    for(player=1;player>=0;--player){
        if(!g[COMPLETE] && g[LAPS+(unsigned)player]==g[MAX_LAPS]){
            uint8_t icon=tie_negative(g)?7u:0x0bu,message;
            g[COMPLETE]=g[LAPS+(unsigned)player];if(!g[BLINK_TIMER])g[BLINK_TIMER]=0x2c;
            g[UNUSED1]=icon;emit(r,e,SCR_RACE_CAR_ICON,icon==7u?15u:16u,(unsigned)player,icon);
            if(icon==0x0bu){g[OUTCOME]=0x80;message=0x1c;}
            else message=neg8(g[SELECTED])?8u:0x54u;
            g[MESSAGE_ACTIVE]=0x80;g[MESSAGE_INDEX]=message;g[MESSAGE_MODE]=4;
            emit(r,e,SCR_RACE_MESSAGE,4,(unsigned)player,message);
        }
        g[OUTCOME]=(uint8_t)((g[OUTCOME]&0xbfu)|g[WINNER]);
    }
}
static void blink(uint8_t *g) {
    uint8_t value=g[BLINK_TIMER];
    if(!value)return;
    if(!neg8(value)){
        g[BLINK]=(value>>2)&1u;
        if(!g[START] && !g[WHEEL] && value<6u)return;
        if(neg8(g[THROTTLE]))return;
        --g[BLINK_TIMER];if(g[BLINK_TIMER])return;
    }
    g[SYNC]=0x80;g[BLINK_TIMER]=0x80;
}
scr_status scr_race_frame(scr_race *r,scr_race_events *e) {
    uint8_t *g;unsigned sum;scr_status status=begin(r,e);
    if(status!=SCR_OK)return status;
    g=r->data;++g[GLOBAL_FRAME];sum=(unsigned)g[THROTTLE_ACC]+r->timestep;
    g[THROTTLE_ACC]=(uint8_t)sum;g[THROTTLE]=sum>255u?0:0xff;
    if(g[LAP_DISPLAY]){
        if(g[LAP_DISPLAY]<=g[FRAMES]){g[LAP_DISPLAY]=0;lap_completion_timing(r,e,g[FRAMES]);}
        else g[LAP_DISPLAY]=(uint8_t)(g[LAP_DISPLAY]-g[FRAMES]);
    }
    if(neg8(g[SELECTED])){
        if(!g[NETWORK]){update_lap(r,1,e);check_lap(r,1,e);}
        else if(!g[PACKET]){if(!g[CONNECTION])update_lap(r,1,e);check_lap(r,1,e);}
    }
    update_lap(r,0,e);save_lap(g);check_lap(r,0,e);check_completion(r,e);
    if(neg8(g[RACE_CHECK]))blink(g);
    blink(g);return r->fault;
}
static scr_status damage(scr_race *r,scr_race_events *e,scr_race_damage_feedback feedback,void *context) {
    uint8_t *g,value,original;unsigned sum;int minor=0;scr_status status=begin(r,e);
    if(status!=SCR_OK)return status;
    g=r->data;
    if(g[DAMAGE_ACTIVE]){
        sum=(unsigned)g[FORCE]+g[FORCE+1];value=(uint8_t)((sum>>1)&255u);
        sum=(unsigned)value+g[FORCE+2];g[DAMAGE_TARGET]=(uint8_t)((sum>>1)&255u);
        if(feedback) {
            status=feedback(context);if(status!=SCR_OK)return status;
        } else {
            e->gaps|=SCR_RACE_GAP_DAMAGE_PIXEL_FEEDBACK;emit(r,e,SCR_RACE_DAMAGE_FEEDBACK,g[DAMAGE_TARGET],0,0);
        }
    }
    original=g[MAJOR_TIMER];
    if(original){
        value=original<g[FRAMES]?original:g[FRAMES];g[MAJOR_TIMER]=(uint8_t)(original-value);
        if(original==0xffu){emit(r,e,SCR_RACE_EXISTING_HOLE,0,0,g[HOLE]);minor=1;}
        else if(g[DAMAGE_ACTIVE])minor=1;
        else return r->fault;
    }else{
        if(!g[DAMAGE_ACTIVE])return r->fault;
        if(r16(g,COMPRESSION)>=0x1400u && g[HOLE]){
            --g[HOLE];emit(r,e,SCR_RACE_NEW_HOLE,0,0,g[HOLE]);g[MAJOR_TIMER]=0xff;
            emit(r,e,SCR_RACE_SAMPLE,5,0,0);g[DAMAGE_ACTIVE]=0;return r->fault;
        }
        minor=1;
    }
    if(minor && !g[CREAK_TIMER]){
        value=g[COMPRESSION];if(value<7u)value=7;
        value=(uint8_t)(value*4u);if(value>=0x40u)value=0x40;
        g[SAMPLE4_VOLUME]=value;g[CREAK_TIMER]=(uint8_t)(r->frame_multiplier==7u?20:17);
        emit(r,e,SCR_RACE_SAMPLE,4,0,0);
    }
    g[DAMAGE_ACTIVE]=0;return r->fault;
}
scr_status scr_race_damage(scr_race *r,scr_race_events *e){return damage(r,e,NULL,NULL);}
scr_status scr_race_damage_rendered(scr_race *r,scr_race_events *e,scr_race_damage_feedback feedback,void *context){
    if(!feedback)return SCR_BAD_ARGUMENT;
    return damage(r,e,feedback,context);
}
scr_status scr_race_update_lap(scr_race *r,unsigned player,scr_race_events *e){scr_status s=begin(r,e);if(s!=SCR_OK)return s;if(player>=24u)return SCR_BAD_ARGUMENT;update_lap(r,player,e);return r->fault;}
scr_status scr_race_increment_timer(scr_race *r,unsigned player,uint8_t delta,scr_race_events *e){scr_status s=begin(r,e);if(s!=SCR_OK)return s;if(player>=24u)return SCR_BAD_ARGUMENT;increment(r,player,delta,e);return r->fault;}
scr_status scr_race_check_lap(scr_race *r,unsigned player,scr_race_events *e){scr_status s=begin(r,e);if(s!=SCR_OK)return s;if(player>1u)return SCR_BAD_ARGUMENT;check_lap(r,player,e);return r->fault;}
scr_status scr_race_check_completion(scr_race *r,scr_race_events *e){scr_status s=begin(r,e);if(s!=SCR_OK)return s;check_completion(r,e);return r->fault;}
scr_status scr_race_blink(scr_race *r,scr_race_events *e){scr_status s=begin(r,e);if(s!=SCR_OK)return s;blink(r->data);return SCR_OK;}
