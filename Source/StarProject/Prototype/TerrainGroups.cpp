#include "TerrainGroups.h"

#include "Containers/StaticArray.h"
#include "Math/RandomStream.h"

namespace TerrainGroups
{
    namespace
    {
        struct FVariantDefinition
        {
            EVariant Variant;
            const TCHAR* Name;
            double NominalSizeMeters, TransitionMultiple, DepthOverDiameter;
            double Share; // fraction of the family's sites
        };

        struct FFamilyDefinition
        {
            const TCHAR* Name;
            int32 Order;
            double SizeVariation;
            int32 VariantCount;
            FVariantDefinition Variants[3];
        };

        // A volcanic size is authored in metres; an impact size is a multiple of
        // the target body's simple-to-complex transition diameter.
        // Variant shares are cumulative in listed order: plateaus keep the first half
        // of the draw, and former mesa draws above .8 become buttes.
        const FFamilyDefinition Catalog[] = {
            {TEXT("Volcanic tablelands"), 0, .17, 3, {
                {EVariant::Plateau, TEXT("Plateau"), 9000., 0., 0., .5},
                {EVariant::Mesa, TEXT("Mesa"), 3950., 0., 0., .3},
                {EVariant::Butte, TEXT("Butte"), 2000., 0., 0., .2}}},
            {TEXT("Impact structures"), 1, .12, 2, {
                {EVariant::SimpleCrater, TEXT("Simple crater"), 0., .52, .20, .5},
                {EVariant::ComplexCrater, TEXT("Complex crater"), 0., 1.45, .075, .5}}}
        };
        static_assert(UE_ARRAY_COUNT(Catalog) == FamilyCount);

        struct FBodyStyle
        {
            FLinearColor Rock, Cover, Ejecta;
            double ScarpMultiplier, ApronMeters, TransitionDiameterMeters;
            // Scarp section: cliff and talus angles, the share of the relief buried under
            // talus, corner rounding as a fraction of the tier height, and bench width
            // relative to the tier above it.
            double CliffDegrees, TalusDegrees, TalusShare, Rounding, BenchScale;
            // Exposed-rock weight on flat crowns, on the open plain, on talus, and the floor
            // across the whole cliff-and-bench band (so benches narrower than a sample still
            // read as part of the rock face).
            double CrownRock, PlainRock, TalusRock, ScarpRock;
        };

        // Meridian: older wind-worn basalt under ochre dust, rounded benches and long aprons.
        // Cinder: young, almost airless flows; sharp black rock over red scoria, short coarse talus.
        const FBodyStyle Styles[] = {
            {{.15f,.115f,.09f}, {.61f,.365f,.15f}, {.35f,.32f,.285f}, 1.6, 680., 13000.,
                70., 33., .36, .28, 1.15, .05, .10, .50, .75},
            {{.063f,.052f,.06f}, {.37f,.095f,.044f}, {.185f,.142f,.14f}, 1., 320., 8000.,
                82., 35., .20, .04, .80, .62, .18, .85, .90}
        };

        double Smooth(double Start, double End, double X)
        {
            const double T = FMath::Clamp((X - Start) / (End - Start), 0., 1.);
            return T * T * (3. - 2. * T);
        }

        double SmoothSlope(double Start, double End, double X)
        {
            const double T = (X - Start) / (End - Start);
            return T <= 0. || T >= 1. ? 0. : 6. * T * (1. - T) / (End - Start);
        }

        struct FProfile
        {
            double HeightMeters;
            double Excavation; // fraction of the underlying older surface removed
            FMaterialWeights Materials;
            double Coverage = 1.; // local volcanic material across its authored apron
        };

        double TanDegrees(double Degrees) { return FMath::Tan(FMath::DegreesToRadians(Degrees)); }

        // Height against outward distance from a table rim, in metres. The section is a
        // piecewise-linear cliff, bench, talus and apron profile whose corners are rounded
        // by a box filter of the given half-width, so height and slope stay continuous.
        struct FScarpSection
        {
            static constexpr int32 MaxPoints = 14;
            double Top = 0.;
            double At[MaxPoints], SlopeAfter[MaxPoints], Round[MaxPoints];
            int32 Count = 0;
            // Outward distance of the last cliff foot, and the narrowest bench and cliff run.
            double CliffFoot = 0., NarrowestBench = TNumericLimits<double>::Max(), NarrowestCliff = TNumericLimits<double>::Max();

            void Add(double X, double Slope, double Rounding)
            {
                check(Count < MaxPoints);
                At[Count] = X;
                SlopeAfter[Count] = Slope;
                Round[Count] = Rounding;
                ++Count;
            }

            // Keep each rounded corner inside half of its neighbouring segments.
            void Finish()
            {
                for (int32 I = 0; I < Count; ++I)
                {
                    double Room = TNumericLimits<double>::Max();
                    if (I > 0) Room = FMath::Min(Room, At[I] - At[I - 1]);
                    if (I + 1 < Count) Room = FMath::Min(Room, At[I + 1] - At[I]);
                    Round[I] = FMath::Clamp(Round[I], .05, .45 * Room);
                }
            }

            double Height(double Distance, double& Gradient) const
            {
                double H = Top, Previous = 0.;
                Gradient = 0.;
                for (int32 I = 0; I < Count; ++I)
                {
                    const double Change = SlopeAfter[I] - Previous;
                    Previous = SlopeAfter[I];
                    const double T = Distance - At[I], W = Round[I];
                    if (T <= -W) continue;
                    if (T >= W) { H += Change * T; Gradient += Change; }
                    else { H += Change * (T + W) * (T + W) / (4. * W); Gradient += Change * (T + W) / (2. * W); }
                }
                return H;
            }
        };

        double VariantBenchScale(EVariant Variant)
        {
            return Variant == EVariant::Butte ? .55 : Variant == EVariant::Plateau ? 1.2 : 1.;
        }

        // The tiers come from the seed alone, so a matched site keeps the same number of
        // flow units, tier proportions and outline on both bodies.
        FScarpSection BuildSection(int32 Seed, const FBodyStyle& Style, double Relief, EVariant Variant)
        {
            FRandomStream Random(Seed ^ 0x2f6b1d35);
            const int32 Benches = Random.FRand() < .45f ? 3 : 2;
            double TierShare[4], BenchShare[3], ShareTotal = 0.;
            for (int32 I = 0; I < 4; ++I)
            {
                TierShare[I] = (.8 + .4 * Random.FRand()) * (I == 0 ? 1.25 : 1.); // thicker caprock
                if (I <= Benches) ShareTotal += TierShare[I];
            }
            for (double& Share : BenchShare)
                Share = .7 + .6 * Random.FRand();

            const double BenchDip = TanDegrees(3.);
            const double Cliff = TanDegrees(Style.CliffDegrees), Talus = TanDegrees(Style.TalusDegrees);
            const double Buried = Relief * Style.TalusShare;
            const double Exposed = Relief - Buried;
            const double Apron = Style.ApronMeters * (Variant == EVariant::Butte ? .6 : 1.);
            FScarpSection Section;
            Section.Top = Relief;
            // Bench widths follow the tier above them; the bench dip is taken out of the cliffs.
            double Tier[4], Bench[3], Dip = 0.;
            for (int32 I = 0; I <= Benches; ++I)
                Tier[I] = Exposed * TierShare[I] / ShareTotal;
            for (int32 I = 0; I < Benches; ++I)
            {
                Bench[I] = Tier[I] * BenchShare[I] * Style.BenchScale * VariantBenchScale(Variant);
                Dip += Bench[I] * BenchDip;
            }
            const double CliffScale = FMath::Max(.2, (Exposed - Dip) / Exposed);
            double X = 0.;
            for (int32 I = 0; I <= Benches; ++I)
            {
                const double Height = Tier[I] * CliffScale;
                Section.Add(X, -Cliff, Style.Rounding * Height); // rim or bench edge
                X += Height / Cliff;
                Section.NarrowestCliff = FMath::Min(Section.NarrowestCliff, Height / Cliff);
                if (I < Benches)
                {
                    Section.Add(X, -BenchDip, .5 * Style.Rounding * Height); // cliff foot onto a bench
                    X += Bench[I];
                    Section.NarrowestBench = FMath::Min(Section.NarrowestBench, Bench[I]);
                }
                else
                    Section.Add(X, -Talus, .02 * Height + .5); // keep the cliff-to-talus break sharp
            }
            Section.CliffFoot = X;
            const double TalusRun = .75 * Buried / Talus;
            X += TalusRun;
            Section.Add(X, -.25 * Buried / Apron, .15 * TalusRun);
            X += Apron;
            Section.Add(X, 0., .45 * Apron);
            Section.Finish();
            return Section;
        }

        // A star-shaped rim with seeded harmonics and up to two embayments (eroded re-entrants).
        struct FOutline
        {
            double CenterX = 0., CenterY = 0., Radius = 1.;
            double Amplitude[6] = {}, Phase[6] = {};
            double NotchAngle[2] = {}, NotchDepth[2] = {}, NotchWidth[2] = {1., 1.};

            FOutline(FRandomStream& Random, double InX, double InY, double InRadius, double Irregularity, int32 Notches)
                : CenterX(InX), CenterY(InY), Radius(InRadius)
            {
                for (int32 K = 0; K < 6; ++K)
                {
                    Amplitude[K] = Irregularity * (.45 + .55 * Random.FRand()) / FMath::Pow(K + 2., 1.1);
                    Phase[K] = Random.FRand() * 2. * UE_DOUBLE_PI;
                }
                for (int32 N = 0; N < 2; ++N)
                {
                    NotchAngle[N] = Random.FRand() * 2. * UE_DOUBLE_PI;
                    NotchDepth[N] = N < Notches ? .16 + .16 * Random.FRand() : 0.;
                    NotchWidth[N] = .16 + .14 * Random.FRand();
                }
            }

            // Approximate outward distance from the rim in metres (negative inside).
            double Distance(double X, double Y, double& AngleOut) const
            {
                const double DX = X - CenterX, DY = Y - CenterY;
                const double Rho = FMath::Sqrt(DX * DX + DY * DY);
                const double Angle = FMath::Atan2(DY, DX);
                AngleOut = Angle;
                double Scale = 1., Derivative = 0.;
                for (int32 K = 0; K < 6; ++K)
                {
                    const double M = K + 2.;
                    Scale += Amplitude[K] * FMath::Cos(M * Angle + Phase[K]);
                    Derivative -= Amplitude[K] * M * FMath::Sin(M * Angle + Phase[K]);
                }
                for (int32 N = 0; N < 2; ++N)
                {
                    if (NotchDepth[N] <= 0.) continue;
                    const double Offset = FMath::UnwindRadians(Angle - NotchAngle[N]) / NotchWidth[N];
                    const double Bump = NotchDepth[N] * FMath::Exp(-Offset * Offset);
                    Scale -= Bump;
                    Derivative += Bump * 2. * Offset / NotchWidth[N];
                }
                const double Rim = Radius * FMath::Max(.35, Scale);
                const double RimSlope = Scale > .35 ? Radius * Derivative : 0.;
                // The rim-slope correction matters near the rim; never let it grow toward the centre.
                const double Stretch = RimSlope / FMath::Max(Rho, Rim);
                return (Rho - Rim) / FMath::Sqrt(1. + Stretch * Stretch);
            }
        };

        struct FLandform
        {
            double Height = 0., Gradient = 0., Relief = 1.;
            double Band = 0.; // 1 across the cliff-and-bench band, 0 on crowns, talus and plain
            double Coverage = 0.;
        };

        void Union(FLandform& Into, const FLandform& Other)
        {
            if (Other.Height > Into.Height)
                Into = Other;
        }

        FLandform Table(const FOutline& Outline, const FScarpSection& Section, double X, double Y, double& Angle)
        {
            FLandform Result;
            const double Distance = Outline.Distance(X, Y, Angle);
            Result.Relief = Section.Top;
            Result.Height = Section.Height(Distance, Result.Gradient);
            // The final two profile breakpoints bound the talus toe and end of the
            // apron. Blend over that horizontal distance, independent of relief.
            Result.Coverage = 1. - Smooth(Section.At[Section.Count-2],Section.At[Section.Count-1],Distance);
            Result.Band = Smooth(-Section.Round[0] - 1., 0., Distance)
                * (1. - Smooth(Section.CliffFoot - 6., Section.CliffFoot + 6., Distance));
            return Result;
        }

        FMaterialWeights TablelandMaterials(const FLandform& Form, const FBodyStyle& Style)
        {
            const double Degrees = FMath::RadiansToDegrees(FMath::Atan(FMath::Abs(Form.Gradient)));
            const double OnTalus = Smooth(14., 30., Degrees), OnCliff = Smooth(38., 55., Degrees);
            const double Slope = OnTalus * Style.TalusRock + OnCliff * (1. - Style.TalusRock);
            const double Flat = FMath::Lerp(Style.PlainRock, Style.CrownRock, Smooth(.85, .97, Form.Height / Form.Relief));
            double Rock = FMath::Max(Slope, Flat * (1. - OnTalus));
            Rock = FMath::Clamp(FMath::Lerp(Rock, FMath::Max(Rock, Style.ScarpRock), Form.Band), 0., 1.);
            return {Rock, 1. - Rock, 0.};
        }

        // The plateau table's centre along the strike axis, in half site sizes.
        constexpr double PlateauCenter = -.25;

        // Every table in a site, with its outline and section. A plateau carries its own table
        // plus a detached mesa and a butte in front of its scarp; other variants carry one table.
        struct FTables
        {
            int32 Count = 0;
            TOptional<FOutline> Outline[3];
            FScarpSection Section[3];
        };

        FTables BuildTables(const FRegion& Region, const FBodyStyle& Style)
        {
            const double Half = .5 * Region.SizeMeters;
            const double Relief = Region.ReliefMeters;
            const double ButteRadius = FMath::Clamp(.31 * Relief, 50., 300.); // a 100-600 m top
            FRandomStream Random(Region.Seed ^ 0x6c8e9cf5);
            FTables Tables;
            const auto Add = [&](double X, double Y, double Radius, double Irregularity, int32 Notches, int32 Seed, EVariant Variant)
            {
                Tables.Outline[Tables.Count].Emplace(Random, X, Y, Radius, Irregularity, Notches);
                Tables.Section[Tables.Count] = BuildSection(Seed, Style, Relief, Variant);
                ++Tables.Count;
            };
            if (Region.Variant == EVariant::Plateau)
            {
                // The table sits behind the site centre with its stepped scarp facing +U and two
                // canyon embayments. The detached mesa and butte are remnants of the same flow stack.
                Add(PlateauCenter * Half, 0., .5 * Half, .24, 2, Region.Seed, EVariant::Plateau);
                Add(.62 * Half, -.25 * Half, .085 * Half, .22, 1, Region.Seed + 1, EVariant::Mesa);
                Add(.6 * Half, .4 * Half, ButteRadius, .1, 0, Region.Seed + 2, EVariant::Butte);
            }
            else if (Region.Variant == EVariant::Butte)
                Add(0., 0., ButteRadius, .1, 0, Region.Seed, EVariant::Butte);
            else
                Add(0., 0., .4 * Half, .22, 2, Region.Seed, EVariant::Mesa);
            return Tables;
        }

        FProfile Tableland(const FRegion& Region, const FBodyStyle& Style, const FTables& Tables, double U, double V)
        {
            // Local metres: U and V are 1 at half the site size, along the strike axes.
            const double Half = .5 * Region.SizeMeters;
            const double X = U * Half, Y = V * Region.Aspect * Half;
            double Angle;
            FLandform Form = Table(*Tables.Outline[0], Tables.Section[0], X, Y, Angle);
            if (Region.Variant == EVariant::Plateau)
            {
                // Behind the scarp the plateau grades down as a dip slope instead of a cliff.
                const double Relief = Region.ReliefMeters, Back = .3 * Half;
                const double Distance = Tables.Outline[0]->Distance(X, Y, Angle);
                const double BackHeight = Relief * (1. - Smooth(-.6 * Back, .4 * Back, Distance));
                const double BackGradient = -Relief * SmoothSlope(-.6 * Back, .4 * Back, Distance);
                const double Front = Smooth(-.25, .45, FMath::Cos(Angle));
                Form.Height = Front * Form.Height + (1. - Front) * BackHeight;
                Form.Gradient = Front * Form.Gradient + (1. - Front) * BackGradient;
                Form.Band *= Front;
                Form.Coverage = FMath::Lerp(BackHeight/Relief,Form.Coverage,Front);
            }
            for (int32 I = 1; I < Tables.Count; ++I)
                Union(Form, Table(*Tables.Outline[I], Tables.Section[I], X, Y, Angle));
            return {Form.Height, 0., TablelandMaterials(Form, Style), Form.Coverage};
        }

        FProfile Impact(const FRegion& Region, double U, double V)
        {
            const double R = FMath::Sqrt(U * U + V * V * Region.Aspect);
            double ExcavationProfile = 1. - Smooth(0., 1., R);
            if (Region.Variant == EVariant::ComplexCrater)
            {
                // Broad flat floor, two terraced walls, and a central rebound peak.
                ExcavationProfile = 1. - .55 * Smooth(.48, .65, R) - .45 * Smooth(.75, .99, R)
                    - .60 * (1. - Smooth(.04, .31, R));
            }
            const double Rim = (1. - Smooth(.02, .23, FMath::Abs(R - 1.)));
            const double Blanket = Smooth(.85, 1.12, R) * (1. - Smooth(1.12, 2.5, R));
            const double Height = -Region.ReliefMeters * ExcavationProfile
                + Region.SizeMeters * (.04 * Rim + .009 * Blanket);
            const double Ejecta = .94 * FMath::Max(Rim, Blanket);
            const double Rock = (1. - Ejecta) * (.70 - .49 * Smooth(.9, 1.2, R));
            return {Height, 1. - Smooth(.78, 1.03, R), {Rock, 1. - Rock - Ejecta, Ejecta}};
        }

        // C1 transition from zero to full influence as one site overtakes another.
        constexpr double BlendDotWidth = .065;
        double PairWeight(double DotDifference)
        {
            return Smooth(-BlendDotWidth, BlendDotWidth, DotDifference);
        }
    }

    FVolcanicSampler MakeVolcanicSampler(const FRegion& Region, EBody Body, bool bIncludeRemnants)
    {
        const FBodyStyle& Style = Styles[static_cast<int32>(Body)];
        FTables Tables = BuildTables(Region, Style);
        // Explicit field records place the mesa and butte separately. The region
        // sampler on the spherical exhibits still uses the complete authored group.
        if (!bIncludeRemnants) Tables.Count = 1;
        return [Region, Body, Tables = MoveTemp(Tables)](FVector2D Offset, FMaterialWeights& Materials, double& OutCoverage)
        {
            const FVector2D UV = Offset * (2. / Region.SizeMeters);
            const auto Profile = Tableland(Region, Styles[static_cast<int32>(Body)], Tables, UV.X, UV.Y);
            Materials = Profile.Materials;
            OutCoverage = Profile.Coverage;
            return Profile.HeightMeters;
        };
    }

    const TCHAR* FamilyName(EFamily Family)
    {
        const int32 Index = static_cast<int32>(Family);
        return Index < FamilyCount ? Catalog[Index].Name : TEXT("Unknown");
    }

    const TCHAR* VariantName(EVariant Variant)
    {
        for (const FFamilyDefinition& Family : Catalog)
            for (int32 V = 0; V < Family.VariantCount; ++V)
                if (Family.Variants[V].Variant == Variant)
                    return Family.Variants[V].Name;
        return TEXT("Unknown");
    }

    bool BuildPlanet(const FRecipe& Recipe, FPlanet& Out)
    {
        if (!FMath::IsFinite(Recipe.RadiusCm) || Recipe.RadiusCm <= 0. ||
            static_cast<int32>(Recipe.Body) >= UE_ARRAY_COUNT(Styles))
            return false;
        double Total = 0.;
        for (double Weight : Recipe.FamilyWeights)
        {
            if (!FMath::IsFinite(Weight) || Weight < 0.)
                return false;
            Total += Weight;
        }
        if (Total <= 0. || !FMath::IsFinite(Total))
            return false;

        FRandomStream Random(Recipe.Seed);
        // Stratify the family choices to give small samples representative counts,
        // then shuffle the assignments so that latitude does not sort the terrain.
        EFamily Choices[RegionCount];
        int32 FamilyIndex = 0;
        double UpperBound = Recipe.FamilyWeights[0];
        for (int32 I = 0; I < RegionCount; ++I)
        {
            const double Target = ((I + .5) / RegionCount) * Total;
            while (FamilyIndex + 1 < FamilyCount && Target >= UpperBound)
                UpperBound += Recipe.FamilyWeights[++FamilyIndex];
            Choices[I] = static_cast<EFamily>(FamilyIndex);
        }
        for (int32 I = RegionCount - 1; I > 0; --I)
            Swap(Choices[I], Choices[Random.RandRange(0, I)]);

        const double Longitude = Random.FRand() * 2. * UE_DOUBLE_PI;
        const FQuat4d Tilt(FVector3d::XAxisVector, Random.FRand() * 2. * UE_DOUBLE_PI);
        constexpr double GoldenAngle = 2.399963229728653;
        Out.RadiusCm = Recipe.RadiusCm;
        Out.Body = Recipe.Body;
        const FBodyStyle& Style = Styles[static_cast<int32>(Recipe.Body)];
        for (int32 I = 0; I < RegionCount; ++I)
        {
            // Jitter a Fibonacci sphere without clustering or introducing a polar singularity.
            const double Z = 1. - 2. * (I + .4 + .2 * Random.FRand()) / RegionCount;
            const double A = Longitude + I * GoldenAngle + .12 * (Random.FRand() - .5);
            const double XY = FMath::Sqrt(1. - Z * Z);
            FRegion& Region = Out.Regions[I];
            Region.Center = Tilt.RotateVector(FVector3d(XY * FMath::Cos(A), XY * FMath::Sin(A), Z));
            FVector3d Tangent, Bitangent;
            Region.Center.FindBestAxisVectors(Tangent, Bitangent);
            Region.Seed = static_cast<int32>(Random.GetUnsignedInt());
            FRandomStream Detail(Region.Seed);
            Region.StrikeRadians = Detail.FRand() * 2. * UE_DOUBLE_PI;
            Region.Across = FMath::Cos(Region.StrikeRadians) * Tangent + FMath::Sin(Region.StrikeRadians) * Bitangent;
            Region.Along = FVector3d::CrossProduct(Region.Center, Region.Across);
            Region.Family = Choices[I];
            const FFamilyDefinition& Family = Catalog[static_cast<int32>(Region.Family)];
            const double Draw = Detail.FRand();
            const FVariantDefinition* Pick = &Family.Variants[Family.VariantCount - 1];
            double Cumulative = 0.;
            for (int32 V = 0; V < Family.VariantCount; ++V)
                if (Draw < (Cumulative += Family.Variants[V].Share))
                {
                    Pick = &Family.Variants[V];
                    break;
                }
            const FVariantDefinition& Entry = *Pick;
            Region.Variant = Entry.Variant;
            Region.Order = Family.Order;
            const double NominalSize = Entry.NominalSizeMeters + Entry.TransitionMultiple * Style.TransitionDiameterMeters;
            Region.SizeMeters = NominalSize * (1. - Family.SizeVariation + 2. * Family.SizeVariation * Detail.FRand());
            if (Region.Family == EFamily::VolcanicTableland)
                Region.ReliefMeters = (155. + 162. * Detail.FRand()) * Style.ScarpMultiplier;
            else
                Region.ReliefMeters = Region.SizeMeters * Entry.DepthOverDiameter;
            Region.Aspect = 1. + .22 * Detail.FRand();
            // Keep each family's topology legible on the low-resolution exhibit. This scale is
            // uniform in all three dimensions of each feature, not a scale for the actual planet.
            Region.DemoCmPerMeter = .61 * Recipe.RadiusCm / NominalSize;
        }
        return true;
    }

    FScarpExtent ScarpExtent(const FRegion& Region, EBody Body)
    {
        FScarpExtent Extent;
        if (Region.Family != EFamily::VolcanicTableland || static_cast<int32>(Body) >= UE_ARRAY_COUNT(Styles))
            return Extent;
        const FTables Tables = BuildTables(Region, Styles[static_cast<int32>(Body)]);
        Extent.NarrowestBenchMeters = Extent.NarrowestCliffRunMeters = TNumericLimits<double>::Max();
        for (int32 I = 0; I < Tables.Count; ++I)
        {
            const FScarpSection& Section = Tables.Section[I];
            Extent.NarrowestBenchMeters = FMath::Min(Extent.NarrowestBenchMeters, Section.NarrowestBench);
            Extent.NarrowestCliffRunMeters = FMath::Min(Extent.NarrowestCliffRunMeters, Section.NarrowestCliff);
            Extent.ScarpBandMeters = FMath::Max(Extent.ScarpBandMeters, Section.CliffFoot);
        }
        return Extent;
    }

    const FPlanet& DemoPlanet(int32 Index)
    {
        static const auto Planets = []
        {
            const FRecipe Recipes[] = {
                {1403, 12000., {5., 3.}, EBody::Meridian},
                {1403, 16000., {6., 2.}, EBody::Cinder}
            };
            TStaticArray<FPlanet, DemoPlanetCount> Result;
            static_assert(UE_ARRAY_COUNT(Recipes) == DemoPlanetCount);
            for (int32 I = 0; I < DemoPlanetCount; ++I)
                verify(BuildPlanet(Recipes[I], Result[I]));
            return Result;
        }();
        check(Index >= 0 && Index < DemoPlanetCount);
        return Planets[Index];
    }

    FSample Sample(const FPlanet& Planet, const FVector3d& BodyDirection)
    {
        const FVector3d Direction = BodyDirection.GetSafeNormal(UE_DOUBLE_SMALL_NUMBER, FVector3d::ZAxisVector);
        double Dots[RegionCount];
        int32 Closest = 0;
        for (int32 I = 0; I < RegionCount; ++I)
        {
            Dots[I] = FVector3d::DotProduct(Direction, Planet.Regions[I].Center);
            if (Dots[I] > Dots[Closest])
                Closest = I;
        }
        const FBodyStyle& Style = Styles[static_cast<int32>(Planet.Body)];
        double Total = 0., BedrockHeight = 0., ImpactHeight = 0., Excavation = 0., Maximum = 0.;
        FMaterialWeights Materials{};
        for (int32 I = 0; I < RegionCount; ++I)
        {
            if (Dots[Closest] - Dots[I] >= BlendDotWidth)
                continue; // a competitor already forces this product to zero
            // Product over every competitor, including the third site at a junction.
            // A closest site's product is positive, including at exact ties.
            double Weight = 1.;
            for (int32 J = 0; J < RegionCount; ++J)
                if (J != I && Dots[I] - Dots[J] < BlendDotWidth)
                    Weight *= PairWeight(Dots[I] - Dots[J]);
            const FRegion& Region = Planet.Regions[I];
            const double ToLocal = 2. * Planet.RadiusCm / (Region.SizeMeters * Region.DemoCmPerMeter);
            const double U = ToLocal * FVector3d::DotProduct(Direction, Region.Across);
            const double V = ToLocal * FVector3d::DotProduct(Direction, Region.Along);
            const bool bImpact = Region.Order == 1;
            const FProfile Profile = bImpact ? Impact(Region, U, V) : Tableland(Region, Style, BuildTables(Region, Style), U, V);
            const double Contribution = Weight * Profile.HeightMeters * Region.DemoCmPerMeter;
            if (bImpact)
            {
                ImpactHeight += Contribution;
                Excavation += Weight * Profile.Excavation;
            }
            else
                BedrockHeight += Contribution;
            Materials.ExposedRock += Weight * Profile.Materials.ExposedRock;
            Materials.SurfaceCover += Weight * Profile.Materials.SurfaceCover;
            Materials.Ejecta += Weight * Profile.Materials.Ejecta;
            Total += Weight;
            Maximum = FMath::Max(Maximum, Weight);
        }
        Materials.ExposedRock /= Total;
        Materials.SurfaceCover /= Total;
        Materials.Ejecta /= Total;
        FLinearColor Color = Style.Rock * float(Materials.ExposedRock) + Style.Cover * float(Materials.SurfaceCover)
            + Style.Ejecta * float(Materials.Ejecta);
        // Vertex alpha drives opaque material roughness. Cinder's exposed young flows are glossier.
        const double RockRoughness = Planet.Body == EBody::Meridian ? .78 : .38;
        Color.A = float(RockRoughness * Materials.ExposedRock + .92 * Materials.SurfaceCover + .84 * Materials.Ejecta);
        // Younger craters replace bedrock inside their bowls and add rim/ejecta on the older surface.
        const double Height = (BedrockHeight * (1. - Excavation / Total) + ImpactHeight) / Total;
        const FRegion& Chief = Planet.Regions[Closest];
        return {Height, Color, Chief.Family, Closest, float(Maximum / Total), Chief.Variant, Materials};
    }
}
