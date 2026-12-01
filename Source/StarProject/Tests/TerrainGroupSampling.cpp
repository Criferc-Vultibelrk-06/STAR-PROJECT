#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "../Prototype/TerrainGroups.h"
#include "../Prototype/TerrainGroupSphere.h"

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

    // Reads the first scarp met walking outward from Start along Direction, in metres,
    // on a copy of the planet where the site has no competitors.
    struct FScarpReading
    {
        double Crown = 0., TopHalfWidth = 0., MaxSlope = 0.;
        int32 Benches = 0;
        bool bTalusBreak = false;
    };

    FScarpReading ReadScarp(const FPlanet& P, const FRegion& Site, double StartFraction, double Direction)
    {
        const double MetersToRadians = Site.DemoCmPerMeter / P.RadiusCm;
        const auto Height = [&](double Meters)
        {
            const double X = Meters * MetersToRadians;
            const FVector3d N = FMath::Cos(X) * Site.Center + FMath::Sin(X) * Site.Across;
            return Sample(P, N).HeightCm / Site.DemoCmPerMeter;
        };
        constexpr double Step = 2.;
        const double Start = StartFraction * .5 * Site.SizeMeters;
        FScarpReading Read;
        Read.Crown = Height(Start);
        double Previous = Read.Crown, FlatRun = 0., TalusRun = 0.;
        bool bAfterCliff = false, bTopFound = false, bLeftCrown = false;
        for (double D = Step; D < .55 * Site.SizeMeters; D += Step)
        {
            const double H = Height(Start + Direction * D);
            const double Degrees = FMath::RadiansToDegrees(FMath::Atan((Previous - H) / Step));
            Previous = H;
            if (!bTopFound && H < .97 * Read.Crown)
            {
                Read.TopHalfWidth = D;
                bTopFound = true;
            }
            if (Degrees < -1. || (bLeftCrown && H < .02 * Read.Crown))
                break; // uphill onto another form, or down on the plain
            Read.MaxSlope = FMath::Max(Read.MaxSlope, Degrees);
            if (Degrees > 45.)
            {
                if (bAfterCliff && FlatRun >= 6.)
                    ++Read.Benches;
                bAfterCliff = bLeftCrown = true;
                FlatRun = TalusRun = 0.;
            }
            else if (bAfterCliff && Degrees < 12.)
                FlatRun += Step;
            else if (bAfterCliff && Degrees > 26. && Degrees < 40. && FlatRun == 0.)
            {
                TalusRun += Step;
                Read.bTalusBreak |= TalusRun >= 20.;
            }
        }
        return Read;
    }

    // Keep the actual feature record and move its competitors away when measuring
    // its authored section. Boundary tests below use the complete unmodified planet.
    bool CheckVariantShape(FPlanet P, int32 SiteIndex, FAutomationTestBase& Test)
    {
        const FRegion& Site = P.Regions[SiteIndex];
        for (int32 I = 0; I < RegionCount; ++I)
            if (I != SiteIndex)
                P.Regions[I].Center = -Site.Center;
        const auto Section = [&](double Fraction)
        {
            const double X = Fraction * .5 * Site.SizeMeters * Site.DemoCmPerMeter / P.RadiusCm;
            const FVector3d N = FMath::Sqrt(1. - X*X) * Site.Center + X * Site.Across;
            return Sample(P, N).HeightCm / Site.DemoCmPerMeter;
        };
        const double Center = Section(0.);
        if (Site.Family == EFamily::ImpactStructure)
        {
            const bool bRaisedRim = Section(1.) > .035 * Site.SizeMeters;
            const double Floor = Section(.38);
            return bRaisedRim && (Site.Variant == EVariant::SimpleCrater
                ? FMath::IsNearlyEqual(Center, -.20 * Site.SizeMeters, .001) && Floor > Center
                : Center > Floor + .50 * Site.ReliefMeters && Floor < -.95 * Site.ReliefMeters);
        }
        // A plateau's table sits behind the site centre (TerrainGroups.cpp, PlateauCenter).
        const bool bPlateau = Site.Variant == EVariant::Plateau;
        const double Origin = bPlateau ? -.25 : 0.;
        const FScarpReading Front = ReadScarp(P, Site, Origin, 1.);
        const bool bFlatCrown = FMath::IsNearlyEqual(Front.Crown, Site.ReliefMeters, .01)
            && FMath::IsNearlyEqual(Section(Origin), Section(Origin + .02), .01);
        bool bShape = bFlatCrown && Front.Benches >= 2 && Front.bTalusBreak && Front.MaxSlope > 60.;
        FString Extra;
        if (bPlateau)
        {
            const FScarpReading Back = ReadScarp(P, Site, Origin, -1.);
            bShape &= Back.MaxSlope < 30.;
            Extra = FString::Printf(TEXT(", graded back %.0f deg"), Back.MaxSlope);
        }
        else if (Site.Variant == EVariant::Butte)
        {
            bShape &= 2. * Front.TopHalfWidth < Site.ReliefMeters;
            Extra = FString::Printf(TEXT(", top %.0f m wide"), 2. * Front.TopHalfWidth);
        }
        if (!bShape)
            Test.AddError(FString::Printf(TEXT("%s site %d: crown %.1f of %.1f m, %d benches, talus break %d, steepest %.0f deg%s"),
                VariantName(Site.Variant), SiteIndex, Front.Crown, Site.ReliefMeters, Front.Benches,
                Front.bTalusBreak, Front.MaxSlope, *Extra));
        return bShape;
    }
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTerrainGroupSampling, "StarProject.Prototype.TerrainGroups.Sampling",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FTerrainGroupSampling::RunTest(const FString&)
{
    using namespace TerrainGroups;
    const FRecipe Recipe = {731, 10000., {1., 3.}, EBody::Meridian};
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
    for (int32 I = 0; I < RegionCount; ++I)
    {
        const FRegion& Site = A.Regions[I];
        const FRegion& Copy = Repeat.Regions[I];
        TestTrue(FString::Printf(TEXT("Repeat seed reproduces the placement, family and shape of site %d"), I),
            Site.Center == Copy.Center && Site.Seed == Copy.Seed && Site.Family == Copy.Family &&
            Site.Variant == Copy.Variant && Site.StrikeRadians == Copy.StrikeRadians &&
            Site.SizeMeters == Copy.SizeMeters && Site.ReliefMeters == Copy.ReliefMeters && Site.Aspect == Copy.Aspect);
    }
    TestTrue(TEXT("Changing only the seed changes regions and sampled relief"),
        !A.Regions[0].Center.Equals(Other.Regions[0].Center, .001) &&
        FMath::Abs(First.HeightCm - Sample(Other, Probe).HeightCm) > .1);
    TestFalse(TEXT("A recipe with no eligible terrain is rejected"), BuildPlanet({731, 10000., {}, EBody::Meridian}, A));
    TestTrue(TEXT("Rejected recipe leaves prior atlas usable"), Sample(A, Probe).HeightCm == First.HeightCm);

    FPlanet OnlyImpacts;
    if (!TestTrue(TEXT("A single eligible family is sufficient"),
        BuildPlanet({731, 10000., {0., 1.}, EBody::Cinder}, OnlyImpacts)))
        return false;
    bool bOnlyImpacts = true;
    for (const auto& Cell : OnlyImpacts.Regions)
        bOnlyImpacts &= Cell.Family == EFamily::ImpactStructure;
    TestTrue(TEXT("Zero-weight tablelands cannot appear"), bOnlyImpacts);

    const int32 ExpectedCounts[DemoPlanetCount][FamilyCount] = {{15, 9}, {18, 6}};
    for (int32 Index = 0; Index < DemoPlanetCount; ++Index)
    {
        const FPlanet& P = DemoPlanet(Index);
        int32 Counts[FamilyCount] = {};
        uint32 VariantMask = 0;
        bool bSiteProfiles = true;
        for (int32 I = 0; I < RegionCount; ++I)
        {
            const FRegion& Region = P.Regions[I];
            ++Counts[static_cast<int32>(Region.Family)];
            const FSample Site = Sample(P, Region.Center);
            bSiteProfiles &= Site.Family == Region.Family && Site.Variant == Region.Variant &&
                Site.DominantWeight == 1.f && CheckVariantShape(P, I, *this);
            VariantMask |= 1u << static_cast<uint8>(Region.Variant);
        }
        for (int32 F = 0; F < FamilyCount; ++F)
            TestEqual(FString::Printf(TEXT("Sphere %d site count for %s"), Index, FamilyName(static_cast<EFamily>(F))),
                Counts[F], ExpectedCounts[Index][F]);
        TestTrue(TEXT("Volcanic crowns and scarp benches, crater rims, bowls and peaks match their variants"), bSiteProfiles);
        TestEqual(TEXT("Every variant of each family is represented"), VariantMask, 31u);
        // What the surface sampler must keep on tableland scarps, against the exhibit's spacing.
        double Bench = TNumericLimits<double>::Max(), Cliff = Bench, Band = 0., Spacing = 0.;
        for (const FRegion& R : P.Regions)
            if (R.Family == EFamily::VolcanicTableland)
            {
                const FScarpExtent Extent = ScarpExtent(R, P.Body);
                Bench = FMath::Min(Bench, Extent.NarrowestBenchMeters);
                Cliff = FMath::Min(Cliff, Extent.NarrowestCliffRunMeters);
                Band = FMath::Max(Band, Extent.ScarpBandMeters);
                Spacing = FMath::Max(Spacing, 2. * P.RadiusCm / ATerrainGroupSphere::CellsPerFace / R.DemoCmPerMeter);
                TestTrue(TEXT("Scarp extents are positive"), Extent.NarrowestBenchMeters > 0. && Extent.NarrowestCliffRunMeters > 0.);
            }
        AddInfo(FString::Printf(TEXT("Sphere %d scarps: narrowest bench %.1f m, narrowest cliff run %.1f m, widest cliff band %.0f m; exhibit vertex spacing up to %.0f m at feature scale"),
            Index, Bench, Cliff, Band, Spacing));
        for (int32 I = 0; I < RegionCount; ++I)
        {
            const FRegion& R = P.Regions[I];
            if (R.Family == EFamily::VolcanicTableland)
                AddInfo(FString::Printf(TEXT("Sphere %d site %d %s: centre (%.9f, %.9f, %.9f), across (%.9f, %.9f, %.9f), size %.0f m, relief %.0f m"),
                    Index, I, VariantName(R.Variant), R.Center.X, R.Center.Y, R.Center.Z,
                    R.Across.X, R.Across.Y, R.Across.Z, R.SizeMeters, R.ReliefMeters));
        }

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
    const FPlanet& Meridian = DemoPlanet(0);
    const FPlanet& Cinder = DemoPlanet(1);
    bool bFoundSharedMesa = false;
    for (int32 I = 0; I < RegionCount; ++I)
    {
        const FRegion& M = Meridian.Regions[I];
        const FRegion& C = Cinder.Regions[I];
        if (M.Variant != EVariant::Mesa || C.Variant != EVariant::Mesa)
            continue;
        const FSample Old = Sample(Meridian, M.Center), Young = Sample(Cinder, C.Center);
        TestTrue(TEXT("Shared mesa retains seed, direction, strike, size and aspect"),
            M.Seed == C.Seed && M.Center == C.Center && M.StrikeRadians == C.StrikeRadians &&
            M.SizeMeters == C.SizeMeters && M.Aspect == C.Aspect);
        TestTrue(TEXT("Meridian's rounded mesa retains 1.6 times the physical crown relief"),
            FMath::IsNearlyEqual(Old.HeightCm / M.DemoCmPerMeter, 1.6 * Young.HeightCm / C.DemoCmPerMeter, .001));
        TestTrue(TEXT("The dust-covered Meridian crown is lighter and rougher than Cinder's young rock"),
            Old.Color.G > Young.Color.G + .1f && Old.Color.A > Young.Color.A + .1f);
        AddInfo(FString::Printf(TEXT("Matched mesa site %d, %s, direction (%.9f, %.9f, %.9f); size %.2f m; relief Meridian %.2f m, Cinder %.2f m."),
            I, VariantName(M.Variant), M.Center.X, M.Center.Y, M.Center.Z, M.SizeMeters, M.ReliefMeters, C.ReliefMeters));
        bFoundSharedMesa = true;
        break;
    }
    TestTrue(TEXT("A matched-site volcanic comparison exists"), bFoundSharedMesa);
    return true;
}
#endif
