#pragma once
#include "CoreMinimal.h"

namespace SurveyTerrain
{
    constexpr double MeanRadius = 150000000.; // centimetres
    constexpr int Cells = 144;
    FVector Vertex(int Face, int X, int Y);
    double GroundRadius(const FVector& Direction);
    FVector Normal(const FVector& Direction);
}
