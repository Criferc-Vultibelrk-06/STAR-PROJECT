#pragma once

#include "CoreMinimal.h"

class UProceduralMeshComponent;

namespace TerrainAdaptiveMesh
{
    // Even the finest leaf has a representable centre, used when stitching an edge.
    constexpr int32 CellSpan = 8;
    constexpr int32 MaxDepth = 2;

    struct FPatch
    {
        // AxisX and AxisY each advance one integer lattice unit. Axes point outwards
        // under X cross Y. Patches that meet must use the same lattice on their edge.
        FIntVector Origin, AxisX, AxisY;
        FIntPoint Cells;
    };

    struct FSample
    {
        FVector Position;
        double HeightCm;
        FLinearColor Color;
    };

    struct FVertex
    {
        FIntVector Point;
        FSample Sample;
        FVector Normal;
    };

    struct FSection
    {
        TArray<int32> Indices;         // global vertex indices
        TArray<uint8> TriangleDepths;  // depth of the leaf that owns this triangle
        TArray<int32> CellStarts;      // index offset per row-major base cell, then end
    };

    struct FMesh
    {
        TArray<FVertex> Vertices;
        TArray<FSection> Sections;
    };

    // Level 0 replicates the two fixed triangles of each original cell. At higher
    // levels, ErrorCm is the allowed radial profile interpolation error at the five probes.
    FMesh Build(TConstArrayView<FPatch> Patches, TFunctionRef<FSample(FIntVector)> Sample,
        int32 Levels, double ErrorCm);
    void CreateSection(const FMesh& Mesh, int32 Section, UProceduralMeshComponent& Component);
}
