#pragma once

#include "CoreMinimal.h"

class UProceduralMeshComponent;

namespace TerrainAdaptiveMesh
{
    // Even the finest leaf has a representable centre, used when stitching an edge.
    constexpr int32 MaxDepth = 2;
    constexpr int32 FieldReliefDepth = 6;
    constexpr int32 FieldDepth = FieldReliefDepth + 2;
    constexpr int32 CellSpan = 1 << (FieldDepth + 1);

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
        FLinearColor NativeAlbedo = FLinearColor::Black; // Native field colour packed into optional UV channels.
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
    // With both ordinary levels enabled, a positive ScarpErrorCm permits one further
    // subdivision only on leaves still exceeding that residual.
    FMesh Build(TConstArrayView<FPatch> Patches, TFunctionRef<FSample(FIntVector)> Sample,
        int32 Levels, double ErrorCm, double ScarpErrorCm = 0.);
    // The two full-scale LODs share a lattice and refinement over all volcanic relief.
    // The near LOD adds detail to the surrounding native plain.
    FMesh BuildField(const FPatch& Patch, TFunctionRef<FSample(FIntVector)> Sample, bool bNear);
    void CreateSection(const FMesh& Mesh, int32 Section, UProceduralMeshComponent& Component, bool bNativeAlbedoUVs = false);
}
