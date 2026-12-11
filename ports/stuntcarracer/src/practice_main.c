/* Headless native practice prototype, for integration/replay diagnostics.
 * Produces a real-track frame after scripted source input/physics updates.
 */
#include "scr_data.h"
#include "scr_loop.h"
#include <stdio.h>
#include <stdlib.h>
#ifdef __AROS__
#include <exec/types.h>
ULONG __stack = 131072;
#endif

int main(int argc,char **argv) {
    uint8_t *disk=NULL,*game=NULL;
    FILE *file;
    scr_practice_loop *loop=NULL;
    scr_status status=SCR_BAD_ARGUMENT;
    unsigned track=0,frames=300,frame,steps=0;
    int result=1;
    if(argc<3 || argc>5) {
        fprintf(stderr,"Usage: scr-practice Disk.1 frame.ppm [track0..7] [frames0..100000]\n"
                       "Headless practice diagnostic; local racing and menus are in scr-game-aros.\n");
        return 2;
    }
    if(argc>=4) {char *end;unsigned long value=strtoul(argv[3],&end,10);if(!*argv[3]||*end||value>7)return 2;track=(unsigned)value;}
    if(argc>=5) {char *end;unsigned long value=strtoul(argv[4],&end,10);if(!*argv[4]||*end||value>100000)return 2;frames=(unsigned)value;}
    disk=malloc(SCR_DISK_SIZE);game=malloc(SCR_DATA_SIZE);if(!disk||!game){status=SCR_NO_MEMORY;goto error;}
    file=fopen(argv[1],"rb");if(!file){perror(argv[1]);goto done;}
    if(fread(disk,1,SCR_DISK_SIZE,file)!=SCR_DISK_SIZE || fgetc(file)!=EOF || ferror(file)) {
        fclose(file);status=SCR_BAD_SIZE;goto error;
    }
    if(fclose(file)!=0){perror(argv[1]);goto done;}
    status=scr_load_disk(disk,SCR_DISK_SIZE,game,SCR_DATA_SIZE);if(status!=SCR_OK)goto error;
    loop=scr_practice_create(game,SCR_DATA_SIZE,track,0,&status);if(!loop)goto error;
    scr_input_set_joystick(scr_practice_input(loop),SCR_INPUT_UP|SCR_INPUT_FIRE);
    for(frame=0;frame<frames;++frame) {
        status=scr_practice_advance(loop,1,&steps);
        if(status!=SCR_OK){fprintf(stderr,"At frame %u: ",frame);goto error;}
    }
    file=fopen(argv[2],"wb");if(!file){perror(argv[2]);goto done;}
    {
        int ok=fprintf(file,"P6\n320 200\n255\n")>0 &&
            fwrite(scr_practice_rgb(loop),1,SCR_RGB_SIZE,file)==SCR_RGB_SIZE;
        if(fclose(file)!=0)ok=0;
        if(!ok){perror(argv[2]);goto done;}
    }
    printf("Native practice prototype: track%u, %u frames at%uHz, missing-feature mask0x%x\n",
           track,frames,scr_practice_hz(loop),scr_practice_missing_features(loop));
    printf("Wrote source practice frame %s\n",argv[2]);
    result=0;goto done;
error:
    fprintf(stderr,"%s\n",scr_status_string(status));
done:
    scr_practice_destroy(loop);free(game);free(disk);return result;
}
