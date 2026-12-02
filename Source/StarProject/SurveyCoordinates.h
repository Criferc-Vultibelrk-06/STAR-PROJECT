#pragma once

#include "Containers/StringView.h"
#include "Math/Quat.h"
#include "Math/Vector.h"

// Explicit values keep body identifiers stable when the body catalog is reordered.
enum class ESurveyBodyId : uint8
{
    Unknown = 0,
    Meridian = 1,
    Ferrum = 2,
    Rime = 3,
    Cinder = 4,
    Star = 5
};

ESurveyBodyId ResolveLegacySurveyBody(FStringView PlanetId);

struct FSurveyFlightState
{
    FVector3d PositionCm = FVector3d::ZeroVector;
    FVector3d VelocityCmPerSecond = FVector3d::ZeroVector;
};

// An instantaneous body-local frame. Rotation is a unit quaternion from local
// axes to system axes. Angular velocity is expressed in system axes.
struct FSurveyBodyFrame
{
    FVector3d OriginCm = FVector3d::ZeroVector;
    FQuat4d LocalToSystemRotation = FQuat4d::Identity;
    FVector3d OriginVelocityCmPerSecond = FVector3d::ZeroVector;
    FVector3d AngularVelocityRadPerSecond = FVector3d::ZeroVector;

    FSurveyFlightState ToSystem(const FSurveyFlightState& Local) const;
    FSurveyFlightState ToLocal(const FSurveyFlightState& System) const;
};
