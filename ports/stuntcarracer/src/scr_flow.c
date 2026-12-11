#include "scr_flow.h"
#include <string.h>

scr_status scr_flow_after_display(uint8_t *g,size_t size,int escape_pressed,
                                  scr_flow_result *result) {
    uint8_t timer,offtrack,moving,elapsed;
    if(!g || !result)return SCR_BAD_ARGUMENT;
    if(size<SCR_DATA_SIZE)return SCR_BAD_SIZE;
    if(g[0x4953c])return SCR_BAD_ARGUMENT;
    memset(result,0,sizeof(*result));
    timer=g[0xd4df];offtrack=g[0xd49c];moving=g[0xd47e];
    if((g[0xd46f]&g[0xd4c8]&0x80u) && !g[0xd4cc] && (timer || moving)) {
        g[0xd472]=0;
        if(!g[0xd4af]) {
            result->show_player2_icon=1;g[0xd4b4]=0xc0;
        }
        g[0xd4f4]=0xff;g[0xd4f5]=0xf8;g[0xd560]=0;
        if(g[0xd473]==0xffu)result->existing_hole=g[0xe2cf];
        g[0xd4c8]^=0x80u;g[0xd463]=0x80;g[0x4955b]=0x80;
        result->action=SCR_FLOW_GAME_OVER;return SCR_OK;
    }
    g[0xd4c8]^=0x80u;
    if(!timer && (offtrack&0x80u) && moving) {
        if((g[0xd5d0]&0x80u) || g[0xd5d0]<2u)g[0xd475]=offtrack;
        elapsed=g[0xd4a9];g[0xd441]=(uint8_t)((unsigned)g[0xd441]-elapsed);
        if(g[0xd441]&0x80u) {
            g[0xd441]=(uint8_t)((unsigned)g[0xd441]+elapsed);
            if(!g[0xd46c]) {
                result->action=SCR_FLOW_RESTART;result->restart_segment=g[0xd49b];
                return SCR_OK;
            }
        }
    }
    if((timer || (!(offtrack&0x80u) && moving)) && escape_pressed) {
        if(!g[0xd4af])g[0xd4b4]=0xc0;
        result->action=SCR_FLOW_RETURN_TO_MENU;
    }
    return SCR_OK;
}
