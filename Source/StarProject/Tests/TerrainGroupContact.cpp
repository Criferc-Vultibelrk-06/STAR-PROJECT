#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "../Prototype/TerrainGroups.h"
#include "../Prototype/TerrainGroupSphere.h"
#include "Components/SphereComponent.h"
#include "GameFramework/GameModeBase.h"
#include "GameFramework/WorldSettings.h"
#include "ProceduralMeshComponent.h"
#include "Tests/AutomationCommon.h"

namespace
{
struct FLandingSite
{
    UProceduralMeshComponent* Chunk;
    FVector Center, Normal;
    TerrainGroups::FSample Sample;
};

bool IsChunkEdge(int32 A, int32 B)
{
    constexpr int32 Cells = ATerrainGroupSphere::CellsPerFace, VerticesPerEdge = Cells + 1;
    const int32 AX = A % VerticesPerEdge, AY = A / VerticesPerEdge;
    return (AX == B % VerticesPerEdge && (AX == 0 || AX == Cells))
        || (AY == B / VerticesPerEdge && (AY == 0 || AY == Cells));
}

// Search the actual section indices. The two probe triangles must share an entire
// edge across different cooked bodies and lie on opposite sides of a group transition.
bool FindBlendedSeam(ATerrainGroupSphere& Sphere, FLandingSite (&Sites)[2])
{
    const auto& Planet = TerrainGroups::DemoPlanet(Sphere.PlanetIndex);
    TInlineComponentArray<UProceduralMeshComponent*> Chunks(&Sphere);
    TMap<FVector, FLandingSite> FirstAtEdge;
    float BestWeight = .85f; // at least 15% contribution from neighboring terrain on each side
    bool Found = false;
    for (auto* Chunk : Chunks)
    {
        const FProcMeshSection* Section = Chunk->GetProcMeshSection(0);
        if (!Section || !Section->bSectionVisible || !Section->bEnableCollision) continue;
        const auto& Indices = Section->ProcIndexBuffer;
        const auto& Vertices = Section->ProcVertexBuffer;
        for (int32 Tri = 0; Tri < Indices.Num(); Tri += 3)
            for (int32 Side = 0; Side < 3; ++Side)
            {
                const int32 I = Indices[Tri + Side], J = Indices[Tri + (Side + 1) % 3];
                if (!IsChunkEdge(I, J)) continue;
                const FVector A = Vertices[I].Position, B = Vertices[J].Position;
                const FVector C = Vertices[Indices[Tri + (Side + 2) % 3]].Position;
                const FVector Center = (A + B + C) / 3., Mid = (A + B) * .5;
                const FLandingSite Here{Chunk, Center, FVector::CrossProduct(C - A, B - A).GetSafeNormal(),
                    TerrainGroups::Sample(Planet, Center)};
                const FLandingSite* Other = FirstAtEdge.Find(Mid);
                if (!Other)
                {
                    FirstAtEdge.Add(Mid, Here);
                    continue;
                }
                const float Weight = FMath::Max(Other->Sample.DominantWeight, Here.Sample.DominantWeight);
                if (Other->Chunk != Chunk && Other->Sample.Family != Here.Sample.Family && Weight < BestWeight)
                {
                    Sites[0] = *Other;
                    Sites[1] = Here;
                    Found = true;
                    BestWeight = Weight;
                }
            }
    }
    return Found;
}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTerrainGroupLandingTest, "StarProject.Prototype.TerrainGroups.LandingContact",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FTerrainGroupLandingTest::RunTest(const FString&)
{
    FTestWorldWrapper Scene;
    if (!TestTrue(TEXT("Create an isolated physics world"), Scene.CreateTestWorld(EWorldType::Game))) return false;
    UWorld* World = Scene.GetTestWorld();
    World->bShouldSimulatePhysics = true;
    World->GetWorldSettings()->DefaultGameMode = AGameModeBase::StaticClass();
    if (!TestTrue(TEXT("Start isolated physics world"), Scene.BeginPlayInTestWorld())) return false;

    for (int32 P = 0; P < TerrainGroups::DemoPlanetCount; ++P)
    {
        auto* Sphere = World->SpawnActorDeferred<ATerrainGroupSphere>(
            ATerrainGroupSphere::StaticClass(), FTransform::Identity, nullptr, nullptr,
            ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
        if (!TestNotNull(TEXT("Spawn prototype sphere"), Sphere)) return false;
        Sphere->PlanetIndex = P;
        Sphere->FinishSpawning(FTransform::Identity);

        FLandingSite Sites[2];
        if (!TestTrue(FString::Printf(TEXT("Planet %d has mixed-family triangles across a chunk seam"), P),
            FindBlendedSeam(*Sphere, Sites))) return false;
        for (const FLandingSite& Site : Sites)
        {
            const FString Label = FString::Printf(TEXT("Planet %d / %s / %s"), P, *Site.Chunk->GetName(),
                TerrainGroups::FamilyName(Site.Sample.Family));
            const FVector Up = Site.Center.GetSafeNormal();
            FHitResult Hit;
            if (!TestTrue(Label + TEXT(" radial trace strikes its rendered triangle"),
                World->LineTraceSingleByChannel(Hit, Site.Center + Up * 400., Site.Center - Up * 400.,
                    ECC_Visibility, FCollisionQueryParams(SCENE_QUERY_STAT(TerrainGroupContact), true))
                && Hit.GetComponent() == Site.Chunk)) return false;
            const double TriangleError = FVector::Distance(Hit.ImpactPoint, Site.Center);
            TestTrue(Label + TEXT(" trace agrees with rendered centroid within 0.2 cm"), TriangleError < .2);

            // Apply a known load normal to this facet so a free sphere can settle even on a ridge.
            // The probe starts in mid-air; its final position and velocity come from the Chaos solver.
            constexpr double ProbeRadius = 12., SpawnHeight = 90.;
            AActor* Probe = World->SpawnActor<AActor>();
            if (!TestNotNull(TEXT("Spawn landing probe"), Probe)) return false;
            auto* Ball = NewObject<USphereComponent>(Probe);
            Probe->SetRootComponent(Ball);
            Ball->InitSphereRadius(ProbeRadius);
            Ball->SetCollisionProfileName(TEXT("PhysicsActor"));
            Ball->SetEnableGravity(false);
            Ball->SetWorldLocation(Site.Center + Site.Normal * SpawnHeight);
            Ball->RegisterComponent();
            Ball->SetSimulatePhysics(true);
            if (!TestTrue(Label + TEXT(" probe is simulating"), Ball->IsSimulatingPhysics())) return false;
            for (int32 Step = 0; Step < 150; ++Step)
            {
                Ball->AddForce(-Site.Normal * 500., NAME_None, true); // cm/s²
                Scene.TickTestWorld(1.f / 60.f);
            }
            const FVector Offset = Ball->GetComponentLocation() - Site.Center;
            const double Clearance = FVector::DotProduct(Offset, Site.Normal);
            const double Speed = Ball->GetPhysicsLinearVelocity().Length();
            TestTrue(Label + TEXT(" lands one radius above the rendered triangle"),
                FMath::Abs(Clearance - ProbeRadius) < 2. && FVector::VectorPlaneProject(Offset, Site.Normal).Size() < ProbeRadius);
            TestTrue(Label + TEXT(" probe settles under sustained load"), Speed < 5.);
            AddInfo(FString::Printf(TEXT("%s: dominant weight %.3f, trace error %.4f cm, settled clearance %.3f cm, speed %.3f cm/s"),
                *Label, Site.Sample.DominantWeight, TriangleError, Clearance, Speed));
            Probe->Destroy();
        }
        Sphere->Destroy();
    }
    return true;
}
#endif
