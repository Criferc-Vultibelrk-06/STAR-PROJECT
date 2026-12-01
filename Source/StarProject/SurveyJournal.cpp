#include "SurveyJournal.h"
#include "SurveyTerrain.h"
FVector FSurveyFix::Resolve() const
{
    const FVector N=Direction.GetSafeNormal();
    return N*(SurveyTerrain::GroundRadius(N)+Height);
}
FSurveyFix FSurveyFix::At(const FVector& P)
{
    FSurveyFix F;
    F.Direction=P.GetSafeNormal();
    F.Height=P.Size()-SurveyTerrain::GroundRadius(F.Direction);
    return F;
}
bool FSurveyFix::Valid() const
{
    return !Direction.ContainsNaN() && Direction.IsUnit(.001) && FMath::IsFinite(Height) && Height>=-10000. && Height<1.e14;
}
bool USurveyJournal::Valid() const
{
    if((Version!=1 && Version!=2) || Planet!=TEXT("Survey-01") || Generation<=0 || !Pilot.Valid() || !Vessel.Valid() ||
        Forward.ContainsNaN() || ShipForward.ContainsNaN() || VesselTilt.ContainsNaN() || !FMath::IsFinite(Pitch) ||
        (Version==2 && Destination>12 && Destination<20) || Destination<0 || Destination>=20+Marks.Num()) return false;
    if(InCabin && (Flying || CabinEye.ContainsNaN() || !FMath::IsFinite(CabinYaw) ||
        CabinEye.X<129. || CabinEye.X>461. || FMath::Abs(CabinEye.Y)>106. || FMath::Abs(CabinEye.Z-79.)>1.)) return false;
    for(const auto& M:Marks) if(!M.Fix.Valid() || M.Name.IsEmpty() || M.Name.Len()>64) return false;
    return true;
}
