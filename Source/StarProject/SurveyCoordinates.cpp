#include "SurveyCoordinates.h"

ESurveyBodyId ResolveLegacySurveyBody(FStringView PlanetId)
{
    if (PlanetId.Equals(TEXTVIEW("Survey-01"), ESearchCase::IgnoreCase))
    {
        return ESurveyBodyId::Meridian;
    }
    return ESurveyBodyId::Unknown;
}

FSurveyFlightState FSurveyBodyFrame::ToSystem(const FSurveyFlightState& Local) const
{
    const FVector3d Offset = LocalToSystemRotation.RotateVector(Local.PositionCm);
    const FVector3d RelativeVelocity = LocalToSystemRotation.RotateVector(Local.VelocityCmPerSecond)
        + FVector3d::CrossProduct(AngularVelocityRadPerSecond, Offset);
    return {OriginCm + Offset,
        OriginVelocityCmPerSecond + RelativeVelocity};
}

FSurveyFlightState FSurveyBodyFrame::ToLocal(const FSurveyFlightState& System) const
{
    const FVector3d Offset = System.PositionCm - OriginCm;
    const FVector3d RelativeVelocity = System.VelocityCmPerSecond - OriginVelocityCmPerSecond
        - FVector3d::CrossProduct(AngularVelocityRadPerSecond, Offset);
    return {LocalToSystemRotation.UnrotateVector(Offset),
        LocalToSystemRotation.UnrotateVector(RelativeVelocity)};
}
