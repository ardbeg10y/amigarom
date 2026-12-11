/* Original local opponent controller, StuntCarRacer.s tag1.1. See OPPONENT.md.
 * All word/byte arithmetic wraps explicitly; original pointers are offsets.
 */
#include "scr_opponent.h"
#include "scr_contact.h"

enum {
    O_accumulatedForceFrontLeft=0xd44f,
    O_additionalInterpolationPoints1=0xd50a,
    O_additionalInterpolationPoints2=0xd50c,
    O_adjustedDistanceValue=0xd54c,
    O_aiActionTimer=0xd4c0,
    O_aiBaseSpeedHigh=0xd3fc,
    O_aiBaseSpeedLow=0xd3fd,
    O_aiCurrentSpeed=0xd4ee,
    O_aiEnabled=0xd444,
    O_aiLookAheadDistance=0x555e0,
    O_aiMovementOverride=0xd4bd,
    O_aiMovementPatterns=0x4d734,
    O_aiPatternControlFlags=0xd49d,
    O_aiPatternOffset=0xd4c2,
    O_aiTargetSpeed=0xd4f0,
    O_aiTargetSpeedHigh=0xd4f1,
    O_baseCoordinateX=0xd422,
    O_baseCoordinateY=0xd426,
    O_boundaryCollisionDirectionFlag=0xd445,
    O_boundsMaxX=0xd688,
    O_boundsMinX=0xd686,
    O_boundsMinY=0xd68a,
    O_cameraGridOffsetXHigh=0xd42e,
    O_cameraGridOffsetZHigh=0xd432,
    O_cameraRotationFlags=0xd530,
    O_carHeightPosition=0xd5d0,
    O_carLocalVelocityZ=0xd630,
    O_collisionActiveFlag=0xd446,
    O_collisionDistanceTemp=0xd44a,
    O_crashRecoveryTimer=0xd474,
    O_currentSegmentIndex=0xd485,
    O_curveSmoothingFlag=0xd4ba,
    O_damageAccumulationActive=0xd454,
    O_distanceCharacteristic=0xd443,
    O_distanceLookupTable=0x1084a,
    O_draftingTimer=0xd4c7,
    O_forwardOpponentCollisionForce=0xd658,
    O_frameThrottleFlag=0xd4cd,
    O_geometryParameterTable=0x109c2,
    O_inputCoordX1=0xd864,
    O_inputCoordX2=0xd868,
    O_inputCoordY1=0xd866,
    O_inputCoordY2=0xd86a,
    O_lateralOpponentCollisionForce=0xd654,
    O_lateralRoadPosition=0xd55c,
    O_lateralTrackPosition=0xd54d,
    O_lbB00D4A6=0xd4a6,
    O_lbB00D4EF=0xd4ef,
    O_lbB00D524=0xd524,
    O_minBoundaryDistance=0x557de,
    O_networkGameMode=0x4953c,
    O_numTrackSegments=0xe31a,
    O_opponentAheadFlag=0xd4b8,
    O_opponentBehaviorTraits=0x1068a,
    O_opponentCollisionActive=0xd4eb,
    O_opponentCollisionTimer=0xd4c3,
    O_opponentDistance=0xd538,
    O_opponentDistanceLow=0xd539,
    O_opponentDistanceOffset=0xd4ec,
    O_opponentFrontWheelAccel=0xd65e,
    O_opponentFrontWheelHeightPrev=0xd66e,
    O_opponentID=0xe329,
    O_opponentLateralPosition=0xd4ed,
    O_opponentRearLeftWheelPosition=0xd668,
    O_opponentRearRightWheelPosition=0xd66a,
    O_opponentRearRightWheelVelocity=0xd67a,
    O_opponentRelativePosition=0x49569,
    O_opponentSegmentIndex=0xd41d,
    O_opponentSegmentOffset1=0xd4be,
    O_opponentSegmentOffset2=0xd4bf,
    O_opponentSegmentQueueOffset=0xd512,
    O_opponentSpeedFractional=0xd43c,
    O_opponentSubSegmentProgress=0xd40c,
    O_opponentSuspensionDampingTable=0x55bea,
    O_opponentTargetLateralPosition=0xd4a7,
    O_opponentWheelForceRR=0xd682,
    O_opponentWheelForceTotal=0xd67e,
    O_opponentWheelPositions=0xd666,
    O_opponentWheelVelocities=0xd676,
    O_perpendicularOffsetY=0xd42a,
    O_playerDistanceDifference=0xd53e,
    O_playerLateralPosition=0xd4a1,
    O_playerOpponentLateralDistance=0xd4f7,
    O_playerSegmentIndex=0xd41c,
    O_raceStartComplete=0xd4c4,
    O_reverseDirectionFlag=0xd532,
    O_segmentBlendParam=0xd541,
    O_segmentHalfFlags=0xd4e6,
    O_segmentOrientationAlternate=0xd4d9,
    O_segmentSlopeFlags=0xd54a,
    O_segmentSteeringFlags=0xd44d,
    O_segmentVisibilityData=0xe252,
    O_segmentWorldPositions=0xe0e0,
    O_selectedTrackInDivision=0xe322,
    O_speedMinor=0xd55d,
    O_splineControlPoint1=0xd502,
    O_splineControlPoint2=0xd504,
    O_splineControlPoint3=0xd506,
    O_splineControlPoint4=0xd508,
    O_startWorldPosition=0xe31e,
    O_tempAttenuatedValue=0xd42c,
    O_tempByte1=0xd418,
    O_tempByte2=0xd419,
    O_tempByte3=0xd41a,
    O_tempByte4=0xd41b,
    O_tempWord1=0xd4f6,
    O_tempWord2=0xd4f8,
    O_trackCoordinatesX=0xd68e,
    O_trackDirection=0xd440,
    O_trackDistance=0xd412,
    O_trackDistanceHigh=0xd413,
    O_trackHeightDifference=0xd4f2,
    O_trackModeParameter=0xd46a,
    O_trackProgressionByte=0xd40a,
    O_trackSegmentCoordinates=0xde88,
    O_trackSegmentLimit=0xd497,
    O_trackSegmentPropertiesTable=0xdeec,
    O_trackViewOffsetX=0xd404,
    O_trackViewOffsetY=0xd406,
    O_transformedGridX=0x577C0,
    O_transformedGridY=0x577C2,
    O_verticalOpponentCollisionForce=0xd656,
    O_wheelDataOffset=0xd4f9,
    O_wheelMovementActive=0xd47e
};

static uint16_t r16(const uint8_t *g,size_t p){return(uint16_t)(((unsigned)g[p]<<8)|g[p+1u]);}
static void w16(uint8_t *g,size_t p,uint16_t n){g[p]=(uint8_t)(n>>8);g[p+1u]=(uint8_t)n;}
static int s8(uint8_t n){return n<128u?(int)n:(int)n-256;}
static int32_t s16(uint16_t n){return n<32768u?(int32_t)n:(int32_t)n-65536;}
static uint16_t add(uint16_t a,uint16_t b){return(uint16_t)((unsigned)a+b);}
static uint16_t sub(uint16_t a,uint16_t b){return(uint16_t)((unsigned)a-b);}
static uint16_t neg(uint16_t a){return sub(0,a);}
static uint16_t asr(uint16_t a,unsigned n){return(uint16_t)(((a&0x8000u)?UINT32_C(0xffff0000)|a:a)>>n);}
static uint32_t asr32(uint32_t a,unsigned n){return(a>>n)|((a&UINT32_C(0x80000000))?UINT32_MAX<<(32u-n):0u);}
static uint16_t scale(uint16_t a,unsigned n){return(uint16_t)asr32((uint32_t)(s16(a)*(int32_t)n),8);}
#define B(name) g[O_##name]
#define R(name) r16(g,O_##name)
#define W(name,value) w16(g,O_##name,(value))
#define TRY(call) do{scr_status result_=(call);if(result_!=SCR_OK)return result_;}while(0)

static scr_status ai(scr_physics *p){
    uint8_t *g=p->data,a,b,index;uint16_t random;
    if(!B(aiEnabled))return SCR_OK;
    B(opponentSegmentOffset1)=0;B(opponentSegmentOffset2)=0;B(aiMovementOverride)=0;
    a=B(aiActionTimer);
    if(a){
        if(!(B(frameThrottleFlag)&0x80u))--B(aiActionTimer);
        index=(uint8_t)((a+B(aiPatternOffset))&15u);a=g[O_aiMovementPatterns+index];b=0;
        if(a&0x80u){a=(uint8_t)(0u-a);b=1;}
        g[O_opponentSegmentOffset1+b]=a;index=(uint8_t)((index+5u)&15u);
        B(aiMovementOverride)=g[O_aiMovementPatterns+index];
    }else if(!(g[O_segmentVisibilityData+B(opponentSegmentIndex)]&0x80u) &&
             !(B(opponentAheadFlag)&0x80u) && !(B(segmentSteeringFlags)&0x80u) &&
             (B(aiPatternControlFlags)&0x80u)){
        B(aiPatternOffset)=(B(aiPatternControlFlags)&0x40u)?16u:8u;
        TRY(scr_physics_random(p,&random));B(tempByte4)=(uint8_t)(random&31u);
        if(s8(B(opponentID))>=s8(B(tempByte4)))B(aiActionTimer)=16;
    }
    B(aiPatternControlFlags)=(uint8_t)((B(reverseDirectionFlag)>>1)^B(segmentSteeringFlags));
    return SCR_OK;
}
static void target(uint8_t *g){
    uint8_t high=B(aiBaseSpeedHigh),low=B(aiBaseSpeedLow);
    if(B(aiActionTimer))high=(uint8_t)(high-0x19u);
    if(!B(aiEnabled)){high=0;low=0;}
    B(aiTargetSpeedHigh)=high;B(aiTargetSpeed)=low;
}
static void avoidance(uint8_t *g){
    uint8_t a,value;
    if(!B(aiEnabled))return;
    value=g[O_segmentVisibilityData+B(opponentSegmentIndex)];
    if(!(value&0x80u) && value>=B(aiLookAheadDistance))value=B(aiLookAheadDistance);
    B(collisionDistanceTemp)=value&0x7fu;
    a=(uint8_t)(B(aiCurrentSpeed)-B(collisionDistanceTemp));
    if(B(aiCurrentSpeed)>=B(collisionDistanceTemp)){
        if(!a){B(boundaryCollisionDirectionFlag)=0x80;return;}
        B(boundaryCollisionDirectionFlag)=0x80;W(aiTargetSpeed,neg(R(aiTargetSpeed)));
        if(a<14u)return;
    }
    if(!(g[O_segmentVisibilityData+B(opponentSegmentIndex)]&0x80u) &&
       (a&0x80u) && B(boundaryCollisionDirectionFlag)){
        if(a>=0xfeu)return;
        B(boundaryCollisionDirectionFlag)&=0x7fu;
    }
    W(aiTargetSpeed,(uint16_t)((unsigned)R(aiTargetSpeed)<<1));
}
static void acceleration(scr_physics *p){
    uint8_t *g=p->data,a;uint16_t d0,d3,d4,d5,product;
    W(tempByte1,0);a=B(aiCurrentSpeed);
    if(!(a&0x80u)){
        a=(uint8_t)((unsigned)a*2u+(B(lbB00D4EF)>>7));
        if((B(draftingTimer)&0x80u)&&(B(opponentAheadFlag)&0x80u))a=a<20u?0:(uint8_t)(a-20u);
        B(tempByte3)=a;product=(uint16_t)((unsigned)a*B(aiCurrentSpeed));B(tempByte4)=(uint8_t)product;
        W(tempByte1,asr(product,6));
        if(B(aiEnabled) && !(R(aiTargetSpeed)&0x8000u)){
            d3=B(aiCurrentSpeed);d0=sub(R(aiTargetSpeed),d3);
            if(B(segmentSteeringFlags)&0x80u)d0=sub(sub(d0,d3),0x23);
            W(aiTargetSpeed,d0);
        }
    }
    d0=sub(R(aiTargetSpeed),R(tempByte1));
    if(B(aiEnabled)){
        d3=sub((uint16_t)(add(R(boundsMinX),R(boundsMaxX))>>1),R(boundsMinY));
        d4=(d3&0x8000u)?neg(d3):d3;
        if(d4>=0x200u)d4=0x1fe;
        d4=(uint16_t)(d4>>1);d5=add(d4,asr(d4,2));
        if(d3&0x8000u)d5=neg(d5);
        d0=add(d0,d5);
    }
    d0=add(R(aiCurrentSpeed),scale(d0,p->timestep));if(d0&0x8000u)d0=0;
    W(aiCurrentSpeed,d0);
}
static void average(uint8_t *g,unsigned a,unsigned b){
    uint16_t v=asr(add(r16(g,O_opponentWheelVelocities+a),r16(g,O_opponentWheelVelocities+b)),1);
    w16(g,O_opponentWheelVelocities+a,v);w16(g,O_opponentWheelVelocities+b,v);
}
static uint16_t suspension(uint8_t *g,unsigned a,unsigned b){
    uint16_t distance=sub(r16(g,O_opponentWheelPositions+a),r16(g,O_opponentWheelPositions+b));
    uint16_t signed_distance=distance,excess;unsigned selected=a;
    B(wheelDataOffset)=(uint8_t)a;
    if(distance&0x8000u)distance=neg(distance);
    excess=sub(R(tempWord1),distance);
    if(excess&0x8000u){
        if(signed_distance&0x8000u)selected=b;
        w16(g,O_opponentWheelPositions+selected,add(r16(g,O_opponentWheelPositions+selected),excess));
        if(b!=4u){average(g,0,b);return signed_distance;}
        average(g,0,2);average(g,4,2);average(g,0,2);
    }
    if(b==4u && !B(aiEnabled)){
        distance=sub(r16(g,O_opponentWheelVelocities+a),R(opponentRearRightWheelVelocity));
        if((distance&0x8000u)||s16(distance)<16){
            unsigned i;for(i=0;i<6u;i+=2u)w16(g,O_opponentWheelVelocities+i,
                add(r16(g,O_opponentWheelVelocities+i),r16(g,O_opponentSuspensionDampingTable+i)));
        }
    }
    return signed_distance;
}
static void footprint(uint8_t *g){
    uint16_t difference;
    W(inputCoordX1,add(R(opponentWheelPositions),0x50));
    W(inputCoordX2,add(R(opponentRearLeftWheelPosition),0x50));
    W(inputCoordY1,add(R(opponentRearRightWheelPosition),0x50));
    difference=asr(sub(R(inputCoordX2),R(inputCoordX1)),1);
    W(inputCoordY2,add(R(inputCoordY1),difference));W(inputCoordY1,sub(R(inputCoordY1),difference));
}
static scr_status wheels(scr_physics *p){
    uint8_t *g=p->data;uint16_t baseline=(B(segmentSteeringFlags)&0x80u)?0x7cu:0x28u;
    uint16_t combined=0,forces[3],sum,d4;unsigned wheel;
    W(minBoundaryDistance,0x8000);W(tempWord2,baseline);
    for(wheel=0;wheel<3u;++wheel){
        size_t i=wheel*2u;uint16_t d0=sub(r16(g,O_boundsMinX+i),r16(g,O_opponentWheelPositions+i)),d6;
        if(s16(d0)>=s16(R(minBoundaryDistance)))W(minBoundaryDistance,d0);
        d0=add(d0,baseline);if((d0&0x8000u)&&d0<0xffa0u)d0=0xffa0;
        d6=d0;d0=add(scale(sub(d0,r16(g,O_opponentFrontWheelHeightPrev+i)),0x114u*p->frame_multiplier),d6);
        if(d0&0x8000u)d0=0;
        if(s16(d0)>=0x400)d0=0x3ff;
        combined|=d0;forces[wheel]=sub(d0,baseline);
        w16(g,O_opponentFrontWheelAccel+i,forces[wheel]);w16(g,O_opponentFrontWheelHeightPrev+i,d6);
    }
    B(aiEnabled)=(uint8_t)(asr(combined,8)|combined);sum=add(add(forces[0],forces[1]),forces[2]);
    for(wheel=0;wheel<3u;++wheel){uint16_t weighted=add(add(sum,forces[wheel]),(uint16_t)((unsigned)forces[wheel]<<2));
        w16(g,O_opponentWheelForceTotal+wheel*2u,asr(weighted,3));}
    if((g[O_opponentBehaviorTraits+B(opponentID)]&4u) &&
       !((R(opponentRearRightWheelVelocity)|R(opponentWheelForceRR))&0xfffcu)){
        uint16_t random;TRY(scr_physics_random(p,&random));if(!(random&15u))W(opponentRearRightWheelVelocity,0xa0);
    }
    for(wheel=0;wheel<3u;++wheel){size_t i=wheel*2u;
        uint16_t velocity=add(r16(g,O_opponentWheelVelocities+i),scale(r16(g,O_opponentWheelForceTotal+i),p->timestep));
        w16(g,O_opponentWheelVelocities+i,velocity);w16(g,O_opponentWheelPositions+i,
            add(r16(g,O_opponentWheelPositions+i),asr(scale(velocity,p->timestep),1)));
    }
    W(tempWord1,0x128);d4=suspension(g,0,2);W(tempWord1,0x170);
    (void)suspension(g,(d4&0x8000u)?2u:0u,4);footprint(g);return SCR_OK;
}
static void collision(scr_physics *p){
    uint8_t *g=p->data;uint16_t d0,d3,d4;unsigned i;
    if(!B(raceStartComplete))return;
    if(!B(aiEnabled)||!B(wheelMovementActive)){
        d4=sub(R(carHeightPosition),R(opponentWheelPositions));d0=add(d4,0x28);
        if(d0&0x8000u)d0=neg(d0);
        if(s16(d0)>=0xc0){B(opponentCollisionTimer)=(uint8_t)(3u*p->frame_multiplier);return;}
        if(B(opponentCollisionTimer)){
            --B(opponentCollisionTimer);d3=sub(0x100,d0);if(d4&0x8000u)d3=neg(d3);
            W(verticalOpponentCollisionForce,(uint16_t)((unsigned)d3<<4));
        }
    }
    if(B(playerOpponentLateralDistance)<0x2du && B(opponentDistanceLow)<8u)
        B(lateralOpponentCollisionForce)=(B(tempWord1)&0x80u)?8u:0xf8u;
    if(!(B(opponentCollisionActive)&0x80u)){
        d3=3;d0=B(crashRecoveryTimer)?0:R(aiCurrentSpeed);d0=sub(d0,R(carLocalVelocityZ));
        if(d0&0x8000u)d3=0xfffd;
        W(forwardOpponentCollisionForce,add(asr(d0,1),d3));
    }
    B(collisionActiveFlag)=0x80;B(opponentCollisionActive)=0x80;
    if(B(frameThrottleFlag)&0x80u)return;
    d3=0x200;
    for(i=0;i<6u;i+=2u){d0=r16(g,O_lateralOpponentCollisionForce+i);if(d0&0x8000u)d0=neg(d0);d3=add(d3,d0);}
    d3=(uint16_t)(d3>>8);
    for(i=0;i<3u;++i){unsigned value=(unsigned)g[O_accumulatedForceFrontLeft+i]+(uint8_t)d3;
        g[O_accumulatedForceFrontLeft+i]=value>255u?255u:(uint8_t)value;}
    B(damageAccumulationActive)=0x80;
}
static void aggressive(uint8_t *g){
    if(B(playerOpponentLateralDistance)<0x38u)B(opponentTargetLateralPosition)=(B(tempWord1)&0x80u)?0x20u:0xe0u;
}
static void standard(uint8_t *g){
    if(B(playerOpponentLateralDistance)<0x38u){
        uint8_t player=B(playerLateralPosition);
        B(opponentTargetLateralPosition)=(B(tempWord1)&0x80u)?(player<0x60u?0xe0u:0x20u):(player>=0xa0u?0x20u:0xe0u);
    }
}
static scr_status positioning(scr_physics *p,scr_track_context *t){
    uint8_t *g=p->data,delta,sign=0,traits=g[O_opponentBehaviorTraits+B(opponentID)];int lookahead=0;
    B(draftingTimer)=0;B(opponentTargetLateralPosition)=B(opponentLateralPosition);
    delta=(uint8_t)(B(opponentLateralPosition)-B(playerLateralPosition));
    if(B(opponentLateralPosition)<B(playerLateralPosition)){delta=(uint8_t)(0u-delta);sign=0xff;}
    B(playerOpponentLateralDistance)=delta;B(tempWord1)=sign;
    if(!B(opponentDistance)){
        uint8_t distance=B(opponentDistanceLow);
        if(distance<0x40u && ((B(opponentAheadFlag)&0x80u)||delta<0x32u))--B(draftingTimer);
        if(distance<0x10u && delta<0x32u && (B(lateralRoadPosition)<1u ||
           (B(lateralRoadPosition)==1u && B(speedMinor)<0x80u))){
            collision(p);
            if(!(traits&8u)||(B(opponentAheadFlag)&0x80u)||B(opponentDistanceLow)<14u){aggressive(g);goto move;}
            goto far;
        }
        B(opponentCollisionTimer)=0;B(opponentCollisionActive)=0;
        if(distance<0x18u){
            if(!(traits&8u)||(B(opponentAheadFlag)&0x80u)||distance<14u){aggressive(g);goto move;}
            goto far;
        }
        if(B(opponentAheadFlag)&0x80u){standard(g);goto move;}
        if(distance<0x32u){
            if(traits&2u)B(opponentTargetLateralPosition)=B(playerLateralPosition);else standard(g);
            lookahead=1;goto scan;
        }
        if(distance<0xc8u && (traits&0x20u)){standard(g);lookahead=1;goto scan;}
    }
far:
    delta=(traits&8u)?0x6eu:0x40u;if(B(opponentID)&1u)delta=(uint8_t)~delta;
    B(opponentTargetLateralPosition)=delta;lookahead=1;
scan:
    if(lookahead){unsigned count;uint8_t segment=B(opponentSegmentIndex);B(tempByte2)=2;B(currentSegmentIndex)=segment;
        for(count=0;count<2u;++count){
            uint8_t type=g[O_trackSegmentPropertiesTable+segment]&15u;
            if(g[O_geometryParameterTable+type]&0x80u)B(opponentTargetLateralPosition)=0x80;
            TRY(scr_track_advance(t,0,&segment));--B(tempByte2);
        }
    }
move:
    delta=B(aiMovementOverride);
    if(!delta){
        uint8_t target_position=B(opponentTargetLateralPosition),position=B(opponentLateralPosition);
        delta=(uint8_t)(target_position-position);if(!delta)return SCR_OK;
        if(target_position<position){if(delta>=0xf0u)return SCR_OK;delta=0xff;}
        else{if(delta<0x10u)return SCR_OK;delta=1;}
    }else if(delta&0x80u){if(delta>=0xf0u)return SCR_OK;delta=0xff;}
    else{if(delta<0x10u)return SCR_OK;delta=1;}
    delta=(uint8_t)(delta+B(opponentLateralPosition));
    if(B(aiEnabled)&&delta<0xe1u&&delta>=0x20u)B(opponentLateralPosition)=delta;
    return SCR_OK;
}
static void distance(uint8_t *g){
    uint16_t d0=asr(sub(R(opponentSubSegmentProgress),R(trackProgressionByte)),3),d4,d5;
    uint8_t a=(uint8_t)(B(opponentSegmentIndex)*2u),b=(uint8_t)(B(playerSegmentIndex)*2u);
    d0=add(d0,sub(r16(g,O_segmentWorldPositions+a),r16(g,O_segmentWorldPositions+b)));
    d5=d0;W(playerDistanceDifference,d0);if(d0&0x8000u)d0=neg(d0);
    d4=sub(R(startWorldPosition),d0);if(d4>=d0){d4=d0;d5^=0x8000u;}
    W(opponentDistance,d4);B(opponentAheadFlag)=(uint8_t)((d5^0x8000u)>>8);
}
static scr_status logic(scr_physics *p,scr_track_context *t){
    uint8_t *g=p->data,a,fraction;uint16_t d0,d3;uint32_t product,wide;
    if(!B(raceStartComplete)||B(crashRecoveryTimer))return SCR_OK;
    TRY(scr_track_load_segment(t,B(opponentSegmentIndex)));TRY(wheels(p));TRY(ai(p));target(g);avoidance(g);acceleration(p);
    B(tempByte3)=B(segmentOrientationAlternate);d3=(uint16_t)(((unsigned)B(tempByte3)<<7)&0x7fffu);
    product=(uint32_t)(s16(R(aiCurrentSpeed))*s16(d3));d0=(uint16_t)((product<<1)>>16);
    d0=scale(d0,p->timestep);wide=(uint32_t)s16(d0)<<3;fraction=(uint8_t)wide;
    d0=(uint16_t)asr32(wide,8);a=B(opponentSpeedFractional);B(opponentSpeedFractional)=(uint8_t)(a+fraction);
    if((unsigned)a+fraction>255u)d0=add(d0,1);
    W(opponentSubSegmentProgress,add(R(opponentSubSegmentProgress),d0));a=B(opponentSubSegmentProgress);
    if(a>=B(trackModeParameter)){
        B(opponentSubSegmentProgress)=(uint8_t)(a-B(trackModeParameter));a=(uint8_t)(B(opponentSegmentIndex)+1u);
        if(a>=B(numTrackSegments))a=0;
        B(opponentSegmentIndex)=a;
    }
    return SCR_OK;
}

scr_status scr_opponent_run(scr_physics *p,scr_track_context *t,scr_opponent_operation op){
    uint8_t *g;
    if(!p||!t||!p->data||p->data!=t->data)return SCR_BAD_ARGUMENT;
    if(p->size<SCR_DATA_SIZE||t->size<SCR_DATA_SIZE)return SCR_BAD_SIZE;
    if(!((p->frame_multiplier==6u&&p->timestep==39u)||(p->frame_multiplier==7u&&p->timestep==34u)))return SCR_BAD_ARGUMENT;
    g=p->data;if(B(networkGameMode))return SCR_BAD_ARGUMENT;
    if(!B(numTrackSegments)||B(numTrackSegments)>SCR_MAX_SEGMENTS||B(opponentSegmentIndex)>=B(numTrackSegments)||B(opponentID)>=32u)return SCR_BAD_TRACK;
    switch(op){
    case SCR_OPPONENT_AI:return ai(p);
    case SCR_OPPONENT_TARGET_SPEED:target(g);break;
    case SCR_OPPONENT_AVOIDANCE:avoidance(g);break;
    case SCR_OPPONENT_ACCELERATION:acceleration(p);break;
    case SCR_OPPONENT_WHEELS:return wheels(p);
    case SCR_OPPONENT_COLLISION:collision(p);break;
    case SCR_OPPONENT_POSITIONING:return positioning(p,t);
    case SCR_OPPONENT_LOGIC:return logic(p,t);
    case SCR_OPPONENT_DISTANCE:if(B(playerSegmentIndex)>=B(numTrackSegments))return SCR_BAD_TRACK;distance(g);break;
    case SCR_OPPONENT_FOOTPRINT:footprint(g);break;
    default:return SCR_BAD_ARGUMENT;
    }
    return SCR_OK;
}

static scr_status behind(scr_track_context *t,uint16_t offset,uint16_t *position,uint8_t *segment){
    uint8_t *g=t->data;uint16_t difference=sub(R(opponentSubSegmentProgress),offset);
    uint8_t index=B(opponentSegmentIndex);B(currentSegmentIndex)=index;
    if(difference&0x8000u){
        TRY(scr_track_advance(t,1,&index));TRY(scr_track_load_segment(t,index));
        difference=add((uint16_t)((unsigned)B(trackModeParameter)<<8),difference);
    }
    W(lbB00D524,difference);B(lbB00D4A6)=index;
    *position=difference;*segment=index;return SCR_OK;
}
static void transform_segment(uint8_t *g,uint8_t segment){
    uint8_t coordinate=g[O_trackSegmentCoordinates+segment];
    uint8_t x=(uint8_t)((coordinate&15u)-B(trackViewOffsetX)),y=(uint8_t)((coordinate>>4)-B(trackViewOffsetY)),temp;
    switch(B(cameraRotationFlags)&0xc0u){
    case 0:break;
    case 0x40:temp=x;x=(uint8_t)(0u-y);y=temp;break;
    case 0x80:x=(uint8_t)(0u-x);y=(uint8_t)(0u-y);break;
    default:temp=x;x=y;y=(uint8_t)(0u-temp);break;
    }
    B(transformedGridX)=x;B(transformedGridY)=y;
    B(baseCoordinateX)=(uint8_t)(((unsigned)x<<3)+B(cameraGridOffsetXHigh));
    B(baseCoordinateY)=(uint8_t)(((unsigned)y<<3)+B(cameraGridOffsetZHigh));
}
static scr_status bounds(scr_track_context *t,unsigned index){
    uint8_t *g=t->data;scr_physics p={g,t->size,6,39};uint32_t value;
    TRY(scr_contact_run(&p,SCR_CONTACT_BILINEAR));
    value=((uint32_t)R(tempByte1)<<16)|r16(g,O_tempByte1+2u);
    w16(g,O_boundsMinX+index,(uint16_t)asr32(value,3));return SCR_OK;
}
scr_status scr_opponent_setup(scr_track_context *t,scr_visibility *v){
    uint8_t *g,index,segment,first_blend,second_blend;uint16_t position,height,d0,d3;unsigned i;
    if(!t||!v||!t->data||t->data!=v->data)return SCR_BAD_ARGUMENT;
    if(t->size<SCR_DATA_SIZE||v->size<SCR_DATA_SIZE)return SCR_BAD_SIZE;
    g=t->data;if(B(networkGameMode))return SCR_BAD_ARGUMENT;
    if(!B(numTrackSegments)||B(numTrackSegments)>SCR_MAX_SEGMENTS||B(opponentSegmentIndex)>=B(numTrackSegments))return SCR_BAD_TRACK;
    TRY(behind(t,0x40,&position,&segment));W(trackDistance,position);B(trackDirection)=segment;
    TRY(scr_track_load_segment(t,segment));transform_segment(g,segment);
    W(trackHeightDifference,sub(R(cameraRotationFlags),R(segmentSlopeFlags)));
    index=(uint8_t)(B(trackDistance)*2u);
    for(i=0;i<4u;++i){TRY(scr_track_get_point(t,index,&height));w16(g,O_splineControlPoint1+i*2u,height);++index;}
    if(index>=B(trackSegmentLimit)){
        TRY(scr_track_advance(t,0,&segment));TRY(scr_track_load_segment(t,segment));
        index=2;
        for(i=0;i<2u;++i){TRY(scr_track_get_point(t,index,&height));w16(g,O_additionalInterpolationPoints1+i*2u,height);++index;}
        TRY(scr_track_advance(t,1,&segment));TRY(scr_track_load_segment(t,segment));
    }else for(i=0;i<2u;++i){TRY(scr_track_get_point(t,index,&height));w16(g,O_additionalInterpolationPoints1+i*2u,height);++index;}
    TRY(scr_visibility_characteristics(v,B(trackDistance)));
    first_blend=(uint8_t)(B(trackDistanceHigh)+B(opponentSegmentOffset1));
    B(segmentHalfFlags)=((unsigned)B(trackDistanceHigh)+B(opponentSegmentOffset1)>255u)?0x80u:0;
    TRY(scr_visibility_interpolate_pair(v,0,8,first_blend));
    /* The source indexes the byte table with D1=2 here. That deliberately
     * aliases aiActionTimer, two bytes after opponentSegmentOffset1. */
    second_blend=(uint8_t)(B(trackDistanceHigh)+B(aiActionTimer));
    B(segmentHalfFlags)=(uint8_t)((first_blend>>1)|(((unsigned)B(trackDistanceHigh)+B(aiActionTimer)>255u)?0x80u:0));
    TRY(scr_visibility_interpolate_pair(v,2,12,second_blend));B(segmentHalfFlags)&=0x7fu;
    d0=sub(R(opponentWheelPositions),R(opponentRearLeftWheelPosition));if(d0&0x8000u)d0=neg(d0);
    d0=asr(d0,4);if(d0&0x8000u)return SCR_BAD_TRACK;
    B(distanceCharacteristic)=g[O_distanceLookupTable+d0];B(segmentBlendParam)=B(trackDistanceHigh);
    d0=sub(R(opponentDistanceOffset),B(distanceCharacteristic));W(adjustedDistanceValue,d0);
    TRY(bounds(t,0));TRY(scr_visibility_interpolate_pair(v,8,10,R(adjustedDistanceValue)));
    d0=add(R(opponentDistanceOffset),B(distanceCharacteristic));W(adjustedDistanceValue,d0);
    TRY(bounds(t,2));TRY(scr_visibility_interpolate_pair(v,8,14,R(adjustedDistanceValue)));
    d0=sub(R(splineControlPoint1),R(splineControlPoint3));if(d0&0x8000u)d0=neg(d0);
    if(s16(d0)>=20)B(curveSmoothingFlag)=0x80;
    d0=sub(r16(g,O_trackCoordinatesX+14u),r16(g,O_trackCoordinatesX+10u));W(tempAttenuatedValue,add(d0,asr(d0,1)));
    d0=sub(r16(g,O_trackCoordinatesX+46u),r16(g,O_trackCoordinatesX+42u));W(perpendicularOffsetY,add(d0,asr(d0,1)));
    w16(g,O_trackCoordinatesX+16u,sub(r16(g,O_trackCoordinatesX+10u),R(perpendicularOffsetY)));
    w16(g,O_trackCoordinatesX+48u,add(r16(g,O_trackCoordinatesX+42u),R(tempAttenuatedValue)));
    w16(g,O_trackCoordinatesX+20u,sub(r16(g,O_trackCoordinatesX+14u),R(perpendicularOffsetY)));
    w16(g,O_trackCoordinatesX+52u,add(r16(g,O_trackCoordinatesX+46u),R(tempAttenuatedValue)));
    d0=(uint16_t)((unsigned)B(trackDistanceHigh)+0x80u);
    if(d0>255u){W(splineControlPoint1,R(splineControlPoint3));W(splineControlPoint2,R(splineControlPoint4));
        W(splineControlPoint3,R(additionalInterpolationPoints1));W(splineControlPoint4,R(additionalInterpolationPoints2));}
    B(segmentBlendParam)=(uint8_t)d0;B(lateralTrackPosition)=B(opponentLateralPosition);TRY(bounds(t,4));
    d0=sub(R(splineControlPoint1),R(splineControlPoint3));if(d0&0x8000u)d0=neg(d0);
    if(s16(d0)>=20)B(curveSmoothingFlag)=0x80;
    d3=0xff;TRY(behind(t,d3,&position,&segment));return SCR_OK;
}
scr_status scr_opponent_initialize(scr_physics *p,scr_track_context *t,scr_visibility *v){
    uint8_t *g;uint16_t random;unsigned i;
    if(!p||!t||!p->data||p->data!=t->data)return SCR_BAD_ARGUMENT;
    if(p->size<SCR_DATA_SIZE||t->size<SCR_DATA_SIZE)return SCR_BAD_SIZE;
    TRY(scr_opponent_setup(t,v));g=p->data;TRY(scr_physics_random(p,&random));
    /* AND.W clears the original high byte before ADD.B; preserve byte carry. */
    random=(uint8_t)((random&0x7fu)+0x68u);
    for(i=0;i<8u;i+=2u)w16(g,O_opponentWheelPositions+i,add(r16(g,O_boundsMinX+i),random));
    return SCR_OK;
}
scr_status scr_opponent_visibility(uint8_t *g,size_t size){
    if(!g)return SCR_BAD_ARGUMENT;
    if(size<SCR_DATA_SIZE)return SCR_BAD_SIZE;
    if(B(networkGameMode))return SCR_BAD_ARGUMENT;
    B(opponentRelativePosition)=0;
    return SCR_OK;
}
