#pragma once
#include "CoreMinimal.h"

namespace SurveyTerrain
{
    constexpr double MeanRadius = 25000.; // centimetres
    constexpr int Cells = 96;
    FVector Vertex(int Face, int X, int Y);
    double GroundRadius(const FVector& Direction);
    FVector Normal(const FVector& Direction);
}
