#pragma once

#include "../Prototype/VolcanicFieldScene.h"
#include "../SurveyTerrain.h"
#include "Misc/AutomationTest.h"
#include "ProceduralMeshComponent.h"

// Count submitted triangles incident on the original cell perimeter; a position
// on the analytic surface is insufficient if the neighbour uses a different edge.
inline bool VerifyVolcanicFieldPerimeter(FAutomationTestBase& Test, AVolcanicFieldScene& Field)
{
    const FVector Corners[] = {
        SurveyTerrain::Vertex(0,95,94), SurveyTerrain::Vertex(0,96,94),
        SurveyTerrain::Vertex(0,96,95), SurveyTerrain::Vertex(0,95,95)
    };
    auto CountEdges = [&](UProceduralMeshComponent* Component, int32 Which, FIntVector4& Sums)
    {
        const FProcMeshSection* Section = Component->GetProcMeshSection(Which);
        if (!Section) return;
        int32 CornerIDs[4], Found = 0;
        for (int32 I = 0; I < 4; ++I)
        {
            const FVector Local = Component->GetComponentTransform().InverseTransformPosition(Corners[I]);
            CornerIDs[I] = Section->ProcVertexBuffer.IndexOfByPredicate(
                [&](const FProcMeshVertex& V) { return V.Position.Equals(Local,.1); });
            Found += CornerIDs[I] != INDEX_NONE;
        }
        if (Found < 2) return;
        const TArray<uint32>& Tri = Section->ProcIndexBuffer;
        for (int32 T = 0; T < Tri.Num(); T += 3)
            for (int32 I = 0; I < 4; ++I)
            {
                const int32 A = CornerIDs[I], B = CornerIDs[(I+1)%4];
                if (A == INDEX_NONE || B == INDEX_NONE) continue;
                const bool bHasA = Tri[T] == uint32(A) || Tri[T+1] == uint32(A) || Tri[T+2] == uint32(A);
                const bool bHasB = Tri[T] == uint32(B) || Tri[T+1] == uint32(B) || Tri[T+2] == uint32(B);
                Sums[I] += bHasA && bHasB;
            }
    };
    auto Check = [&](bool bEnabled)
    {
        const FIntVector4 One(1,1,1,1), Two(2,2,2,2);
        Field.SetGroupEnabled(bEnabled);
        bool bPass = true;
        for (bool bNear : {false,true})
        {
            const FVector Viewer = AVolcanicFieldScene::SitePosition(27400.,15350.,bNear ? 2. : 16000.);
            Field.SelectDetail(Viewer);
            Field.UpdateFieldDetail(Viewer);
            FIntVector4 Native(0,0,0,0), Patch(0,0,0,0);
            for (UProceduralMeshComponent* Tile : Field.GetTiles())
                CountEdges(Tile,Tile->IsMeshSectionVisible(0) ? 0 : 1,Native);
            auto* Mesh = Field.MeshForDetail(bNear);
            for (int32 S=0; S<Mesh->GetNumSections(); ++S)
            {
                const FProcMeshSection* Section=Mesh->GetProcMeshSection(S);
                if (Section && Section->bEnableCollision && Section->bSectionVisible)
                    CountEdges(Mesh,S,Patch);
            }
            bPass &= Test.TestTrue(TEXT("Selected field LOD has the requested visibility and physical participation"),
                Field.IsNearDetail() == bNear && Mesh->IsVisible() == bEnabled &&
                (Mesh->GetCollisionEnabled() != ECollisionEnabled::NoCollision) == bEnabled);
            bPass &= Test.TestTrue(TEXT("Every parent-cell edge has two incident rendered triangles"),
                Patch == One && Native == (bEnabled ? One : Two));
        }
        return bPass;
    };
    bool bPass = Check(true);
    bPass &= Check(false);
    Field.OnConstruction(Field.GetActorTransform());
    bPass &= Check(true);
    return bPass;
}
