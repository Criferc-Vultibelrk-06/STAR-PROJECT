#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "../Prototype/TerrainGroups.h"

namespace
{
    using namespace TerrainGroups;

    // Select an actual boundary of the generated spherical Voronoi cells. The
    // rest of the sites must be sufficiently distant to isolate this pair/triple.
    bool IsIsolatedBoundary(const FPlanet& P, const FVector3d& N, int32 A, int32 B, int32 C = INDEX_NONE)
    {
        const double Score = FVector3d::DotProduct(N, P.Regions[A].Center);
        for (int32 I = 0; I < RegionCount; ++I)
            if (I != A && I != B && I != C && FVector3d::DotProduct(N, P.Regions[I].Center) >= Score - .08)
                return false;
        return true;
    }

    bool CheckBoundary(const FPlanet& P, const FVector3d& N, TConstArrayView<int32> Sites)
    {
        const FSample At = Sample(P, N);
        if (FMath::Abs(At.DominantWeight - 1. / Sites.Num()) > 1.e-5)
            return false;
        for (int32 I : Sites)
        {
            const FSample Side = Sample(P, N + 1.e-7 * P.Regions[I].Center);
            if (Side.RegionIndex != I || FMath::Abs(Side.HeightCm - At.HeightCm) > .02 ||
                !Side.Color.Equals(At.Color, 1.e-5f))
                return false;
        }
        return true;
    }
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTerrainGroupSampling, "StarProject.Prototype.TerrainGroups.Sampling",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FTerrainGroupSampling::RunTest(const FString&)
{
    using namespace TerrainGroups;
    const FRecipe Recipe = {731, 10000., {1., 0., 3.}};
    FPlanet A, Repeat, Other;
    FRecipe DifferentSeed = Recipe;
    ++DifferentSeed.Seed;
    if (!TestTrue(TEXT("Valid recipes generate three atlases"), BuildPlanet(Recipe, A) &&
        BuildPlanet(Recipe, Repeat) && BuildPlanet(DifferentSeed, Other)))
        return false;
    const FVector3d Probe(1., -.37, .61);
    const FSample First = Sample(A, Probe);
    const FSample Again = Sample(Repeat, Probe);
    TestTrue(TEXT("Repeat seed reproduces the terrain and classification"),
        First.HeightCm == Again.HeightCm && First.Color == Again.Color && First.RegionIndex == Again.RegionIndex);
    TestTrue(TEXT("Changing only the seed changes regions and sampled relief"),
        !A.Regions[0].Center.Equals(Other.Regions[0].Center, .001) &&
        FMath::Abs(First.HeightCm - Sample(Other, Probe).HeightCm) > .1);
    TestFalse(TEXT("A recipe with no eligible terrain is rejected"), BuildPlanet({731, 10000., {}}, A));
    TestTrue(TEXT("Rejected recipe leaves prior atlas usable"), Sample(A, Probe).HeightCm == First.HeightCm);

    const int32 ExpectedCounts[DemoPlanetCount][FamilyCount] = {{15, 0, 9}, {6, 18, 0}};
    for (int32 Index = 0; Index < DemoPlanetCount; ++Index)
    {
        const FPlanet& P = DemoPlanet(Index);
        int32 Counts[FamilyCount] = {};
        const FRegion* FirstRidge = nullptr;
        bool bRidgeVariants = false, bSiteProfiles = true;
        for (const FRegion& Region : P.Regions)
        {
            ++Counts[static_cast<int32>(Region.Family)];
            const FSample Site = Sample(P, Region.Center);
            bSiteProfiles &= Site.Family == Region.Family && Site.DominantWeight == 1.f;
            // The center is a crest, a dune zero crossing, or a bowl floor, respectively.
            switch (Region.Family)
            {
            case EFamily::FoldedRidges:
                bSiteProfiles &= Site.HeightCm > .70 * Region.ReliefCm;
                if (FirstRidge)
                    bRidgeVariants |= FMath::Abs(FirstRidge->WidthCm - Region.WidthCm) > 1. &&
                        FMath::Abs(FirstRidge->Shape - Region.Shape) > .01;
                else
                    FirstRidge = &Region;
                break;
            case EFamily::Dunes:
                bSiteProfiles &= FMath::Abs(Site.HeightCm) < 1.e-6;
                break;
            case EFamily::ImpactBasins:
                bSiteProfiles &= Site.HeightCm < -.90 * Region.ReliefCm;
                break;
            default:
                bSiteProfiles = false;
            }
        }
        for (int32 F = 0; F < FamilyCount; ++F)
            TestEqual(FString::Printf(TEXT("Sphere %d site count for %s"), Index, FamilyName(static_cast<EFamily>(F))),
                Counts[F], ExpectedCounts[Index][F]);
        TestTrue(TEXT("Each family preserves its distinct profile at the region site"), bSiteProfiles);
        TestTrue(TEXT("Shared ridge family has shape and width variants within the sphere"), bRidgeVariants);

        bool bPair = false, bTriple = false;
        for (int32 I = 0; I < RegionCount; ++I)
            for (int32 J = I + 1; J < RegionCount; ++J)
            {
                if (P.Regions[I].Family == P.Regions[J].Family)
                    continue;
                const FVector3d& ICenter = P.Regions[I].Center;
                const FVector3d& JCenter = P.Regions[J].Center;
                const FVector3d Mid = (ICenter + JCenter).GetSafeNormal();
                if (!bPair && IsIsolatedBoundary(P, Mid, I, J))
                {
                    const int32 Pair[] = {I, J};
                    bPair = true;
                    TestTrue(TEXT("Different-family sides meet with equal contributions at their boundary"),
                        CheckBoundary(P, Mid, Pair));
                }
                for (int32 K = 0; K < RegionCount && !bTriple; ++K)
                {
                    if (K == I || K == J)
                        continue;
                    // A spherical circumcenter has equal dot product with all three sites.
                    FVector3d N = FVector3d::CrossProduct(JCenter - ICenter, P.Regions[K].Center - ICenter).GetSafeNormal();
                    if (FVector3d::DotProduct(N, ICenter) < 0.)
                        N = -N;
                    if (IsIsolatedBoundary(P, N, I, J, K))
                    {
                        const int32 Triple[] = {I, J, K};
                        bTriple = true;
                        TestTrue(TEXT("All three regions meet continuously at a common junction"),
                            CheckBoundary(P, N, Triple));
                    }
                }
            }
        TestTrue(TEXT("The generated planet supplied a two-way boundary and a triple junction"), bPair && bTriple);
        const FSample XFace = Sample(P, FVector3d(1., 1. - 1.e-7, .27));
        const FSample YFace = Sample(P, FVector3d(1. - 1.e-7, 1., .27));
        TestTrue(TEXT("Terrain and color agree when approaching a cube edge from neighboring faces"),
            FMath::Abs(XFace.HeightCm - YFace.HeightCm) < .02 && XFace.Color.Equals(YFace.Color, 1.e-5f));
    }
    return true;
}
#endif
