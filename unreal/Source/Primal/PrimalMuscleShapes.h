#pragma once

#include "PrimalMuscle.h"

// The muscles themselves. The game moves them, and the bake uses the same
// table for the strands of the coat, which cannot follow the shader.
namespace PrimalMuscle
{
enum EMuscle { Deltoid,Triceps,Biceps,Extensors,Flexors,Pectoral,Lat,Scapula,Trapezius,Spinal,Glute,Quad,Vastus,Hamstring,Calf,Flank,Belly };

// Measured on the adult male in his bind pose, left side, in centimetres.
// Positions hang from two joints, so they follow the other two skeletons.
struct FMuscleShape
{
    const TCHAR *From,*To,*Frame;
    double Along;
    FVector Offset,Axis;   // a zero axis runs from joint to joint
    double Half,Radius;
    FVector Out;
    double Peak,Edge;      // swelling in cm, and where its side of the body begins
    double Soft,Rate;      // share of the body's shaking it follows, and its own frequency in Hz
    double Firm;           // 0 for a soft swelling, 1 for one with a clear edge
    double Ride;           // cm the belly of the muscle climbs towards the body
};
inline const FMuscleShape MuscleShapes[]={
    {TEXT("upper"),TEXT("fore"),TEXT("upper"),.23,{-2.5,9.,0.},{0,0,0},29,15,{.05,.93,.30},6.0,17,.16,5.2,0.35,1.},
    {TEXT("upper"),TEXT("fore"),TEXT("upper"),.50,{-14.,3.,0.},{0,0,0},23,11.5,{-.90,.44,0},9.6,19,.18,4.8,0.55,2.},
    {TEXT("upper"),TEXT("fore"),TEXT("upper"),.52,{9.,1.5,0.},{0,0,0},23,10.8,{.97,.22,0},4.8,19,.13,5.6,0.3,1.5},
    {TEXT("fore"),TEXT("hand"),TEXT("fore"),.22,{3.5,5.5,3.5},{0,0,0},17,9.4,{.42,.80,.42},8.0,17,.07,7.,0.55,1.5},
    {TEXT("fore"),TEXT("hand"),TEXT("fore"),.30,{-4.5,1.5,-4.5},{0,0,0},17,9.4,{-.62,.48,-.62},8.2,17,.09,6.6,0.55,1.5},
    {TEXT("thorax"),nullptr,TEXT("thorax"),0,{16.,13.,-17.},{.1,.94,.33},18,13,{.38,.10,-.92},5.8,0,.30,4.4,0.35,0.},
    {TEXT("thorax"),nullptr,TEXT("thorax"),0,{-13.,23.,-9.},{-.88,-.12,-.46},27,16.5,{-.12,.93,.34},6.4,6,.25,4.6,0.45,0.},
    {TEXT("thorax"),nullptr,TEXT("thorax"),0,{-3.,13.5,16.5},{-.95,.26,-.14},30,15.5,{0,.30,.95},3.6,.5,.10,6.5,0.3,0.},
    {TEXT("neck"),nullptr,TEXT("thorax"),0,{-2.,8.,17.},{.95,-.25,0.},19,10.5,{.05,.45,.89},3.6,.5,.15,5.8,0.15,0.},
    {TEXT("lumbar"),nullptr,TEXT("lumbar"),0,{2.,7.,14.},{.96,0.,.26},27,10,{0,.22,.97},2.8,0,.15,5.8,0.3,0.},
    {TEXT("hips"),nullptr,TEXT("hips"),0,{-8.,16.,-2.},{.35,.15,-.92},24,17,{-.72,.64,.26},6.4,2,.32,3.9,0.35,0.},
    {TEXT("thigh"),TEXT("shank"),TEXT("thigh"),.50,{8.5,1.5,6.},{0,0,0},25,12.2,{.78,.28,.55},7.2,7,.19,4.4,0.5,2.},
    {TEXT("thigh"),TEXT("shank"),TEXT("thigh"),.42,{-.5,9.5,2.},{0,0,0},20,10.8,{.10,.98,.12},5.8,9,.17,4.6,0.4,1.5},
    {TEXT("thigh"),TEXT("shank"),TEXT("thigh"),.40,{-9.5,2.,-6.5},{0,0,0},18.5,10.8,{-.80,.30,-.52},7.2,7,.19,4.2,0.45,2.},
    {TEXT("shank"),TEXT("foot"),TEXT("shank"),.40,{-5.5,.5,4.},{0,0,0},17,9.4,{-.76,.24,.60},9.4,7,.10,5.4,0.5,2.},
    {TEXT("lumbar"),nullptr,TEXT("lumbar"),0,{10.,21.,-14.},{.94,0.,.30},20,15,{0,.96,-.28},1.8,4,.28,3.0,0,0.},
    {TEXT("lumbar"),nullptr,TEXT("lumbar"),0,{15.,0.,-24.},{.93,0.,.36},27,20,{-.10,0,-.99},2.2,-1000,.28,2.4,0,0.}
};
static_assert(UE_ARRAY_COUNT(MuscleShapes)==PerSide+1,"One shape for each muscle of one side, then the belly");

// One muscle on the skeleton of one chimp, in the bind pose.
struct FMuscleSeat { int Kind=0,Bone=0; FVector Centre,Axis,Out; };

// Find gives the index of a joint in Bind, or INDEX_NONE.
template<class FFind>
FMuscleSeat Seat(int M,const TArray<FVector>& Bind,FFind&& Find)
{
    const bool Middle=M==2*PerSide;
    const bool Left=M<PerSide;
    FMuscleSeat Out;
    Out.Kind=Middle?int(Belly):M%PerSide;
    const auto& Shape=MuscleShapes[Out.Kind];
    auto Joint=[&](const TCHAR* Base){
        const int Found=Find(FString(Base));
        return Found!=INDEX_NONE?Found:Find(FString(Base)+(Left?TEXT("L"):TEXT("R")));
    };
    auto Mirror=[&](FVector V){ if (!Middle && !Left) V.Y=-V.Y; return V; };
    const FVector From=Bind[Joint(Shape.From)], To=Shape.To?Bind[Joint(Shape.To)]:From;
    Out.Bone=Joint(Shape.Frame);
    Out.Centre=FMath::Lerp(From,To,Shape.Along)+Mirror(Shape.Offset);
    Out.Axis=(Shape.To?To-From:Mirror(Shape.Axis)).GetSafeNormal();
    Out.Out=Mirror(Shape.Out).GetSafeNormal();
    return Out;
}

// Share of a muscle's push that a point of the bind pose gets while the
// muscle is half tense. The same sum as in MuscleMaterials.inl.
inline double Share(int M,const FMuscleSeat& At,const FVector& P)
{
    const auto& Shape=MuscleShapes[At.Kind];
    const bool Middle=M==2*PerSide;
    if (!Middle && (P.Y>=0.)!=(M<PerSide)) return 0.;
    const double Side=(Middle?1e6:FMath::Abs(P.Y))-Shape.Edge;
    const FVector D=P-(At.Centre-At.Axis*(.5*Shape.Ride));
    if (Side<=0. || (D|D)>=Reach*Reach) return 0.;
    const double Along=D|At.Axis, Fat=1./(Shape.Radius*Shape.Radius);
    const double Q=((D|D)-Along*Along)*Fat+FMath::Square(Along/Shape.Half);
    if (Q>=1.) return 0.;
    const double E=1.-Q, H=1.-Q*Q;
    return FMath::Lerp(E*E*(1.-Groove*Q),H*H*(1.-FirmGroove*Q*Q),Shape.Firm)*FMath::SmoothStep(0.,EdgeWidth,Side);
}
}
