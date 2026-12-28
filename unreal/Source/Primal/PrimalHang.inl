// The body below a limb. Included by PrimalPose.cpp, after its rotation
// helpers. Lengths are centimetres in the unscaled rig.

// The legs hang loosely bent. They trail behind the swing and kick a little
// forward at its end, never quite together.
void APrimalPawn::HangLimbs(int I,FVector Root,FVector& Goal,FQuat& Grip) const
{
    const double Side=I%2?-1.:1.;
    const FVector Flow=GetActorQuat().UnrotateVector(HangSpeed)/BodyScale;
    const FVector Off=GetActorQuat().UnrotateVector(HangBob-FMath::Lerp(HangPrior,HangPivot,FMath::SmoothStep(0.,1.,HangPass)))/BodyScale;
    const double Trail=FMath::Clamp(-.070*Flow.X+.16*Off.X,-24.,24.);
    const double Tuck=FMath::Clamp(Off.X/70.,0.,1.);
    const double Small=ChimpIndex==2?.94:1.;
    Goal=Root+FVector(3.+Trail+5.*Side+1.6*FMath::Sin(Clock*1.7+Side),Side*7.-.05*Flow.Y,(-62.+4.*Side+9.*Tuck+1.2*FMath::Sin(Clock*2.1+2.*Side))*Small);
    Grip=FQuat(FVector::ForwardVector,-Side*.18)*Bend(.62-.012*Trail);
}

// How far the fingers are hooked. They open on the way to the next hold.
double APrimalPawn::HangGrip(int I) const
{
    if (Holds[I].Locked) return 1.;
    return 1.-.72*FMath::Square(FMath::Sin(PI*FMath::Clamp(HangReach,0.,1.)));
}
