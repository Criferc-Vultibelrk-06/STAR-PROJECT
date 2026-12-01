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

struct FSurfaceVertex
{
    FVector Position;
    FVector Normal = FVector::ZeroVector;
    FLinearColor Color;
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

void ATerrainGroupSphere::RebuildSurface()
{
    constexpr int32 Cells = CellsPerFace;
    constexpr int32 VerticesPerEdge = Cells + 1;
    const TerrainGroups::FPlanet& Planet = TerrainGroups::DemoPlanet(FMath::Clamp(PlanetIndex, 0, 1));
    TArray<int32> Indices;
    Indices.Reserve(Cells * Cells * 6);
    for (int32 Y = 0; Y < Cells; ++Y)
        for (int32 X = 0; X < Cells; ++X)
        {
            const int32 A = Y * VerticesPerEdge + X, B = A + 1, C = A + VerticesPerEdge;
            Indices.Append({A, C, B, B, C, C + 1});
        }

    // Integer cube coordinates identify shared vertices along edges and at three-face corners.
    // Compute area-weighted normals over *all* incident faces before splitting the mesh into chunks.
    TMap<FIntVector, int32> VertexByPoint;
    TArray<FSurfaceVertex> Surface;
    TArray<int32> FaceVertices[UE_ARRAY_COUNT(CubeFaces)];
    for (int32 Face = 0; Face < Faces.Num(); ++Face)
    {
        const FFaceAxes& Axes = CubeFaces[Face];
        TArray<int32>& Grid = FaceVertices[Face];
        Grid.Reserve(VerticesPerEdge * VerticesPerEdge);
        for (int32 Y = 0; Y <= Cells; ++Y)
            for (int32 X = 0; X <= Cells; ++X)
            {
                const FIntVector Point = Axes.Normal * Cells + Axes.U * (2 * X - Cells) + Axes.V * (2 * Y - Cells);
                if (const int32* Existing = VertexByPoint.Find(Point))
                {
                    Grid.Add(*Existing);
                    continue;
                }
                const FVector Direction = FVector(Point).GetSafeNormal();
                const TerrainGroups::FSample Sample = TerrainGroups::Sample(Planet, Direction);
                const int32 Index = Surface.Add({Direction * (Planet.RadiusCm + Sample.HeightCm), FVector::ZeroVector, Sample.Color});
                VertexByPoint.Add(Point, Index);
                Grid.Add(Index);
            }

        for (int32 K = 0; K < Indices.Num(); K += 3)
        {
            FSurfaceVertex& A = Surface[Grid[Indices[K]]];
            FSurfaceVertex& B = Surface[Grid[Indices[K + 1]]];
            FSurfaceVertex& C = Surface[Grid[Indices[K + 2]]];
            const FVector Normal = FVector::CrossProduct(C.Position - A.Position, B.Position - A.Position);
            A.Normal += Normal;
            B.Normal += Normal;
            C.Normal += Normal;
        }
    }

    for (int32 Face = 0; Face < Faces.Num(); ++Face)
    {
        TArray<FVector> Vertices, Normals;
        TArray<FLinearColor> Colors;
        for (const int32 Index : FaceVertices[Face])
        {
            const FSurfaceVertex& Vertex = Surface[Index];
            Vertices.Add(Vertex.Position);
            Normals.Add(Vertex.Normal.GetSafeNormal());
            Colors.Add(Vertex.Color);
        }
        Faces[Face]->CreateMeshSection_LinearColor(0, Vertices, Indices, Normals, {}, Colors, {}, true);
    }
}
