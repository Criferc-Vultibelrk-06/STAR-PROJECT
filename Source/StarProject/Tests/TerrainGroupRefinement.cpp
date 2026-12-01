#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "../Prototype/TerrainAdaptiveMesh.h"
#include "../Prototype/TerrainGroupSphere.h"
#include "../Prototype/TerrainGroups.h"
#include "GameFramework/GameModeBase.h"
#include "GameFramework/WorldSettings.h"
#include "ProceduralMeshComponent.h"
#include "Tests/AutomationCommon.h"

namespace TerrainRefinementTests
{
using namespace TerrainAdaptiveMesh;

struct FEdgeUse
{
    int32 From = INDEX_NONE, Face = INDEX_NONE, Triangle = INDEX_NONE;
    uint8 Depth = 0, Count = 0;
};

struct FContactPair
{
    FEdgeUse Side[2];
};

bool AuditEdges(const FMesh& Mesh, FAutomationTestBase& Test, FContactPair (&Probes)[2])
{
    TMap<FIntPoint, FEdgeUse> Uses;
    int32 MixedDepth = 0, MixedFace = 0, MixedBoth = 0, Invalid = 0;
    for (int32 F = 0; F < Mesh.Sections.Num(); ++F)
    {
        const FSection& Section = Mesh.Sections[F];
        for (int32 T = 0; T < Section.Indices.Num(); T += 3)
            for (int32 K = 0; K < 3; ++K)
            {
                const int32 A = Section.Indices[T+K], B = Section.Indices[T+(K+1)%3];
                FEdgeUse& Edge = Uses.FindOrAdd(FIntPoint(FMath::Min(A,B), FMath::Max(A,B)));
                const uint8 Depth = Section.TriangleDepths[T/3];
                if (Edge.Count++ == 0)
                {
                    Edge.From = A;
                    Edge.Face = F;
                    Edge.Depth = Depth;
                    Edge.Triangle = T;
                }
                else
                {
                    const bool DiffFace = Edge.Face != F, DiffDepth = Edge.Depth != Depth;
                    MixedFace += DiffFace;
                    MixedDepth += DiffDepth;
                    MixedBoth += DiffFace && DiffDepth;
                    Invalid += Edge.Count != 2 || Edge.From != B || A == B;
                    FContactPair& Probe = Probes[DiffFace ? 1 : 0];
                    if (DiffDepth && Probe.Side[0].Face == INDEX_NONE)
                    {
                        Probe.Side[0] = Edge;
                        Probe.Side[1] = {A, F, T, Depth, 1};
                    }
                }
            }
    }
    for (const auto& Pair : Uses)
        Invalid += Pair.Value.Count != 2;
    Test.AddInfo(FString::Printf(TEXT("Indexed globe: %d edges, %d face seams, %d LOD seams, %d simultaneous face/LOD edges, %d incidence/winding failures"),
        Uses.Num(), MixedFace, MixedDepth, MixedBoth, Invalid));
    return Invalid == 0 && MixedBoth > 0 && MixedDepth > MixedBoth;
}

bool TraceLodSeams(const FMesh& Mesh, const FContactPair (&Pairs)[2], FAutomationTestBase& Test)
{
    FTestWorldWrapper Scene;
    if (!Scene.CreateTestWorld(EWorldType::Game)) return false;
    UWorld* World = Scene.GetTestWorld();
    World->bShouldSimulatePhysics = true;
    World->GetWorldSettings()->DefaultGameMode = AGameModeBase::StaticClass();
    if (!Scene.BeginPlayInTestWorld()) return false;
    TMap<int32, UProceduralMeshComponent*> Faces;
    for (const FContactPair& Pair : Pairs)
    {
        double MaxError = 0.;
        for (const FEdgeUse& Side : Pair.Side)
        {
            UProceduralMeshComponent*& Face = Faces.FindOrAdd(Side.Face);
            if (!Face)
            {
                AActor* Owner = World->SpawnActor<AActor>();
                Face = NewObject<UProceduralMeshComponent>(Owner);
                Owner->SetRootComponent(Face);
                Face->SetCollisionProfileName(TEXT("BlockAll"));
                Face->bUseComplexAsSimpleCollision = true;
                Face->bUseAsyncCooking = false;
                Face->RegisterComponent();
                CreateSection(Mesh, Side.Face, *Face);
            }
            const FSection& Section = Mesh.Sections[Side.Face];
            FVector Center = FVector::ZeroVector;
            for (int32 K = 0; K < 3; ++K)
                Center += Mesh.Vertices[Section.Indices[Side.Triangle+K]].Sample.Position / 3.;
            FHitResult Hit;
            const FVector Offset = Center.GetSafeNormal() * 100.;
            if (!World->LineTraceSingleByChannel(Hit, Center + Offset, Center - Offset, ECC_Visibility,
                FCollisionQueryParams(SCENE_QUERY_STAT(AdaptiveLodContact), true)) || Hit.GetComponent() != Face)
                return false;
            MaxError = FMath::Max(MaxError, FVector::Dist(Center, Hit.ImpactPoint));
        }
        Test.AddInfo(FString::Printf(TEXT("Cinder face %d LOD %d -> face %d LOD %d: maximum Chaos-to-facet distance %.5f cm"),
            Pair.Side[0].Face, Pair.Side[0].Depth, Pair.Side[1].Face, Pair.Side[1].Depth, MaxError));
        if (MaxError > .2) return false;
    }
    return true;
}

// Fixed site 0 and its rim lie on the +Y cube face. Find the visible triangle hit
// by a radial ray. Testing containment on the cube's tangent plane avoids assuming
// a particular triangle diagonal or the layout of stitched transition fans.
double RenderedRadius(const FMesh& Mesh, const FVector& Ray)
{
    constexpr int32 N = ATerrainGroupSphere::CellsPerFace;
    if (Ray.Y != Ray.GetAbsMax()) return 0.;
    const FVector2d UV(-Ray.X/Ray.Y, Ray.Z/Ray.Y);
    const int32 X = FMath::Clamp(FMath::FloorToInt((1. + UV.X)*(.5*N)), 0, N-1);
    const int32 Y = FMath::Clamp(FMath::FloorToInt((1. + UV.Y)*(.5*N)), 0, N-1);
    const FSection& Face = Mesh.Sections[2];
    const int32 Cell = X + Y*N;
    for (int32 T = Face.CellStarts[Cell]; T < Face.CellStarts[Cell+1]; T += 3)
    {
        FVector Pos[3];
        FVector2d Plane[3];
        for (int32 K = 0; K < 3; ++K)
        {
            Pos[K] = Mesh.Vertices[Face.Indices[T+K]].Sample.Position;
            Plane[K] = FVector2d(-Pos[K].X/Pos[K].Y, Pos[K].Z/Pos[K].Y);
        }
        bool Inside = true;
        for (int32 K = 0; K < 3; ++K)
            Inside &= FVector2d::CrossProduct(Plane[(K+1)%3] - Plane[K], UV - Plane[K]) <= 1.e-12;
        if (Inside)
        {
            const FVector Normal = FVector::CrossProduct(Pos[1] - Pos[0], Pos[2] - Pos[0]);
            return Normal.Dot(Pos[0]) / Normal.Dot(Ray);
        }
    }
    return 0.;
}

// Bisect the decreasing half-relief crossing on each fixed azimuth. Bracketing
// only isolated scarp points keeps a neighbour's impact bowl out of this measurement.
double ContourAngle(double Lo, double Hi, TFunctionRef<double(double)> Residual)
{
    if (Residual(Lo) <= 0. || Residual(Hi) >= 0.) return -1.;
    for (int32 I = 0; I < 25; ++I)
    {
        const double Mid = .5*(Lo+Hi);
        if (Residual(Mid) > 0.) Lo = Mid;
        else Hi = Mid;
    }
    return .5*(Lo+Hi);
}

int32 TriangleCount(const FMesh& Mesh)
{
    int32 Count = 0;
    for (const FSection& S : Mesh.Sections) Count += S.Indices.Num()/3;
    return Count;
}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTerrainGroupRefinementTest, "StarProject.Prototype.TerrainGroups.AdaptiveSeams",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FTerrainGroupRefinementTest::RunTest(const FString&)
{
    using namespace TerrainRefinementTests;
    const auto& Planet = TerrainGroups::DemoPlanet(1);
    const auto& Site = Planet.Regions[0];
    const FMesh Coarse = ATerrainGroupSphere::BuildExhibitMesh(1, 0);
    const FMesh Fine = ATerrainGroupSphere::BuildExhibitMesh(1, 2);
    FContactPair Pairs[2];
    if (!TestTrue(TEXT("No open or misoriented triangle edges at any face or LOD join"), AuditEdges(Fine, *this, Pairs)))
        return false;
    TestTrue(TEXT("Chaos meets both facets of same-face and cross-face mixed-LOD edges within 0.2 cm"),
        TraceLodSeams(Fine, Pairs, *this));
    const int32 Baseline = TriangleCount(Coarse), Refined = TriangleCount(Fine);
    TestEqual(TEXT("Unrefined control retains 96x96 cells on six faces"), Baseline, 6*96*96*2);
    TestTrue(TEXT("Local refinement costs fewer triangles than uniformly refining twice"),
        Refined > Baseline && Refined < Baseline*16);
    AddInfo(FString::Printf(TEXT("Triangles on Cinder: coarse %d, adaptive %d, uniform 384 control %d"),
        Baseline, Refined, Baseline*16));

    const double HalfWidth = .5 * Site.SizeMeters * Site.DemoCmPerMeter / Planet.RadiusCm;
    const double TargetRadius = Planet.RadiusCm + .5 * Site.ReliefMeters * Site.DemoCmPerMeter;
    double SumSquared[2] = {}, Worst[2] = {}, WorstBearing = 0.;
    constexpr int32 BearingCount = 360;
    int32 Valid = 0;
    for (int32 I = 0; I < BearingCount; ++I)
    {
        const double Angle = FMath::DegreesToRadians(double(I));
        const FVector Tangent = Site.Across * FMath::Cos(Angle) + Site.Along * FMath::Sin(Angle);
        const auto Dir = [&](double Arc) { return Site.Center * FMath::Cos(Arc) + Tangent * FMath::Sin(Arc); };
        const auto Reference = [&](double Arc)
        {
            return TerrainGroups::Sample(Planet, Dir(Arc)).HeightCm + Planet.RadiusCm - TargetRadius;
        };
        const double Lo = 0., Hi = 1.30*HalfWidth;
        const double Exact = ContourAngle(Lo, Hi, Reference);
        if (Exact < 0.) continue;
        const auto S = TerrainGroups::Sample(Planet, Dir(Exact));
        if (S.RegionIndex != 0 || S.DominantWeight < .9) continue;
        ++Valid;
        const FMesh* Surfaces[] = {&Coarse, &Fine};
        for (int32 L = 0; L < 2; ++L)
        {
            const auto Projected = [&](double Arc) { return RenderedRadius(*Surfaces[L], Dir(Arc)) - TargetRadius; };
            const double At = ContourAngle(Lo, Hi, Projected);
            if (At < 0.)
            {
                AddError(FString::Printf(TEXT("Missing rendered half-relief crossing on mesh %d at bearing %d"), L, I));
                return false;
            }
            const double ErrorCm = FMath::Abs(At - Exact) * Planet.RadiusCm;
            SumSquared[L] += ErrorCm * ErrorCm;
            if (ErrorCm > Worst[L])
            {
                Worst[L] = ErrorCm;
                if (L == 0) WorstBearing = I;
            }
        }
    }
    if (!TestTrue(TEXT("At least a quadrant of isolated Cinder scarp is measured"), Valid >= 90)) return false;
    const double CoarseRms = FMath::Sqrt(SumSquared[0]/Valid), FineRms = FMath::Sqrt(SumSquared[1]/Valid);
    AddInfo(FString::Printf(TEXT("Cinder site 0 +Y face half-relief contour, %d of %d matched bearings: coarse RMS %.4f cm, max %.4f cm at %.0f degrees from Across toward Along; refined RMS %.4f cm, max %.4f cm"),
        Valid, BearingCount, CoarseRms, Worst[0], WorstBearing, FineRms, Worst[1]));
    TestTrue(TEXT("Adaptive triangles at least halve RMS contour error on identical bearings"), FineRms < .5 * CoarseRms);

    TMap<FIntVector, const FVertex*> FineVertices;
    for (const FVertex& Vertex : Fine.Vertices) FineVertices.Add(Vertex.Point, &Vertex);
    TerrainGroups::FPlanet RepeatPlanet;
    if (!TestTrue(TEXT("Regenerate the Cinder seed independently"),
        TerrainGroups::BuildPlanet({1403, 16000., {6., 2.}, TerrainGroups::EBody::Cinder}, RepeatPlanet)))
        return false;
    bool Match = true;
    int32 ChangedRegionIds = 0;
    TSet<int32> ObservedRegions;
    for (const FVertex& V : Coarse.Vertices)
    {
        const FVertex* const* Other = FineVertices.Find(V.Point);
        Match &= Other && (*Other)->Sample.Position == V.Sample.Position && (*Other)->Sample.Color == V.Sample.Color;
        if (Other)
        {
            const auto Original = TerrainGroups::Sample(Planet, V.Sample.Position);
            const auto Regenerated = TerrainGroups::Sample(RepeatPlanet, (*Other)->Sample.Position);
            ChangedRegionIds += Original.RegionIndex != Regenerated.RegionIndex || Original.Family != Regenerated.Family;
            ObservedRegions.Add(Original.RegionIndex);
        }
    }
    AddInfo(FString::Printf(TEXT("Seed 1403, Cinder coarse/refined: %d shared directions, %d distinct region IDs, %d ID/family changes"),
        Coarse.Vertices.Num(), ObservedRegions.Num(), ChangedRegionIds));
    TestTrue(TEXT("Every shared sample retains its body-space relief and region color exactly"), Match);
    TestTrue(TEXT("All region IDs and families repeat across levels and independent seed generation"),
        ChangedRegionIds == 0 && ObservedRegions.Num() == TerrainGroups::RegionCount);
    return true;
}
#endif
