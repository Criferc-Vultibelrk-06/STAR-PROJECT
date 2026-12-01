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
        };

        struct FFamilyDefinition
        {
            const TCHAR* Name;
            int32 Order;
            double SizeVariation;
            FVariantDefinition Variants[2];
        };

        // A volcanic size is authored in metres; an impact size is a multiple of
        // the target body's simple-to-complex transition diameter.
        const FFamilyDefinition Catalog[] = {
            {TEXT("Volcanic tablelands"), 0, .17, {
                {EVariant::Plateau, TEXT("Plateau"), 9000., 0., 0.},
                {EVariant::Mesa, TEXT("Mesa"), 3950., 0., 0.}}},
            {TEXT("Impact structures"), 1, .12, {
                {EVariant::SimpleCrater, TEXT("Simple crater"), 0., .52, .20},
                {EVariant::ComplexCrater, TEXT("Complex crater"), 0., 1.45, .075}}}
        };
        static_assert(UE_ARRAY_COUNT(Catalog) == FamilyCount);

        struct FBodyStyle
        {
            FLinearColor Rock, Cover, Ejecta;
            double ScarpMultiplier, ApronMeters, EdgeSoftness, TransitionDiameterMeters;
        };

        // Meridian: wind-worn basalt and ochre dust. Cinder: young dark flows and red scoria.
        const FBodyStyle Styles[] = {
            {{.15f,.115f,.09f}, {.61f,.365f,.15f}, {.35f,.32f,.285f}, 1.6, 680., .10, 13000.},
            {{.063f,.052f,.06f}, {.37f,.095f,.044f}, {.185f,.142f,.14f}, 1., 320., .045, 8000.}
        };

        double Smooth(double Start, double End, double X)
        {
            const double T = FMath::Clamp((X - Start) / (End - Start), 0., 1.);
            return T * T * (3. - 2. * T);
        }

        struct FProfile
        {
            double HeightMeters;
            double Excavation; // fraction of the underlying older surface removed
            FMaterialWeights Materials;
        };

        FProfile Tableland(const FRegion& Region, const FBodyStyle& Style, double U, double V)
        {
            // A plateau has a broad crown with a single prominent fault scarp and a graded back.
            // A mesa carries the same stepped section around its isolated, narrower table.
            const bool bPlateau = Region.Variant == EVariant::Plateau;
            const double X = U / (bPlateau ? 1.18 : 1.);
            const double Y = V * Region.Aspect;
            const double R = FMath::Sqrt(FMath::Sqrt(X*X*X*X + Y*Y*Y*Y));
            const double Edge = Style.EdgeSoftness + (bPlateau ? .36 * (1. - Smooth(-.6, .15, U)) : 0.);
            const double Apron = 2. * Style.ApronMeters / Region.SizeMeters;
            const double Skirt = 1. - Smooth(.88, 1. + Apron, R);
            const double Bench = FMath::Min(42., .15 * Region.ReliefMeters);
            const double MainScarp = Region.ReliefMeters - 2. * Bench;
            const double Height = MainScarp * (.78 * (1. - Smooth(.88 - Edge, .88 + Edge, R)) + .22 * Skirt)
                + Bench * (1. - Smooth(.54 - Edge, .54 + Edge, R))
                + Bench * (1. - Smooth(.71 - Edge, .71 + Edge, R));
            const double Rock = .56 * (1. - Smooth(.55, .86, R)) + .92 * Smooth(.55, .86, R) * Skirt;
            return {Height, 0., {Rock, 1. - Rock, 0.}};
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

    double VolcanicHeightMeters(const FRegion& Region, EBody Body, FVector2D OffsetMeters,
        FMaterialWeights& OutMaterials)
    {
        const FVector2D UV = OffsetMeters * (2. / Region.SizeMeters);
        const FProfile Profile = Tableland(Region, Styles[static_cast<int32>(Body)], UV.X, UV.Y);
        OutMaterials = Profile.Materials;
        return Profile.HeightMeters;
    }

    const TCHAR* FamilyName(EFamily Family)
    {
        const int32 Index = static_cast<int32>(Family);
        return Index < FamilyCount ? Catalog[Index].Name : TEXT("Unknown");
    }

    const TCHAR* VariantName(EVariant Variant)
    {
        for (const FFamilyDefinition& Family : Catalog)
            for (const FVariantDefinition& Entry : Family.Variants)
                if (Entry.Variant == Variant)
                    return Entry.Name;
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
            const FVariantDefinition& Entry = Family.Variants[Detail.FRand() < .5f ? 0 : 1];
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
            const FProfile Profile = bImpact ? Impact(Region, U, V) : Tableland(Region, Style, U, V);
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
