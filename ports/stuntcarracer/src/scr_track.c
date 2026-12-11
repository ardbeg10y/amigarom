/* Original StuntCarRacer.s tag1.1 track expansion/configuration translations.
 * Native pointers live only in the context; original table words and wrapping
 * byte scratch writes remain in their big-endian game-state layout.
 */
#include "scr_track.h"
#include "scr_physics.h"

enum {
    T3=0xd41a,T4=0xd41b,REPEAT=0xd448,STEERING=0xd44d,LIMIT2=0xd459,
    MAX2=0xd45a,MODE=0xd46a,FORMAT=0xd479,ORIENT1=0xd47b,CURRENT=0xd485,
    TYPE=0xd486,COORD=0xd48b,RENDER_MODE=0xd490,LIMIT=0xd497,MAX=0xd498,
    BASE_STEERING=0xd4d4,ORIENT2=0xd4d9,ALT_FLAG=0xd4dc,
    TEMP1=0xd4f6,LATERAL=0xd4f7,TEMP2=0xd4f8,WHEEL_OFFSET=0xd4f9,
    BEZIER1=0xd50e,BEZIER2=0xd510,PROGRESS=0xd52a,REVERSE=0xd532,
    INVERSION=0xd544,SLOPE=0xd54a,PREVIOUS=0xd555,
    PRIMARY=0xd58c,ALTERNATE=0xd590,DATABASE=0xd5bc,RAW_TRACK=0xd5c0,
    GEOM_INDICES=0xddc0,ALT_INDICES=0xde24,COORDS=0xde88,PROPS=0xdeec,
    HEIGHT1=0xdf50,HEIGHT2=0xe018,WORLD=0xe0e0,OBSTACLE_INDEX=0xe1a8,
    OBSTACLE_TYPE=0xe1c8,FEATURES=0xe1e8,VISIBILITY=0xe252,CONTEXT=0xe2d0,
    HEADER=0xe319,COUNT=0xe31a,LAP_APPROACH=0xe31c,START_WORLD=0xe31e,
    META=0xe32a,OBSTACLES=0xe32e,FEATURE_COUNT=0xe32f,LAP_LINE=0xe332,
    TRACK_ID=0xe333,RACE_NUMBER=0xe335,GEOM_OFFSETS=0x108a2,
    GEOM_PARAMETERS=0x109c2,DIFFICULTY=0x1172c,SPECIAL=0x4cbc4,
    ADDITIONAL_PLAYERS=0x50476,AI_LOOK=0x555e0,AI_CORNER=0x555e1,DAMAGE_LIMIT=0x555e2
};

static int valid(scr_track_context *t) {
    if (!t) return 0;
    if (!t->data) { t->fault=SCR_BAD_ARGUMENT; return 0; }
    t->fault=SCR_OK;
    if(t->size<SCR_DATA_SIZE || t->geometry_base>t->size ||
       t->size-t->geometry_base<65536u || t->track_offsets_offset>t->size ||
       t->size-t->track_offsets_offset<16u) {
        t->fault=SCR_BAD_SIZE;return 0;
    }
    return 1;
}
static uint8_t r8(scr_track_context *t,size_t p) {
    if(p>=t->size){t->fault=SCR_BAD_TRACK;return 0;}
    return t->data[p];
}
static uint16_t r16(scr_track_context *t,size_t p) {
    return (uint16_t)(((unsigned)r8(t,p)<<8)|r8(t,p+1u));
}
static void w16(scr_track_context *t,size_t p,uint16_t v) {
    if(p>=t->size || t->size-p<2u){t->fault=SCR_BAD_TRACK;return;}
    t->data[p]=(uint8_t)(v>>8);t->data[p+1u]=(uint8_t)v;
}
static uint16_t add(uint16_t a,uint16_t b){return (uint16_t)((unsigned)a+b);}
static uint16_t sub(uint16_t a,uint16_t b){return (uint16_t)((unsigned)a-b);}
static uint16_t swap(uint16_t a){return (uint16_t)(((unsigned)a<<8)|(a>>8));}
static uint16_t asr5(uint16_t a){return (uint16_t)((a>>5)|((a&0x8000u)?0xf800u:0));}
static size_t curve(scr_track_context *t,uint16_t encoded) {
    return (size_t)t->geometry_base+sub(swap(encoded),0xb100);
}
static scr_status invalid_status(scr_track_context *t){return t?t->fault:SCR_BAD_ARGUMENT;}

scr_status scr_track_init(scr_track_context *t,uint8_t *data,size_t size) {
    if(!t || !data)return SCR_BAD_ARGUMENT;
    t->data=data;t->size=size;t->geometry_base=0x10882;t->track_offsets_offset=0x109a2;t->fault=SCR_OK;
    return valid(t)?SCR_OK:t->fault;
}

static void load_segment(scr_track_context *t,uint8_t segment) {
    uint8_t *g=t->data,index,value;
    size_t definition;
    g[FORMAT]=g[GEOM_INDICES+segment];
    index=(uint8_t)(g[FORMAT]*2u);
    w16(t,PRIMARY,r16(t,(size_t)GEOM_OFFSETS+index));
    value=g[ALT_INDICES+segment];index=(uint8_t)(value*2u);
    g[ALT_FLAG]=(value&0x80u)?2u:0;
    w16(t,ALTERNATE,r16(t,(size_t)GEOM_OFFSETS+index));
    w16(t,BEZIER1,r16(t,HEIGHT1+(size_t)segment*2u));
    w16(t,BEZIER2,r16(t,HEIGHT2+(size_t)segment*2u));
    value=g[PROPS+segment];g[SLOPE]=value&0xc0u;
    g[REVERSE]=(uint8_t)((value&0x10u)<<3);g[TYPE]=value&15u;
    w16(t,DATABASE,r16(t,(size_t)t->geometry_base+g[TYPE]*2u));
    definition=curve(t,r16(t,DATABASE));
    g[STEERING]=r8(t,definition+1u);
    index=r8(t,definition);value=r8(t,definition+index);index=(uint8_t)(index+1u);
    g[LIMIT]=value;g[LIMIT2]=(uint8_t)(value*2u);
    g[MAX]=(uint8_t)(value-2u);g[MAX2]=(uint8_t)(g[MAX]*2u);
    g[MODE]=(uint8_t)((value>>1)-1u);
    value=r8(t,definition+index);index=(uint8_t)(index+1u);
    g[INVERSION]=(value&2u)?0x80u:0;
    g[ORIENT1]=r8(t,definition+index);index=(uint8_t)(index+1u);
    g[ORIENT2]=r8(t,definition+index);index=(uint8_t)(index+3u);
    g[BASE_STEERING]=r8(t,definition+index);
}

scr_status scr_track_load_segment(scr_track_context *t,uint8_t segment) {
    if(!valid(t))return invalid_status(t);
    if(!t->data[COUNT] || t->data[COUNT]>SCR_MAX_SEGMENTS || segment>=t->data[COUNT])return SCR_BAD_TRACK;
    load_segment(t,segment);return t->fault;
}

static uint8_t interpolation(scr_track_context *t,uint8_t index,int alternate) {
    uint8_t *g=t->data,value;
    size_t base;
    if(alternate)w16(t,PRIMARY,r16(t,ALTERNATE));
    base=curve(t,r16(t,PRIMARY));
    if(g[FORMAT]&0x80u){
        index=(uint8_t)(index*2u);value=r8(t,base+(uint8_t)(index+1u));g[T4]=value;
        return r8(t,base+index)&0x7fu;
    }
    value=r8(t,base+index);g[T4]=(uint8_t)((value*2u)&0xe0u);
    return value&15u;
}
scr_status scr_track_read_interpolation(scr_track_context *t,uint8_t index,int alternate,uint8_t *value) {
    if(!value)return SCR_BAD_ARGUMENT;
    if(!valid(t))return invalid_status(t);
    *value=interpolation(t,index,alternate);return t->fault;
}

scr_status scr_track_get_point(scr_track_context *t,uint8_t index,uint16_t *height) {
    size_t base;
    uint16_t value;
    uint8_t packed;
    int alternate=(index&1u)!=0;
    if(!height)return SCR_BAD_ARGUMENT;
    if(!valid(t))return invalid_status(t);
    base=curve(t,r16(t,alternate?ALTERNATE:PRIMARY));
    if(t->data[FORMAT]&0x80u){
        index&=0xfeu;
        value=(uint16_t)(((unsigned)(r8(t,base+index)&0x7fu)<<8)|r8(t,base+(uint8_t)(index+1u)));
    }else{
        packed=r8(t,base+(index>>1));
        value=(uint16_t)(((unsigned)(packed&15u)<<8)|((packed*2u)&0xe0u));
    }
    value=add(value,r16(t,alternate?BEZIER2:BEZIER1));
    *height=asr5(value);return t->fault;
}

scr_status scr_track_advance(scr_track_context *t,int previous,uint8_t *segment) {
    uint8_t count,current;
    if(!segment)return SCR_BAD_ARGUMENT;
    if(!valid(t))return invalid_status(t);
    count=t->data[COUNT];current=t->data[CURRENT];
    if(!count || count>SCR_MAX_SEGMENTS || current>=count)return SCR_BAD_TRACK;
    current=previous?(current? (uint8_t)(current-1u):(uint8_t)(count-1u)):
        ((unsigned)current+1u<count?(uint8_t)(current+1u):0);
    t->data[CURRENT]=current;*segment=current;return SCR_OK;
}

scr_status scr_track_get_segment(scr_track_context *t,uint8_t segment,scr_track_segment *result) {
    uint8_t type;
    if(!result)return SCR_BAD_ARGUMENT;
    if(!valid(t))return invalid_status(t);
    if(!t->data[COUNT] || t->data[COUNT]>SCR_MAX_SEGMENTS || segment>=t->data[COUNT])return SCR_BAD_TRACK;
    result->properties=t->data[PROPS+segment];result->grid_coordinate=t->data[COORDS+segment];
    result->geometry_index=t->data[GEOM_INDICES+segment];result->alternate_geometry_index=t->data[ALT_INDICES+segment];
    result->world_position=r16(t,WORLD+(size_t)segment*2u);
    result->height_primary=r16(t,HEIGHT1+(size_t)segment*2u);result->height_alternate=r16(t,HEIGHT2+(size_t)segment*2u);
    type=result->properties&15u;
    result->geometry_definition=(uint32_t)curve(t,r16(t,(size_t)t->geometry_base+type*2u));
    result->primary_curve=(uint32_t)curve(t,r16(t,(size_t)GEOM_OFFSETS+(uint8_t)(result->geometry_index*2u)));
    result->alternate_curve=(uint32_t)curve(t,r16(t,(size_t)GEOM_OFFSETS+(uint8_t)(result->alternate_geometry_index*2u)));
    result->point_limit=r8(t,(size_t)result->geometry_definition+r8(t,result->geometry_definition));
    result->steering_flags=r8(t,(size_t)result->geometry_definition+1u);
    return t->fault;
}

scr_status scr_track_build_grid(scr_track_context *t) {
    unsigned i;
    if(!valid(t))return invalid_status(t);
    if(!t->data[COUNT] || t->data[COUNT]>SCR_MAX_SEGMENTS)return SCR_BAD_TRACK;
    for(i=0;i<256u;++i)t->data[0xdb80u+i]=0xff;
    for(i=0;i<t->data[COUNT];++i)t->data[0xdb80u+t->data[COORDS+i]]=(uint8_t)i;
    return SCR_OK;
}

scr_status scr_track_lookup_grid(scr_track_context *t,uint8_t *coordinate,uint8_t *segment,int *outside) {
    uint8_t value;
    if(!coordinate || !segment || !outside)return SCR_BAD_ARGUMENT;
    if(!valid(t))return invalid_status(t);
    value=(uint8_t)(t->data[0xd406]+t->data[0xd4d6]);
    *outside=1;*segment=value;
    if(value>=16u)return SCR_OK;
    t->data[T4]=(uint8_t)(value<<4);
    value=(uint8_t)(t->data[0xd404]+t->data[0xd4d5]);*segment=value;
    if(value>=16u)return SCR_OK;
    value=(uint8_t)((value&15u)|t->data[T4]);
    *coordinate=value;*segment=t->data[0xdb80u+value];*outside=0;
    return SCR_OK;
}

scr_status scr_track_adjust_grid(scr_track_context *t,uint8_t coordinate,uint8_t x,uint8_t z,
                                  uint8_t *out_coordinate,uint8_t *segment) {
    int edge=0,carry=(unsigned)x+z>255u;
    if(!out_coordinate || !segment)return SCR_BAD_ARGUMENT;
    if(!valid(t))return invalid_status(t);
    t->data[T4]=x;t->data[T3]=z;
    if(z<x){
        if(carry){if((coordinate&15u)==15u)edge=1;else ++coordinate;}
        else {if(!(coordinate&0xf0u))edge=1;else coordinate=(uint8_t)(coordinate-16u);}
    }else{
        if(carry){if((coordinate&0xf0u)==0xf0u)edge=1;else coordinate=(uint8_t)(coordinate+16u);}
        else {if(!(coordinate&15u))edge=1;else --coordinate;}
    }
    *out_coordinate=coordinate;*segment=edge?0xffu:t->data[0xdb80u+coordinate];return SCR_OK;
}

scr_status scr_track_position(scr_track_context *t) {
    uint8_t *g,direction,depth;
    uint16_t value,limit,progress;
    int32_t signed_value,signed_limit;
    if(!valid(t))return invalid_status(t);
    g=t->data;value=r16(t,0xd410);limit=(uint16_t)((unsigned)g[MODE]<<8);
    if(g[REVERSE]&0x80u)value=sub(limit,value);
    w16(t,0xd40a,value);value=add(value,0x40);w16(t,0xd40e,value);
    signed_value=value<0x8000u?(int32_t)value:(int32_t)value-65536;
    signed_limit=limit<0x8000u?(int32_t)limit:(int32_t)limit-65536;
    if(signed_value>=signed_limit){g[0xd40e]=0x80;value=0;}
    g[0xd460]=(uint8_t)(((value>>8)+1u)*4u);
    progress=r16(t,0xd410);
    direction=(g[REVERSE]&0x80u)?(uint8_t)(sub(limit,progress)>>8):g[0xd410];
    depth=(uint8_t)(0x20u-direction);
    if(g[0xd40e]&0x80u)depth=(uint8_t)(depth+g[MODE]);
    g[0xd458]=depth;w16(t,0xd526,depth);return SCR_OK;
}

static void difficulty(scr_track_context *t) {
    uint8_t *g=t->data,index,value;
    uint16_t random_value=0;
    unsigned i;
    scr_physics physics;
    if(g[ADDITIONAL_PLAYERS] && g[RACE_NUMBER])return;
    if(scr_physics_init(&physics,g,t->size,0)!=SCR_OK){t->fault=SCR_BAD_SIZE;return;}
    for(i=0;i<256u;++i)(void)scr_physics_random(&physics,&random_value);
    index=g[TRACK_ID];value=g[META];
    if(g[CONTEXT]){index=(uint8_t)(index+0x20u);value=g[META+1];}
    g[DAMAGE_LIMIT]=value;
    (void)scr_physics_random(&physics,&random_value);
    value=(uint8_t)random_value&r8(t,(size_t)DIFFICULTY+index);
    g[AI_LOOK]=(uint8_t)(value+r8(t,(size_t)DIFFICULTY+index+8u));
    (void)scr_physics_random(&physics,&random_value);
    value=(uint8_t)random_value&r8(t,(size_t)DIFFICULTY+index+16u);
    g[AI_CORNER]=(uint8_t)(value+r8(t,(size_t)DIFFICULTY+index+24u));
}

scr_status scr_track_expand(scr_track_context *t,unsigned track_index) {
    uint8_t *g,segment=0,value,coordinate=0,properties=0;
    uint16_t cursor=0,word;
    size_t stream;
    unsigned i,guard=0;
    if(!valid(t))return invalid_status(t);
    if(track_index>=SCR_TRACK_COUNT)return SCR_BAD_TRACK;
    g=t->data;
    w16(t,RAW_TRACK,r16(t,(size_t)t->track_offsets_offset+track_index*2u));
    stream=curve(t,r16(t,RAW_TRACK));
    for(i=1;i<=4u;++i)g[HEADER+i]=r8(t,stream+cursor++);
    if(!g[COUNT] || g[COUNT]>SCR_MAX_SEGMENTS)return SCR_BAD_TRACK;
    value=r8(t,stream+cursor++);g[LATERAL]=value;g[WHEEL_OFFSET]=value;
    value=r8(t,stream+cursor++);g[TEMP1]=value;g[TEMP2]=value;
    g[ALT_FLAG]=0;g[PROGRESS+1]=0;g[PROGRESS]=0;g[REPEAT]=0;
    while(segment<g[COUNT]){
        if(++guard>4096u || t->fault!=SCR_OK)return SCR_BAD_TRACK;
        if(g[REPEAT]){
            --g[REPEAT];properties=g[PREVIOUS];g[T3]=properties;g[PROPS+segment]=properties;
            if(properties&0x10u)g[T3]^=0xc0u;
            coordinate=g[COORD];
            if(g[T3]&0x80u)coordinate=(uint8_t)(coordinate-((g[T3]&0x40u)?1u:16u));
            else coordinate=(uint8_t)(coordinate+((g[T3]&0x40u)?1u:16u));
        }else{
            value=r8(t,stream+cursor++);g[T3]=value;g[PROPS+segment]=value;
            if((value&15u)==15u){g[REPEAT]=value>>4;continue;}
            g[PREVIOUS]=value;coordinate=r8(t,stream+cursor++);
        }
        g[COORDS+segment]=coordinate;g[COORD]=coordinate;
        /* LSR.B #2 then ROXR.B #1 inserts original bit1 at bit7. */
        g[T4]=(uint8_t)((g[ALT_FLAG]>>3)|((g[ALT_FLAG]&2u)<<6));
        value=g[T3]&15u;
        if(value>=12u){
            g[PROPS+segment]&=0xf0u;
            g[GEOM_INDICES+segment]=r8(t,(size_t)SPECIAL+value-12u);
            value=r8(t,(size_t)SPECIAL+value-10u);
        }else{
            value=r8(t,stream+cursor++);g[GEOM_INDICES+segment]=value;
            if(!(g[T3]&0x20u))value=r8(t,stream+cursor++);
        }
        g[ALT_INDICES+segment]=(uint8_t)((value&0x7fu)|g[T4]);
        w16(t,WORLD+(size_t)segment*2u,(uint16_t)(r16(t,PROGRESS)<<5));
        load_segment(t,segment);
        g[ALT_FLAG]=(uint8_t)(((unsigned)g[ALT_FLAG]+g[MAX])&2u);
        w16(t,PROGRESS,add(r16(t,PROGRESS),g[MODE]));
        value=interpolation(t,0,0);g[T3]=value;
        word=sub(r16(t,TEMP1),r16(t,T3));w16(t,HEIGHT1+(size_t)segment*2u,word);
        value=interpolation(t,g[MODE],0);g[T3]=value;
        w16(t,TEMP1,add(word,r16(t,T3)));
        value=interpolation(t,0,1);g[T3]=value;
        word=sub(r16(t,TEMP2),r16(t,T3));w16(t,HEIGHT2+(size_t)segment*2u,word);
        value=interpolation(t,g[MODE],1);g[T3]=value;
        w16(t,TEMP2,add(word,r16(t,T3)));
        ++segment;
    }
    value=(uint8_t)(g[LAP_APPROACH]+1u);
    g[LAP_LINE]=(value<0x80u && value<g[COUNT])?value:0;
    w16(t,START_WORLD,(uint16_t)(r16(t,PROGRESS)<<5));
    for(i=0;i<6u;++i)g[META+i]=r8(t,stream+cursor++);
    if(g[OBSTACLES]>32u || g[FEATURE_COUNT]>32u)return SCR_BAD_TRACK;
    for(i=0;i<g[OBSTACLES];++i){g[OBSTACLE_INDEX+i]=r8(t,stream+cursor++);g[OBSTACLE_TYPE+i]=r8(t,stream+cursor++);}
    for(i=0;i<g[FEATURE_COUNT];++i)g[FEATURES+i]=r8(t,stream+cursor++);
    difficulty(t);g[REPEAT]=0;g[T4]=0x7c;g[RENDER_MODE]=2;
    /* Initial jump to lbC04CBB0 decrements 2->1; exactly one reverse pass. */
    --g[RENDER_MODE];
    for(i=g[COUNT];i>0;--i){
        unsigned j=i-1u,k=g[OBSTACLES];int found=0;
        while(k){--k;if(g[OBSTACLE_INDEX+k]==j){found=1;break;}}
        if(found){
            value=g[OBSTACLE_TYPE+k];g[VISIBILITY+j]=value;
            if(value&0x80u)g[REPEAT]=3;
            g[T4]=value&0x7fu;
        }else{
            value=r8(t,GEOM_PARAMETERS+(g[PROPS+j]&15u));
            if(value&0x80u){g[T4]=(uint8_t)(g[AI_CORNER]-10u);value=g[AI_CORNER];}
            else {value=(uint8_t)(g[T4]+10u);if(!(value&0x80u))g[T4]=value;value=g[T4];}
            if(g[REPEAT]){--g[REPEAT];value|=0x80u;}
            g[VISIBILITY+j]=value;
        }
    }
    --g[RENDER_MODE];return t->fault;
}
