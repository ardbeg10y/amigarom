#include "scr_controls.h"
#include "scr_physics.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define CHECK(test) do {if(!(test)){fprintf(stderr,"FAIL line%d: %s\n",__LINE__,#test);exit(1);}}while(0)
int main(void) {
    uint8_t *g=calloc(SCR_DATA_SIZE,1),*reference=calloc(SCR_DATA_SIZE,1);
    scr_controls_events event;scr_input input;scr_physics physics;uint16_t random_value;
    unsigned i;
    CHECK(g && reference);
    CHECK(scr_controls_turbo(NULL,SCR_DATA_SIZE,0,&event)==SCR_BAD_ARGUMENT);
    CHECK(scr_controls_turbo(g,SCR_DATA_SIZE-1,0,&event)==SCR_BAD_SIZE);
    g[0xd495]=0x99;g[0xe320]=0x10;
    CHECK(scr_controls_fuel(g,SCR_DATA_SIZE,0x99,0,&event)==SCR_OK);
    CHECK(g[0xe320]==9 && event.redraw_fuel && event.hud_digits[0]==0 && event.hud_digits[1]==9);
    CHECK(event.hud_controls[0]==31 && event.hud_controls[1]==9 && event.hud_controls[2]==22);
    CHECK(event.hud_horizontal_offset==4 && event.hud_y_offset==2);
    g[0xe320]=0x98;CHECK(scr_controls_fuel(g,SCR_DATA_SIZE,2,0,&event)==SCR_OK && g[0xe320]==0);
    g[0xe320]=0x50;g[0xd495]=0x40;
    CHECK(scr_controls_fuel(g,SCR_DATA_SIZE,1,0,&event)==SCR_OK && g[0xe320]==0x40);
    CHECK(scr_controls_fuel(g,SCR_DATA_SIZE,0x99,0x10000,&event)==SCR_OK && g[0xe320]==0x40);
    g[0xe320]=1;g[0xd4a8]=0x80;g[0xd43d]=0;g[0xd3fe]=5;g[0xd62a]=0x80;g[0xd62b]=1;
    CHECK(scr_controls_turbo(g,SCR_DATA_SIZE,0,&event)==SCR_OK);
    CHECK(!g[0xe320] && g[0xd462]==0x80 && g[0xd43d]==5 && !g[0xd62a] && g[0xd62b]==2);
    CHECK(scr_controls_turbo(g,SCR_DATA_SIZE,0,&event)==SCR_OK && !g[0xd462] && !event.redraw_fuel);
    g[0xe320]=0x20;g[0xd4cd]=0x80;g[0xd43d]=0;g[0xd62a]=1;g[0xd62b]=3;
    CHECK(scr_controls_turbo(g,SCR_DATA_SIZE,0,&event)==SCR_OK);
    CHECK(g[0xe320]==0x20 && !g[0xd43d] && !event.redraw_fuel && g[0xd62a]==2 && g[0xd62b]==6);
    memset(g,0,SCR_DATA_SIZE);g[0xe320]=0x10;g[0xd495]=0x99;g[0xd3fe]=5;
    g[0xd3fa]=9;g[0xd3fb]=37;g[0xd47e]=1;g[0x52586]=7;
    for(i=0;i<5u;++i){g[0x5143au+i]=(uint8_t)(0x20u+i);g[0x53ea2u+i]=(uint8_t)(1u+i*47u);}
    scr_input_reset(&input);CHECK(scr_input_rawkey(&input,0x24)==SCR_KEY_MATRIX_CHANGED);
    memcpy(reference,g,SCR_DATA_SIZE);
    CHECK(scr_physics_init(&physics,reference,SCR_DATA_SIZE,0)==SCR_OK);
    CHECK(scr_physics_random(&physics,&random_value)==SCR_OK);
    CHECK(scr_controls_poll(g,SCR_DATA_SIZE,&input,0,&event)==SCR_OK);
    CHECK(g[0xd447]==0x11 && !g[0xd470] && g[0xd4a8]==0x80 && g[0xd462]==0x80);
    CHECK(g[0xd62a]==74 && g[0xd62b]==18 && g[0xe320]==9 && event.redraw_fuel);
    CHECK(!memcmp(g+0x53ea2,reference+0x53ea2,5));
    CHECK(g[0x52586]==7 && g[0x3d6+0x24]==0xb3 && g[0xd18e]==0xff);
    scr_input_reset(&input);scr_input_set_joystick(&input,SCR_INPUT_UP);g[0x52586]=0xff;
    CHECK(scr_controls_poll(g,SCR_DATA_SIZE,&input,0,&event)==SCR_OK);
    CHECK(g[0xd447]==1 && g[0xd470]==16 && g[0x52586]==0 && !g[0xd462]);
    g[0x4953c]=1;CHECK(scr_controls_poll(g,SCR_DATA_SIZE,&input,0,&event)==SCR_BAD_ARGUMENT);
    free(reference);free(g);puts("BCD fuel, boost timing, input bridge and shared RNG checks passed");return 0;
}
