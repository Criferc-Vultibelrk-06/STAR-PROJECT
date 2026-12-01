#include "TerrainAdaptiveMesh.h"
#include "ProceduralMeshComponent.h"

namespace TerrainAdaptiveMesh
{
namespace
{
struct FLeaf
{
    FIntVector Origin;
    int32 Cell;
    uint8 Depth;
};

class FBuilder
{
public:
    FBuilder(TFunctionRef<FSample(FIntVector)> InSample, int32 InLevels, double InError, double InScarpError)
        : Sample(InSample), Levels(InLevels + (InLevels == MaxDepth && InScarpError > 0.)),
          ErrorCm(InError), ScarpErrorCm(InScarpError) {}

    FMesh Run(TConstArrayView<FPatch> Patches)
    {
        TArray<TArray<FLeaf>> Leaves;
        Leaves.SetNum(Patches.Num());
        Mesh.Sections.SetNum(Patches.Num());
        for (int32 P = 0; P < Patches.Num(); ++P)
        {
            const FPatch& Patch = Patches[P];
            for (int32 Y = 0; Y < Patch.Cells.Y; ++Y)
                for (int32 X = 0; X < Patch.Cells.X; ++X)
                {
                    const FIntVector Origin = Patch.Origin + (Patch.AxisX * X + Patch.AxisY * Y) * CellSpan;
                    Divide(Patch, {Origin, X + Y * Patch.Cells.X, 0}, Leaves[P]);
                }
        }

        // All leaf corners on all patches are now known, including those supplied by
        // a finer neighbour on another cube face. Triangulate each edge against that set.
        for (int32 P = 0; P < Patches.Num(); ++P)
        {
            FSection& Section = Mesh.Sections[P];
            for (const FLeaf& Leaf : Leaves[P])
            {
                if (Leaf.Cell == Section.CellStarts.Num())
                    Section.CellStarts.Add(Section.Indices.Num());
                Triangulate(Patches[P], Leaf, Section);
            }
            Section.CellStarts.Add(Section.Indices.Num());
        }
        for (FVertex& V : Mesh.Vertices)
            V.Normal.Normalize();
        return MoveTemp(Mesh);
    }

private:
    const FSample& At(FIntVector Point)
    {
        if (const FSample* Found = Samples.Find(Point))
            return *Found;
        return Samples.Add(Point, Sample(Point));
    }

    double MidError(FIntVector A, FIntVector B)
    {
        const double HA = At(A).HeightCm, HB = At(B).HeightCm;
        return FMath::Abs(At((A + B) / 2).HeightCm - .5 * (HA + HB));
    }

    void Divide(const FPatch& Patch, const FLeaf& Leaf, TArray<FLeaf>& Out)
    {
        const int32 Span = CellSpan >> Leaf.Depth;
        const FIntVector A = Leaf.Origin, U = Patch.AxisX * Span, V = Patch.AxisY * Span;
        const FIntVector B = A + U, C = A + V, D = B + V;
        const double Limit = Leaf.Depth == MaxDepth ? ScarpErrorCm : ErrorCm;
        if (Leaf.Depth < Levels && (MidError(A,B) > Limit || MidError(B,D) > Limit
            || MidError(D,C) > Limit || MidError(C,A) > Limit || MidError(B,C) > Limit))
        {
            const uint8 Depth = Leaf.Depth + 1;
            Divide(Patch, {A, Leaf.Cell, Depth}, Out);
            Divide(Patch, {A + U/2, Leaf.Cell, Depth}, Out);
            Divide(Patch, {A + V/2, Leaf.Cell, Depth}, Out);
            Divide(Patch, {A + (U+V)/2, Leaf.Cell, Depth}, Out);
            return;
        }
        Out.Add(Leaf);
        Corners.Add(A);
        Corners.Add(B);
        Corners.Add(C);
        Corners.Add(D);
    }

    int32 Vertex(FIntVector Point)
    {
        if (const int32* Found = ByPoint.Find(Point))
            return *Found;
        const int32 Index = Mesh.Vertices.Add({Point, At(Point), FVector::ZeroVector});
        ByPoint.Add(Point, Index);
        return Index;
    }

    void Emit(FSection& Section, int32 A, int32 B, int32 C, uint8 Depth)
    {
        Section.Indices.Append({A,B,C});
        Section.TriangleDepths.Add(Depth);
        const FVector Normal = FVector::CrossProduct(
            Mesh.Vertices[C].Sample.Position - Mesh.Vertices[A].Sample.Position,
            Mesh.Vertices[B].Sample.Position - Mesh.Vertices[A].Sample.Position);
        Mesh.Vertices[A].Normal += Normal;
        Mesh.Vertices[B].Normal += Normal;
        Mesh.Vertices[C].Normal += Normal;
    }

    // Emit the clockwise edge's starting vertex and any hanging nodes in traversal order.
    void AppendEdge(FIntVector A, FIntVector B, int32 Span, TArray<int32, TInlineAllocator<16>>& Ring)
    {
        const FIntVector Mid = (A + B) / 2;
        if (Span > (CellSpan >> Levels) && Corners.Contains(Mid))
        {
            AppendEdge(A, Mid, Span/2, Ring);
            AppendEdge(Mid, B, Span/2, Ring);
        }
        else
            Ring.Add(Vertex(A));
    }

    void Triangulate(const FPatch& Patch, const FLeaf& Leaf, FSection& Section)
    {
        const int32 Span = CellSpan >> Leaf.Depth;
        const FIntVector A = Leaf.Origin, B = A + Patch.AxisX * Span;
        const FIntVector C = A + Patch.AxisY * Span, D = C + Patch.AxisX * Span;
        TArray<int32, TInlineAllocator<16>> Ring;
        AppendEdge(A,C,Span,Ring);
        AppendEdge(C,D,Span,Ring);
        AppendEdge(D,B,Span,Ring);
        AppendEdge(B,A,Span,Ring);
        if (Ring.Num() == 4)
        {
            Emit(Section, Ring[0], Ring[1], Ring[3], Leaf.Depth);
            Emit(Section, Ring[3], Ring[1], Ring[2], Leaf.Depth);
        }
        else
        {
            const int32 Center = Vertex((A+D)/2);
            for (int32 I = 0; I < Ring.Num(); ++I)
                Emit(Section, Center, Ring[I], Ring[(I+1) % Ring.Num()], Leaf.Depth);
        }
    }

    TFunctionRef<FSample(FIntVector)> Sample;
    int32 Levels;
    double ErrorCm;
    double ScarpErrorCm;
    TMap<FIntVector, FSample> Samples;
    TSet<FIntVector> Corners;
    TMap<FIntVector, int32> ByPoint;
    FMesh Mesh;
};
}

FMesh Build(TConstArrayView<FPatch> Patches, TFunctionRef<FSample(FIntVector)> Sample, int32 Levels,
    double ErrorCm, double ScarpErrorCm)
{
    return FBuilder(Sample, FMath::Clamp(Levels, 0, MaxDepth), FMath::Max(0., ErrorCm), ScarpErrorCm).Run(Patches);
}

void CreateSection(const FMesh& Mesh, int32 Section, UProceduralMeshComponent& Component)
{
    TMap<int32, int32> ToLocal;
    TArray<FVector> Positions, Normals;
    TArray<FLinearColor> Colors;
    TArray<int32> Indices;
    const TArray<int32>& Source = Mesh.Sections[Section].Indices;
    Indices.Reserve(Source.Num());
    for (int32 Index : Source)
    {
        if (const int32* Local = ToLocal.Find(Index))
            Indices.Add(*Local);
        else
        {
            const FVertex& Vertex = Mesh.Vertices[Index];
            const int32 NewIndex = Positions.Add(Vertex.Sample.Position);
            Normals.Add(Vertex.Normal);
            Colors.Add(Vertex.Sample.Color);
            ToLocal.Add(Index, NewIndex);
            Indices.Add(NewIndex);
        }
    }
    // The procedural mesh cooks Chaos collision from these same submitted triangles.
    Component.CreateMeshSection_LinearColor(0, Positions, Indices, Normals, {}, Colors, {}, true);
}
}
