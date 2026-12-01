#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "../Prototype/TerrainGroups.h"
#include "../Prototype/TerrainGroupSphere.h"
#include "Components/CapsuleComponent.h"
#include "Components/SphereComponent.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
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

uint8 CubeFaceMask(const FVector& Position)
{
    const double Maximum = Position.GetAbsMax();
    uint8 Mask = 0;
    for (int32 Axis = 0; Axis < 3; ++Axis)
        if (FMath::IsNearlyEqual(FMath::Abs(Position[Axis]), Maximum, .001))
            Mask |= 1 << (2 * Axis + (Position[Axis] > 0.));
    return Mask;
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
        TArray<uint8> Masks;
        Masks.Reserve(Vertices.Num());
        for (const auto& Vertex : Vertices)
            Masks.Add(CubeFaceMask(Vertex.Position));
        for (int32 Tri = 0; Tri < Indices.Num(); Tri += 3)
            for (int32 Side = 0; Side < 3; ++Side)
            {
                const int32 I = Indices[Tri + Side], J = Indices[Tri + (Side + 1) % 3];
                const uint8 SharedFaces = Masks[I] & Masks[J];
                if ((SharedFaces & (SharedFaces - 1)) == 0) continue;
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
                if (Other->Chunk != Chunk && Other->Sample.Family != Here.Sample.Family && Weight < BestWeight
                    && Other->Normal.Dot(Other->Center.GetSafeNormal()) > .85
                    && Here.Normal.Dot(Here.Center.GetSafeNormal()) > .85)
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

bool WalkAcrossSeam(FTestWorldWrapper& Scene, const TerrainGroups::FPlanet& Planet,
    const FLandingSite (&Sites)[2], FAutomationTestBase& Test)
{
    // An ordinary CharacterMovement capsule walks from one triangle centroid to the
    // other with body-local gravity. After spawning, only movement input drives it.
    UWorld* World = Scene.GetTestWorld();
    const FVector Up = Sites[0].Center.GetSafeNormal();
    const FTransform Start(FRotationMatrix::MakeFromZX(Up, Sites[1].Center - Sites[0].Center).ToQuat(),
        Sites[0].Center + Up * 90.);
    auto* Walker = World->SpawnActorDeferred<ACharacter>(ACharacter::StaticClass(), Start,
        nullptr, nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
    if (!Test.TestNotNull(TEXT("Spawn walking capsule"), Walker)) return false;
    Walker->GetCapsuleComponent()->InitCapsuleSize(18.f, 54.f);
    UCharacterMovementComponent* Movement = Walker->GetCharacterMovement();
    Movement->bRunPhysicsWithNoController = true;
    Movement->MaxWalkSpeed = 150.f;
    Movement->SetGravityDirection(-Up);
    Walker->FinishSpawning(Start);
    for (int32 Frame = 0; Frame < 90; ++Frame) Scene.TickTestWorld(1.f / 60.f);

    const auto OnChunk = [&](const FLandingSite& Site)
    {
        return Movement->IsMovingOnGround() && Movement->CurrentFloor.IsWalkableFloor()
            && Movement->CurrentFloor.HitResult.GetComponent() == Site.Chunk;
    };
    const FVector StartLocation = Walker->GetActorLocation();
    const bool StartedOnFirst = OnChunk(Sites[0])
        && TerrainGroups::Sample(Planet, StartLocation).Family == Sites[0].Sample.Family;
    bool KeptContact = true, ArrivedOnSecond = false;
    int32 Steps = 0;
    for (; StartedOnFirst && Steps < 900; ++Steps)
    {
        const FVector Position = Walker->GetActorLocation(), Radial = Position.GetSafeNormal();
        const FVector ToGoal = FVector::VectorPlaneProject(Sites[1].Center - Position, Radial);
        if (ToGoal.Size() < 10. && OnChunk(Sites[1])
            && TerrainGroups::Sample(Planet, Position).Family == Sites[1].Sample.Family)
        {
            ArrivedOnSecond = true;
            break;
        }
        Movement->SetGravityDirection(-Radial);
        Walker->AddMovementInput(ToGoal.GetSafeNormal(), 1.f, true);
        Scene.TickTestWorld(1.f / 60.f);
        if (!OnChunk(Sites[0]) && !OnChunk(Sites[1]))
        {
            KeptContact = false;
            break;
        }
    }
    Test.AddInfo(FString::Printf(TEXT("Character walk %s -> %s: %.1f cm, %d input ticks, start support %d, continuous support %d, arrived %d"),
        *Sites[0].Chunk->GetName(), *Sites[1].Chunk->GetName(), FVector::Dist(StartLocation, Walker->GetActorLocation()),
        Steps, StartedOnFirst, KeptContact, ArrivedOnSecond));
    Walker->Destroy();
    return Test.TestTrue(TEXT("Character walks across the blended family and face boundary with continuous floor contact"),
        StartedOnFirst && KeptContact && ArrivedOnSecond);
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
        WalkAcrossSeam(Scene, TerrainGroups::DemoPlanet(P), Sites, *this);
        Sphere->Destroy();
    }
    return true;
}
#endif
