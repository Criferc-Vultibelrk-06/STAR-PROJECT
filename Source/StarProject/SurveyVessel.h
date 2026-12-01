#pragma once

#include "CoreMinimal.h"

class AActor;
class UProceduralMeshComponent;

namespace SurveyVessel
{
    // Hull coordinates in centimetres. +X is the nose and +Z is the cabin ceiling.
    inline const FVector SeatEye(532., 0., 57.);
    inline const FVector AisleEye(365., 0., 79.);
    inline const FVector HatchEye(220., 68., 79.);
    void Build(AActor& Ship, TArray<TObjectPtr<UProceduralMeshComponent>>& LadderStages);
}
