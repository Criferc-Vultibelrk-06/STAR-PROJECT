#include "SurveyCoordinates.h"

ESurveyBodyId ResolveLegacySurveyBody(FStringView PlanetId)
{
    if (PlanetId.Equals(TEXTVIEW("Survey-01"), ESearchCase::CaseSensitive))
    {
        return ESurveyBodyId::Meridian;
    }
    return ESurveyBodyId::Unknown;
}

FSurveyFlightState FSurveyBodyFrame::ToSystem(const FSurveyFlightState& Local) const
{
    const FVector3d Offset = LocalToSystemRotation.RotateVector(Local.PositionCm);
    const FVector3d FrameVelocity = OriginVelocityCmPerSecond
        + FVector3d::CrossProduct(AngularVelocityRadPerSecond, Offset);
    return {OriginCm + Offset,
        FrameVelocity + LocalToSystemRotation.RotateVector(Local.VelocityCmPerSecond)};
}

FSurveyFlightState FSurveyBodyFrame::ToLocal(const FSurveyFlightState& System) const
{
    const FVector3d Offset = System.PositionCm - OriginCm;
    const FVector3d FrameVelocity = OriginVelocityCmPerSecond
        + FVector3d::CrossProduct(AngularVelocityRadPerSecond, Offset);
    return {LocalToSystemRotation.UnrotateVector(Offset),
        LocalToSystemRotation.UnrotateVector(System.VelocityCmPerSecond - FrameVelocity)};
}
