#include "TerrainGroupSphere.h"
#include "TerrainGroups.h"
#include "Materials/MaterialInterface.h"
#include "ProceduralMeshComponent.h"
#include "UObject/ConstructorHelpers.h"

namespace
{
struct FFaceAxes { FIntVector Normal, U, V; };
const FFaceAxes CubeFaces[] = {
    {{1,0,0}, {0,1,0}, {0,0,1}}, {{-1,0,0}, {0,-1,0}, {0,0,1}},
    {{0,1,0}, {-1,0,0}, {0,0,1}}, {{0,-1,0}, {1,0,0}, {0,0,1}},
    {{0,0,1}, {1,0,0}, {0,1,0}}, {{0,0,-1}, {1,0,0}, {0,-1,0}}
};
}

ATerrainGroupSphere::ATerrainGroupSphere()
{
    SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("BodyOrigin")));
    static ConstructorHelpers::FObjectFinder<UMaterialInterface> Material(TEXT("/Game/Prototype/M_TerrainGroupSurface"));
    for (int32 Face = 0; Face < UE_ARRAY_COUNT(CubeFaces); ++Face)
    {
        auto* Mesh = CreateDefaultSubobject<UProceduralMeshComponent>(*FString::Printf(TEXT("Face%d"), Face));
        Mesh->SetupAttachment(RootComponent);
        Mesh->SetCollisionProfileName(TEXT("BlockAll"));
        Mesh->bUseComplexAsSimpleCollision = true;
        Mesh->bUseAsyncCooking = false;
        Mesh->SetCanEverAffectNavigation(false);
        if (Material.Succeeded()) Mesh->SetMaterial(0, Material.Object);
        Faces.Add(Mesh);
    }
}

void ATerrainGroupSphere::OnConstruction(const FTransform& Transform)
{
    Super::OnConstruction(Transform);
    RebuildSurface();
}

TerrainAdaptiveMesh::FMesh ATerrainGroupSphere::BuildExhibitMesh(int32 BodyIndex, int32 Levels)
{
    const auto& Planet = TerrainGroups::DemoPlanet(FMath::Clamp(BodyIndex, 0, TerrainGroups::DemoPlanetCount - 1));
    TArray<TerrainAdaptiveMesh::FPatch> Patches;
    constexpr int32 HalfSpan = CellsPerFace * TerrainAdaptiveMesh::CellSpan / 2;
    for (const FFaceAxes& Face : CubeFaces)
    {
        const FIntVector Origin = (Face.Normal - Face.U - Face.V) * HalfSpan;
        Patches.Add({Origin, Face.U, Face.V, {CellsPerFace, CellsPerFace}});
    }
    const auto Sample = [&Planet](FIntVector Point)
    {
        const FVector Direction = FVector(Point).GetSafeNormal();
        const auto S = TerrainGroups::Sample(Planet, Direction);
        return TerrainAdaptiveMesh::FSample{Direction * (Planet.RadiusCm + S.HeightCm), S.HeightCm, S.Color};
    };
    // 0.96 cm on the 120 m exhibit and 1.28 cm on the 160 m exhibit.
    const double ToleranceCm = Planet.RadiusCm * .00008;
    return TerrainAdaptiveMesh::Build(Patches, Sample, Levels, ToleranceCm, 4. * ToleranceCm);
}

void ATerrainGroupSphere::RebuildSurface()
{
    const auto Mesh = BuildExhibitMesh(PlanetIndex, RefinementLevels);
    for (int32 Face = 0; Face < Faces.Num(); ++Face)
        TerrainAdaptiveMesh::CreateSection(Mesh, Face, *Faces[Face]);
}
