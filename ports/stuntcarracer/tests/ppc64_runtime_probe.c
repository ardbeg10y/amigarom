/* Diagnostic for native target execution, independent of window/audio devices.
 * Compare the complete RGB byte stream's CRC with the same host-built probe.
 */
#include "scr_loop.h"
#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef __AROS__
#include <exec/types.h>
ULONG __stack = 131072;
#endif

static uint32_t crc32(const uint8_t *data,size_t size) {
    uint32_t value=UINT32_MAX;size_t i;unsigned bit;
    for(i=0;i<size;++i){value^=data[i];for(bit=0;bit<8u;++bit)
        value=(value>>1)^(UINT32_C(0xedb88320)&(uint32_t)(0u-(value&1u)));}
    return ~value;
}
int main(int argc,char **argv) {
    uint8_t *disk=NULL,*game=NULL;FILE *file;unsigned track,frame,rendered=0;int result=20;
    scr_audio *mixer=malloc(sizeof(*mixer));
    scr_status status;
    if(argc!=2){fputs("Usage: scr-runtime-probe Disk.1\n",stderr);goto end;}
    disk=malloc(SCR_DISK_SIZE);game=malloc(SCR_DATA_SIZE);if(!disk||!game||!mixer)goto end;
    file=fopen(argv[1],"rb");if(!file)goto end;
    {
        int ok=fread(disk,1,SCR_DISK_SIZE,file)==SCR_DISK_SIZE && fgetc(file)==EOF && !ferror(file);
        if(fclose(file)!=0)ok=0;
        if(!ok)goto end;
    }
    status=scr_load_disk(disk,SCR_DISK_SIZE,game,SCR_DATA_SIZE);if(status!=SCR_OK)goto end;
    printf("SCR_NATIVE_ABI pointer=%u u32=%u\n",(unsigned)sizeof(void *),(unsigned)sizeof(uint32_t));
    for(track=0;track<8u;++track){
        scr_practice_loop *loop=scr_practice_create(game,SCR_DATA_SIZE,track,0,&status);
        unsigned steps=0;
        if(!loop)goto end;
        scr_input_set_joystick(scr_practice_input(loop),SCR_INPUT_UP|SCR_INPUT_FIRE);
        for(frame=0;frame<800u;++frame){
            status=scr_practice_advance(loop,1,&steps);if(status!=SCR_OK||steps!=1u)break;
            if(frame<8u){
                const uint8_t *rgb;unsigned repeat;uint32_t first=0;
                uint32_t authoritative=crc32(scr_practice_rgb(loop),SCR_RGB_SIZE);
                memcpy(disk,scr_practice_state(loop),SCR_DATA_SIZE);*mixer=*scr_practice_audio(loop);
                for(repeat=0;repeat<2u;++repeat){
                    status=scr_practice_render(loop,&rgb);if(status!=SCR_OK)break;
                    if(!repeat)first=crc32(rgb,SCR_RGB_SIZE);
                    else if(first!=crc32(rgb,SCR_RGB_SIZE)){status=SCR_BAD_ARGUMENT;break;}
                    if(memcmp(disk,scr_practice_state(loop),SCR_DATA_SIZE)||
                       memcmp(mixer,scr_practice_audio(loop),sizeof(*mixer))||
                       authoritative!=crc32(scr_practice_rgb(loop),SCR_RGB_SIZE)){
                        status=SCR_BAD_ARGUMENT;break;
                    }
                    ++rendered;
                }
                if(status!=SCR_OK)break;
            }
        }
        if(frame!=800u||scr_practice_omitted_draw_commands(loop)){
            fprintf(stderr,"SCR_NATIVE_FAIL track=%u frame=%u status=%d\n",track,frame,(int)status);
            scr_practice_destroy(loop);goto end;
        }
        printf("SCR_NATIVE_TRACK %u CRC32=%08" PRIx32 " ticks=800\n",track,crc32(scr_practice_rgb(loop),SCR_RGB_SIZE));
        fflush(stdout);scr_practice_destroy(loop);
    }
    printf("SCR_NATIVE_RENDER_PASS frames=%u state_unchanged=1\n",rendered);
    puts("SCR_NATIVE_PASS all=8 ticks=6400");result=0;
end:
    free(mixer);free(game);free(disk);return result;
}
