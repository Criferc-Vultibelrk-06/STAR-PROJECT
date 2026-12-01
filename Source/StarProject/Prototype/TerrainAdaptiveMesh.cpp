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
    FBuilder(TFunctionRef<FSample(FIntVector)> InSample, int32 InLevels, double InError, double InScarpError,
             bool bInField = false, bool bInNear = false)
        : Sample(InSample), Levels(InLevels), ErrorCm(InError), ScarpErrorCm(InScarpError),
          bField(bInField), bNear(bInNear) {}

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
        // The field samples relief above two native planar facets. Both LODs keep the same
        // cells wherever this relief is nonzero, including the apron and edge of the scarp.
        // In the remaining plain the near mesh may subdivide an exactly coplanar native facet.
        const bool bSplitBase = bField && Leaf.Depth == 0 && (bNear ||
            At(A).HeightCm > .001 || At(B).HeightCm > .001 || At(C).HeightCm > .001 ||
            At(D).HeightCm > .001 || At((B+C)/2).HeightCm > .001);
        const double Limit = !bField && Leaf.Depth == MaxDepth ? ScarpErrorCm : ErrorCm;
        // The sharp cliff-to-talus turn changes the rock exposure and slope over
        // only a few metres. Resolve its contour even when the height is already
        // within budget: grazing light magnifies small errors in interpolated normals.
        bool bSplitRockTransition = false;
        if (bField && Leaf.Depth >= FieldReliefDepth-2 && Leaf.Depth < Levels)
        {
            const float RA = At(A).Color.R, RB = At(B).Color.R, RC = At(C).Color.R, RD = At(D).Color.R;
            const float MinRock = FMath::Min(FMath::Min(RA,RB),FMath::Min(RC,RD));
            const float MaxRock = FMath::Max(FMath::Max(RA,RB),FMath::Max(RC,RD));
            // Meridian's talus carries 0.50 rock; the cliff-and-bench band starts
            // at 0.75. Keep the finer cells exclusively at that narrow transition.
            bSplitRockTransition = MinRock >= .48f && MinRock < .75f && MaxRock > .52f && MaxRock-MinRock > .012f;
        }
        const bool bCanRefineRelief = Leaf.Depth < Levels && (!bField || Leaf.Depth < FieldReliefDepth);
        if (bSplitRockTransition || (bCanRefineRelief && (bSplitBase || MidError(A,B) > Limit || MidError(B,D) > Limit
            || MidError(D,C) > Limit || MidError(C,A) > Limit || MidError(B,C) > Limit)))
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
    bool bField, bNear;
    TMap<FIntVector, FSample> Samples;
    TSet<FIntVector> Corners;
    TMap<FIntVector, int32> ByPoint;
    FMesh Mesh;
};
}

FMesh Build(TConstArrayView<FPatch> Patches, TFunctionRef<FSample(FIntVector)> Sample, int32 Levels,
    double ErrorCm, double ScarpErrorCm)
{
    const int32 Depth = FMath::Clamp(Levels, 0, MaxDepth) + (Levels >= MaxDepth && ScarpErrorCm > 0.);
    return FBuilder(Sample, Depth, FMath::Max(0., ErrorCm), ScarpErrorCm).Run(Patches);
}

FMesh BuildField(const FPatch& Patch, TFunctionRef<FSample(FIntVector)> Sample, bool bNear)
{
    return FBuilder(Sample, FieldDepth, 8., 0., true, bNear).Run(MakeArrayView(&Patch,1));
}

void CreateSection(const FMesh& Mesh, int32 Section, UProceduralMeshComponent& Component, bool bNativeAlbedoUVs)
{
    const TArray<int32>& Source = Mesh.Sections[Section].Indices;
    if (bNativeAlbedoUVs)
    {
        // A triangle has exactly one opaque material and one matching collision face.
        // Only the transition pays for both source surfaces in the single blended shader.
        FProcMeshSection Sections[3];
        TMap<int32,int32> LocalIndices[3];
        Sections[0].bEnableCollision = true;
        Sections[1].bEnableCollision = true;
        Sections[2].bEnableCollision = true;
        auto Submit = [&](int32 Slot, const int32* Triangle)
        {
            FProcMeshSection& S = Sections[Slot];
            for (int32 J=0; J<3; ++J)
            {
                const int32 Index = Triangle[J];
                if (const int32* Local = LocalIndices[Slot].Find(Index))
                {
                    S.ProcIndexBuffer.Add(*Local);
                    continue;
                }
                const auto& SourceVertex = Mesh.Vertices[Index];
                const auto& Sample = SourceVertex.Sample;
                FProcMeshVertex V;
                V.Position = Sample.Position;
                V.Normal = SourceVertex.Normal;
                if (Slot == 1)
                {
                    // Supply the original stock vertex format and material on the native
                    // plain. No opacity mask or custom UVs participate in this pass.
                    V.Color = Sample.NativeAlbedo.ToFColor(false);
                }
                else
                {
                    V.Color = Sample.Color.ToFColor(false);
                    V.UV0 = FVector2D(Sample.NativeAlbedo.R,Sample.NativeAlbedo.G);
                    V.UV1 = FVector2D(Sample.NativeAlbedo.B,0.);
                }
                S.SectionLocalBox += V.Position;
                const int32 Local = S.ProcVertexBuffer.Add(V);
                LocalIndices[Slot].Add(Index,Local);
                S.ProcIndexBuffer.Add(Local);
            }
        };
        for (int32 I=0; I<Source.Num(); I+=3)
        {
            const int32* Tri = &Source[I];
            const uint8 A = Mesh.Vertices[Tri[0]].Sample.Color.ToFColor(false).A;
            const uint8 B = Mesh.Vertices[Tri[1]].Sample.Color.ToFColor(false).A;
            const uint8 C = Mesh.Vertices[Tri[2]].Sample.Color.ToFColor(false).A;
            if (FMath::Max3(A,B,C) == 0)
            {
                Submit(1,Tri);
                continue;
            }
            Submit(FMath::Min3(A,B,C)==255 ? 0 : 2,Tri);
        }
        for (int32 Slot=0; Slot<3; ++Slot)
            Component.SetProcMeshSection(Slot,Sections[Slot]);
        return;
    }

    TMap<int32, int32> ToLocal;
    TArray<FVector> Positions, Normals;
    TArray<FLinearColor> Colors;
    TArray<int32> Indices;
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
    Component.CreateMeshSection_LinearColor(0, Positions, Indices, Normals, {}, Colors, {}, true);
}
}
