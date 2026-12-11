/* Real AROS PPC64 practice entry: uncapped presentation, timed simulation.
 * This is not the complete original game's main loop.
 */
#ifndef __AROS__
#error "AROS practice entry requires a real AROS SDK"
#endif
#include "scr_aros.h"
#include "scr_aros_audio.h"
#include "scr_aros_tcp_race.h"
#include "scr_loop.h"
#include "scr_session.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <errno.h>
#include <inttypes.h>
#include <exec/types.h>
#include <exec/ports.h>
#include <exec/io.h>
#include <devices/timer.h>
#include <dos/dos.h>

/* AROS startup.c honors this minimum before entering main. Source polygon
 * sorting has bounded local edge arrays that exceed a small Shell stack. */
ULONG __stack = 131072;

typedef struct {
    struct MsgPort *port;
    struct timerequest *request;
    uint64_t previous, phase;
    uint32_t frequency;
    unsigned hz, micro_phase;
    int opened, pending;
} frame_clock;

#define __TIMER_NOLIBBASE__
#define __TIMER_LIBBASE (timer->request->tr_node.io_Device)
#include <proto/exec.h>
#include <proto/timer.h>

static void clock_close(frame_clock *timer) {
    if(timer->pending){
        if(!CheckIO(&timer->request->tr_node))AbortIO(&timer->request->tr_node);
        (void)WaitIO(&timer->request->tr_node);timer->pending=0;
    }
    if(timer->opened){CloseDevice(&timer->request->tr_node);timer->opened=0;}
    if(timer->request){DeleteIORequest(&timer->request->tr_node);timer->request=NULL;}
    if(timer->port){DeleteMsgPort(timer->port);timer->port=NULL;}
}

static int clock_open(frame_clock *timer,unsigned hz) {
    struct EClockVal now;
    memset(timer,0,sizeof(*timer));timer->hz=hz;
    timer->port=CreateMsgPort();if(!timer->port)return 0;
    timer->request=(struct timerequest *)CreateIORequest(timer->port,sizeof(*timer->request));
    if(!timer->request)goto failure;
    if(OpenDevice((CONST_STRPTR)TIMERNAME,UNIT_MICROHZ,&timer->request->tr_node,0)!=0)goto failure;
    timer->opened=1;
    timer->frequency=(uint32_t)ReadEClock(&now);
    if(!timer->frequency || timer->port->mp_SigBit>=32u)goto failure;
    timer->previous=((uint64_t)now.ev_hi<<32)|now.ev_lo;
    return 1;
failure:
    clock_close(timer);return 0;
}

static void clock_arm(frame_clock *timer) {
    unsigned micro=1000000u/timer->hz;
    timer->micro_phase+=1000000u%timer->hz;
    if(timer->micro_phase>=timer->hz){timer->micro_phase-=timer->hz;++micro;}
    timer->request->tr_node.io_Command=TR_ADDREQUEST;
    timer->request->tr_node.io_Error=0;
    timer->request->tr_time.tv_secs=0;
    timer->request->tr_time.tv_micro=(ULONG)micro;
    SendIO(&timer->request->tr_node);timer->pending=1;
}

/* Returns -1 on clock failure, 0 before a display tick, 1 after one or more.
 * Fractional EClock ticks survive each wake. Whole frames wrap to the original
 * byte counter, including its 256-frame wrap; the loop owns source catch-up.
 */
static int clock_elapsed(frame_clock *timer,uint8_t *elapsed) {
    struct EClockVal value;
    uint64_t now,delta,scaled,whole;
    uint32_t frequency=(uint32_t)ReadEClock(&value);
    if(frequency!=timer->frequency || !frequency)return -1;
    now=((uint64_t)value.ev_hi<<32)|value.ev_lo;delta=now-timer->previous;
    timer->previous=now;
    /* Decompose before multiplying, so the subsecond phase cannot overflow. */
    scaled=(delta%frequency)*timer->hz+timer->phase;
    whole=(delta/frequency)*timer->hz+scaled/frequency;
    timer->phase=scaled%frequency;
    *elapsed=(uint8_t)whole;
    return whole?1:0;
}

static int parse_arguments(int argc,char **argv,const char **disk,int *track,int *ntsc,int *nosound) {
    char *end;
    unsigned long value;int i,has_track=0;
    if(argc<2 || argc>5)return 0;
    *disk=argv[1];*track= -1;*ntsc=0;*nosound=0;
    for(i=2;i<argc;++i){
        if(!strcmp(argv[i],"NTSC") || !strcmp(argv[i],"ntsc")){
            if(*ntsc)return 0;
            *ntsc=1;continue;
        }
        if(!strcmp(argv[i],"NOSOUND") || !strcmp(argv[i],"nosound")){
            if(*nosound)return 0;
            *nosound=1;continue;
        }
        if(has_track)return 0;
        errno=0;end=NULL;value=strtoul(argv[i],&end,10);
        if(errno || !end || end==argv[i] || *end || value>7u)return 0;
        *track=(int)value;has_track=1;
    }
    return 1;
}

static int load_disk(const char *path,uint8_t *disk) {
    FILE *file=fopen(path,"rb");
    size_t size;
    int tail,error,closed;
    if(!file){perror(path);return 0;}
    size=fread(disk,1,SCR_DISK_SIZE,file);tail=fgetc(file);error=ferror(file);closed=fclose(file);
    if(size!=SCR_DISK_SIZE || tail!=EOF || error || closed){
        fprintf(stderr,"Expected an intact %u-byte Disk.1 image\n",SCR_DISK_SIZE);return 0;
    }
    return 1;
}

static void synchronize_input(scr_input *destination,const scr_input *host) {
    uint8_t joystick=0;
    memcpy(destination->keyboard,host->keyboard,SCR_KEYBOARD_SIZE);
    if(host->keyboard[0x4c]==0xb3u)joystick|=SCR_INPUT_UP;
    if(host->keyboard[0x4d]==0xb3u)joystick|=SCR_INPUT_DOWN;
    if(host->keyboard[0x4f]==0xb3u)joystick|=SCR_INPUT_LEFT;
    if(host->keyboard[0x4e]==0xb3u)joystick|=SCR_INPUT_RIGHT;
    if(host->keyboard[0x40]==0xb3u)joystick|=SCR_INPUT_FIRE;
    destination->keyboard[0x4c]=0;destination->keyboard[0x4d]=0;
    destination->keyboard[0x4f]=0;destination->keyboard[0x4e]=0;destination->keyboard[0x40]=0;
    scr_input_set_joystick(destination,joystick);
}

static const char *screen_name(scr_session *session) {
    static const char *menus[]={"main menu","game mode","division","track selection",
        "storage","records","driver name","matchup","results","standings","promotion","track preview"};
    scr_session_phase phase=scr_session_current_phase(session);
    if(phase==SCR_SESSION_DRIVING)return "racing";
    if(phase==SCR_SESSION_FINISH)return "finish panel";
    if(phase==SCR_SESSION_QUIT)return "quit";
    return menus[scr_session_current_menu(session)];
}
static int rebase_clock(frame_clock *timer) {
    struct EClockVal value;
    if((uint32_t)ReadEClock(&value)!=timer->frequency)return 0;
    timer->previous=((uint64_t)value.ev_hi<<32)|value.ev_lo;timer->phase=0;
    return 1;
}
static int commit_session(scr_session *session,scr_aros_audio *sound,
    scr_practice_loop **audio_owner,frame_clock *timer,scr_input *input) {
    scr_status status;
    if(!scr_session_transition_pending(session))return 1;
    /* The session defers every loop replacement. Device IO must relinquish
     * its pointer into that loop's mixer before the pending action commits.
     */
    scr_aros_audio_close(sound);*audio_owner=NULL;
    status=scr_session_commit(session);
    if(status!=SCR_OK){fprintf(stderr,"Screen transition: %s\n",scr_status_string(status));return 0;}
    scr_input_reset(input);
    if(!rebase_clock(timer)){fputs("Cannot reset monotonic clock\n",stderr);return 0;}
    return 1;
}
int main(int argc,char **argv) {
    const char *disk_path,*last_screen=NULL;
    unsigned steps=0;
    int track= -1,ntsc=0,nosound=0,result=20,running=1,poll_result;
    uint64_t presented_frames=0,simulation_steps=0;
    uint8_t *disk=NULL,*game=NULL;
    scr_status status;
    scr_session *session=NULL;
    scr_practice_loop *loop=NULL,*audio_owner=NULL;
    scr_aros *window=NULL;
    scr_aros_result window_status;
    scr_aros_audio sound={0};
    scr_input host_input;
    frame_clock timer={0};
    ULONG timer_mask=0,signals;
    if (argc > 1 && (!strcmp(argv[1], "TCP") || !strcmp(argv[1], "tcp"))) {
        return scr_aros_tcp_race(argc - 1, argv + 1);
    }
    if (argc == 1) disk_path = "Disk.1";
    else if(!parse_arguments(argc,argv,&disk_path,&track,&ntsc,&nosound)){
        fputs("Usage: scr-game-aros [Disk.1 [track 0..7] [NTSC] [NOSOUND]]\n"
              "       scr-game-aros TCP host|join IPv4-address port [AUTO] [CONSOLE]\n", stderr);
        return 20;
    }
    if (track < 0) {
        int selection = scr_aros_race_menu(disk_path);
        if (selection <= 0) return selection < 0 ? 20 : 0;
    }
    disk=malloc(SCR_DISK_SIZE);game=malloc(SCR_DATA_SIZE);
    if(!disk || !game){fputs("Cannot allocate game buffers\n",stderr);goto cleanup;}
    if(!load_disk(disk_path,disk))goto cleanup;
    status=scr_load_disk(disk,SCR_DISK_SIZE,game,SCR_DATA_SIZE);
    if(status!=SCR_OK){fprintf(stderr,"Disk decode: %s\n",scr_status_string(status));goto cleanup;}
    session=scr_session_create(game,SCR_DATA_SIZE,ntsc,track,&status);
    if(!session){fprintf(stderr,"Session initialization: %s\n",scr_status_string(status));goto cleanup;}
    free(game);game=NULL;free(disk);disk=NULL;
    puts("Stunt Car Racer - native local racing");
    puts("Menus: arrows select, Return or Space confirms, Escape returns.");
    puts("Driving: arrows, Space boost, P pause, F6 trainer, Help lap completion.");
    puts("Escape leaves the race; F10 or the window close gadget quits.");
    puts("3D rendering uncapped; simulation retains PAL/NTSC timing.");
    puts("Use scr-whdload for legacy saves.");
    if(nosound)puts("Audio disabled by NOSOUND.");
    scr_input_reset(&host_input);
    window=scr_aros_open("Stunt Car Racer - AROS PPC64",640,400,&window_status);
    if(!window){fprintf(stderr,"Window: %s\n",scr_aros_result_string(window_status));goto cleanup;}
    {
        const uint8_t *rgb;
        status=scr_session_render(session,&rgb);
        if(status!=SCR_OK || scr_aros_present_rgb(window,rgb,SCR_RGB_SIZE)!=SCR_AROS_OK){fputs("Initial frame failed\n",stderr);goto cleanup;}
    }
    if(!clock_open(&timer,ntsc?60u:50u)){fputs("Cannot open monotonic timer.device clock\n",stderr);goto cleanup;}
    timer_mask=(ULONG)(UINT32_C(1)<<timer.port->mp_SigBit);clock_arm(&timer);
    result=0;
    while(running){
        scr_aros_event event;const uint8_t *rgb;uint8_t elapsed=0;int elapsed_status;
        scr_session_phase phase=scr_session_current_phase(session);
        ULONG mask=timer_mask|(ULONG)scr_aros_signal_mask(window)|
                   (ULONG)scr_aros_audio_signal_mask(&sound)|(ULONG)SIGBREAKF_CTRL_C;
        loop=scr_session_gameplay(session);
        signals=(phase==SCR_SESSION_DRIVING && !scr_practice_is_paused(loop))?SetSignal(0,mask):Wait(mask);
        if(signals&SIGBREAKF_CTRL_C)running=0;
        while((poll_result=scr_aros_poll(window,&host_input,&event))>0){
            if(event.kind==SCR_AROS_EVENT_CLOSE)running=0;
            if(event.kind==SCR_AROS_EVENT_RAWKEY && !event.repeated && event.rawkey<=0xffu){
                status=scr_session_rawkey(session,(uint8_t)event.rawkey,0);
                if(status!=SCR_OK){fprintf(stderr,"Menu input: %s\n",scr_status_string(status));result=20;running=0;}
            }
            if(loop && (event.key_action==SCR_KEY_TOGGLE_BOOST || event.key_action==SCR_KEY_WIN_RACE))
                scr_practice_trainer_action(loop,event.key_action);
            if(event.redraw_result!=SCR_AROS_OK){fputs("Window repaint failed\n",stderr);result=20;running=0;}
        }
        if(poll_result<0){fputs("Window event polling failed\n",stderr);result=20;running=0;}
        if(!running)break;
        if(!commit_session(session,&sound,&audio_owner,&timer,&host_input)){result=20;break;}
        if(scr_session_current_phase(session)==SCR_SESSION_QUIT)break;
        loop=scr_session_gameplay(session);phase=scr_session_current_phase(session);
        if(loop)synchronize_input(scr_practice_input(loop),&host_input);
        if(phase!=SCR_SESSION_DRIVING){scr_aros_audio_close(&sound);audio_owner=NULL;}
        else if(!nosound && audio_owner!=loop){
            if(scr_aros_audio_open(&sound,scr_practice_audio(loop),512)!=SCR_AROS_AUDIO_OK){
                fprintf(stderr,"Cannot open AHI stream (error %ld)\n",(long)sound.last_error);result=20;break;
            }
            audio_owner=loop;
        }
        if(timer.pending && CheckIO(&timer.request->tr_node)){
            LONG io_error=WaitIO(&timer.request->tr_node);timer.pending=0;
            if(io_error){fprintf(stderr,"Timer request failed: %ld\n",(long)io_error);result=20;break;}
            clock_arm(&timer);
        }
        steps=0;elapsed_status=clock_elapsed(&timer,&elapsed);
        if(elapsed_status<0){fputs("EClock frequency changed or became unavailable\n",stderr);result=20;break;}
        if(elapsed_status){
            status=scr_session_advance(session,elapsed,&steps);
            if(status!=SCR_OK){fprintf(stderr,"Race update: %s\n",scr_status_string(status));result=20;break;}
            simulation_steps+=steps;
        }
        if(!commit_session(session,&sound,&audio_owner,&timer,&host_input)){result=20;break;}
        loop=scr_session_gameplay(session);phase=scr_session_current_phase(session);
        if(phase!=SCR_SESSION_DRIVING){scr_aros_audio_close(&sound);audio_owner=NULL;}
        if(steps && loop)rgb=scr_practice_rgb(loop);
        else{
            status=scr_session_render(session,&rgb);
            if(status!=SCR_OK){fprintf(stderr,"Frame rendering: %s\n",scr_status_string(status));result=20;break;}
        }
        if(scr_aros_present_rgb(window,rgb,SCR_RGB_SIZE)!=SCR_AROS_OK){fputs("Frame presentation failed\n",stderr);result=20;break;}
        if(phase==SCR_SESSION_DRIVING)++presented_frames;
        {
            const char *screen=screen_name(session);
            if(screen!=last_screen){printf("Screen: %s\n",screen);last_screen=screen;}
        }
        if(audio_owner && scr_aros_audio_pump(&sound,NULL)!=SCR_AROS_AUDIO_OK){
            fprintf(stderr,"AHI stream failed (error %ld)\n",(long)sound.last_error);result=20;break;
        }
    }
cleanup:
    clock_close(&timer);scr_aros_audio_close(&sound);scr_aros_close(window);
    if(presented_frames)printf("Uncapped presentation: %" PRIu64 " frames; simulation: %" PRIu64 " steps\n",presented_frames,simulation_steps);
    if(session && scr_session_gameplay(session))printf("Omitted draw commands: %" PRIu64 "\n",scr_practice_omitted_draw_commands(scr_session_gameplay(session)));
    scr_session_destroy(session);free(game);free(disk);return result;
}
