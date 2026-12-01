#include "Misc/AutomationTest.h"

#if WITH_EDITOR && WITH_DEV_AUTOMATION_TESTS
#include "../Prototype/VolcanicFieldScene.h"
#include "Components/HierarchicalInstancedStaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "GameFramework/GameModeBase.h"
#include "GameFramework/WorldSettings.h"
#include "ProceduralMeshComponent.h"
#include "StaticMeshResources.h"
#include "Tests/AutomationCommon.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FVolcanicRockContact, "StarProject.Prototype.TerrainGroups.RockContact",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FVolcanicRockContact::RunTest(const FString&)
{
    FTestWorldWrapper Scene;
    if (!Scene.CreateTestWorld(EWorldType::Game)) return false;
    UWorld* World = Scene.GetTestWorld();
    World->GetWorldSettings()->DefaultGameMode = AGameModeBase::StaticClass();
    if (!Scene.BeginPlayInTestWorld()) return false;
    auto* Site = World->SpawnActor<AVolcanicFieldScene>();
    if (!TestNotNull(TEXT("Meridian field"),Site)) return false;
    auto Layers = Site->GetComponentsByTag(UHierarchicalInstancedStaticMeshComponent::StaticClass(),TEXT("VolcanicDressing"));
    if (!TestEqual(TEXT("Basalt and talus layers"),Layers.Num(),2)) return false;
    const FCollisionQueryParams Params(SCENE_QUERY_STAT(VolcanicRockSupport),true);
    for (UActorComponent* Layer : Layers)
    {
        auto* Rocks = CastChecked<UHierarchicalInstancedStaticMeshComponent>(Layer);
        const UStaticMesh* Model = Rocks->GetStaticMesh();
        if (!TestNotNull(TEXT("Instanced model"),Model) || !TestTrue(TEXT("Stock dressing populated"),Rocks->GetInstanceCount() >= 48)) return false;
        const auto& Buffer = Model->GetRenderData()->LODResources[0].VertexBuffers.PositionVertexBuffer;
        if (!TestTrue(TEXT("Editor has CPU-readable LOD0 vertices"),Buffer.GetNumVertices() && Buffer.GetVertexData() != nullptr)) return false;
        // Only the lower portion of these small, rigid rocks can bear on the
        // accepted smooth patch. Test real vertices, including off-centre soles.
        TArray<FVector> Lower;
        const FBox Bounds = Model->GetBoundingBox();
        const double Cut = Bounds.Min.Z + .3 * Bounds.GetSize().Z;
        for (uint32 J = 0; J < Buffer.GetNumVertices(); ++J)
        {
            const FVector P(Buffer.VertexPosition(J));
            if (P.Z < Cut) Lower.Add(P);
        }
        if (!TestTrue(TEXT("Model has a lower shell"),!Lower.IsEmpty())) return false;
        // Long radial rays remain valid on steep scarps where adjacent vertices
        // on the lower shell can be well above the lowest supported vertex.
        const double Reach = FMath::Max(2000.,Bounds.GetSize().Size()*4.);
        double Highest = -DBL_MAX, Deepest = DBL_MAX;
        constexpr int32 Count = 48;
        for (int32 K = 0; K < Count; ++K)
        {
            FTransform Pose;
            Rocks->GetInstanceTransform(K * (Rocks->GetInstanceCount()-1) / (Count-1),Pose,true);
            double Closest = DBL_MAX;
            for (const FVector& P : Lower)
            {
                const FVector W = Pose.TransformPosition(P);
                const FVector Up = W.GetSafeNormal();
                FHitResult Hit;
                if (!Site->SurfaceMesh()->LineTraceComponent(Hit,W+Up*Reach,W-Up*Reach,Params))
                {
                    AddError(FString::Printf(TEXT("%s instance %d lower-shell ray missed terrain at %s (radius %.3f cm, reach %.1f cm)"),
                        *Model->GetName(),K,*W.ToString(),W.Size(),Reach));
                    return false;
                }
                Closest = FMath::Min(Closest,(W-Hit.ImpactPoint).Dot(Up));
            }
            Highest = FMath::Max(Highest,Closest);
            Deepest = FMath::Min(Deepest,Closest);
        }
        AddInfo(FString::Printf(TEXT("%s: %d rocks, %d distributed instances x %d physical lower vertices, signed sole/facet range %.3f to %.3f cm"),
            *Model->GetName(),Rocks->GetInstanceCount(),Count,Lower.Num(),Deepest,Highest));
        TestTrue(TEXT("Measured soles within 5 cm of terrain"),Deepest >= -5. && Highest <= 5.);
    }
    return true;
}
#endif

