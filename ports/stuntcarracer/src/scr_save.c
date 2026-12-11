#include "scr_save.h"
#include "scr_league.h"
#include <string.h>
_Static_assert(sizeof(scr_records)==512u,"record file layout must remain byte packed");
_Static_assert(SCR_LEAGUE_STATE_BYTES==27u,"season file layout requires a new version if changed");
/* Fixed byte layout is identical on little/big-endian and 32/64-bit hosts. */
typedef struct {size_t offset,length;} range;
static const range ranges[]={{0xe2b6,27},{0xe2d2,112},{0xe208,72},
    {0x105aa,192},{0x50476,9},{0x49572,2},{0x54fb8,5},{0x53ea2,5}};
static uint32_t crc32(const uint8_t *p,size_t size) {
    uint32_t crc=UINT32_MAX;size_t i;unsigned bit;
    for(i=0;i<size;++i){crc^=p[i];for(bit=0;bit<8u;++bit)
        crc=(crc>>1)^(UINT32_C(0xedb88320)&(uint32_t)(0u-(crc&1u)));}
    return ~crc;
}
static void put32(uint8_t *p,uint32_t value){p[0]=(uint8_t)(value>>24);p[1]=(uint8_t)(value>>16);p[2]=(uint8_t)(value>>8);p[3]=(uint8_t)value;}
static uint32_t get32(const uint8_t *p){return(uint32_t)p[0]<<24|(uint32_t)p[1]<<16|(uint32_t)p[2]<<8|p[3];}
static scr_status season_valid(const uint8_t *p) {
    unsigned i,mask=0;
    for(i=12;i<24u;++i){if(p[i]>=12u)return SCR_BAD_ARGUMENT;mask|=1u<<p[i];}
    if(mask!=0xfffu||p[24]>=4u||p[25]>10u||(p[26]!=0u&&p[26]!=11u))return SCR_BAD_ARGUMENT;
    return SCR_OK;
}
static scr_status payload_valid(const uint8_t *p) {
    unsigned i,mask=0;size_t season=27,flags=27u+112u+72u+192u;
    if(season_valid(p)!=SCR_OK)return SCR_BAD_ARGUMENT;
    for(i=0;i<12u;++i){
        unsigned driver=p[season+(0xe30eu-0xe2d2u)+i];
        if(driver>=12u)return SCR_BAD_ARGUMENT;
        mask|=1u<<driver;
    }
    if(mask!=0xfffu)return SCR_BAD_ARGUMENT;
    for(i=0;i<3u;++i)if(p[season+(0xe327u-0xe2d2u)+i]>=12u)return SCR_BAD_ARGUMENT;
    if(p[season+(0xe333u-0xe2d2u)]>=8u||p[season+(0xe335u-0xe2d2u)]>=6u)return SCR_BAD_ARGUMENT;
    if(p[flags]!=0u||p[flags+3u]!=11u||p[flags+2u]!=6u)return SCR_BAD_ARGUMENT;
    if(p[flags+1u]>11u||p[flags+5u]>6u||p[flags+6u]>3u||p[flags+7u]>1u)return SCR_BAD_ARGUMENT;
    return SCR_OK;
}
scr_status scr_save_encode(const uint8_t *g,size_t size,const scr_records *records,
    int active,const uint8_t checkpoint[27],int checkpoint_valid,uint8_t *output,size_t capacity) {
    size_t i,pos=16;scr_status status;
    if(!g||!records||!output||!checkpoint)return SCR_BAD_ARGUMENT;
    if(size<SCR_DATA_SIZE||capacity<SCR_SAVE_BYTES)return SCR_BAD_SIZE;
    if(g[0x4953c])return SCR_BAD_ARGUMENT;
    memset(output,0,SCR_SAVE_BYTES);memcpy(output,"SCRPPC64",8);
    output[8]=1;output[9]=(uint8_t)(active?1u:0u);put32(output+12,SCR_SAVE_BYTES);
    for(i=0;i<sizeof(ranges)/sizeof(ranges[0]);++i){memcpy(output+pos,g+ranges[i].offset,ranges[i].length);pos+=ranges[i].length;}
    memcpy(output+pos,records,sizeof(*records));pos+=sizeof(*records);
    if(checkpoint_valid){
        status=season_valid(checkpoint);if(status!=SCR_OK)return status;
        memcpy(output+pos,checkpoint,27);
    }
    pos+=27u;output[pos++]=(uint8_t)(checkpoint_valid?1u:0u);
    if(pos!=SCR_SAVE_BYTES-4u)return SCR_BAD_SIZE;
    status=payload_valid(output+16);if(status!=SCR_OK)return status;
    put32(output+pos,crc32(output,pos));return SCR_OK;
}
scr_status scr_save_decode(uint8_t *g,size_t size,scr_records *records,
    int *active,uint8_t checkpoint[27],int *checkpoint_valid,const uint8_t *input,size_t length) {
    size_t i,pos=16;scr_status status;
    if(!g||!records||!active||!input||!checkpoint||!checkpoint_valid)return SCR_BAD_ARGUMENT;
    if(size<SCR_DATA_SIZE||length!=SCR_SAVE_BYTES)return SCR_BAD_SIZE;
    if(g[0x4953c])return SCR_BAD_ARGUMENT;
    if(memcmp(input,"SCRPPC64",8)||input[8]!=1u||input[9]>1u||input[10]||input[11]||get32(input+12)!=SCR_SAVE_BYTES)return SCR_BAD_VERSION;
    if(crc32(input,length-4u)!=get32(input+length-4u))return SCR_BAD_VERSION;
    status=payload_valid(input+16);if(status!=SCR_OK)return status;
    if(input[length-5u]>1u)return SCR_BAD_ARGUMENT;
    if(input[length-5u]&&season_valid(input+length-32u)!=SCR_OK)return SCR_BAD_ARGUMENT;
    /* No writes precede validation, including caller's active/record outputs. */
    for(i=0;i<sizeof(ranges)/sizeof(ranges[0]);++i){memcpy(g+ranges[i].offset,input+pos,ranges[i].length);pos+=ranges[i].length;}
    memcpy(records,input+pos,sizeof(*records));pos+=sizeof(*records);
    memcpy(checkpoint,input+pos,27);*checkpoint_valid=input[pos+27u]!=0;
    *active=input[9]!=0;return SCR_OK;
}
