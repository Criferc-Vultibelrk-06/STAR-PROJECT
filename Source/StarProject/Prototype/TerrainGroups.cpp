#include "TerrainGroups.h"

#include "Containers/StaticArray.h"
#include "Math/RandomStream.h"

namespace TerrainGroups
{
    namespace
    {
        struct FLandform
        {
            const TCHAR* Name;
            FLinearColor Color;
            double WidthFraction, ReliefFraction; // fractions of the demo sphere's radius
        };

        const FLandform Catalog[] = {
            {TEXT("Folded ridges"), FLinearColor(.31f, .19f, .12f), .42, .065},
            {TEXT("Dunes"), FLinearColor(.69f, .43f, .16f), .33, .033},
            {TEXT("Impact basins"), FLinearColor(.22f, .28f, .35f), .20, .070}
        };
        static_assert(UE_ARRAY_COUNT(Catalog) == FamilyCount);

        double Profile(const FRegion& Region, const FVector3d& Direction, double RadiusCm)
        {
            const double U = FVector3d::DotProduct(Direction, Region.Across) * RadiusCm / Region.WidthCm;
            const double V = FVector3d::DotProduct(Direction, Region.Along) * RadiusCm / Region.WidthCm;
            switch (Region.Family)
            {
            case EFamily::FoldedRidges:
            {
                const double Phase = 2. * UE_DOUBLE_PI * U + Region.Shape * FMath::Sin(2.5 * V);
                const double Crest = .5 + .5 * FMath::Cos(Phase);
                return Crest * Crest * Crest - .25;
            }
            case EFamily::Dunes:
            {
                const double Phase = 2. * UE_DOUBLE_PI * U + .35 * FMath::Sin(2. * V);
                return .70 * FMath::Sin(Phase) - .19 * Region.Shape * FMath::Sin(2. * Phase);
            }
            case EFamily::ImpactBasins:
            {
                const double R2 = U * U + Region.Shape * V * V;
                const double Rim = R2 - 1.;
                return -.98 * FMath::Exp(-1.8 * R2) + .65 * FMath::Exp(-4. * Rim * Rim);
            }
            default:
                checkNoEntry();
                return 0.;
            }
        }

        // C1 transition from zero to full influence as one site overtakes another.
        constexpr double BlendDotWidth = .065;
        double PairWeight(double DotDifference)
        {
            const double T = FMath::Clamp(.5 + DotDifference / (2. * BlendDotWidth), 0., 1.);
            return T * T * (3. - 2. * T);
        }
    }

    const TCHAR* FamilyName(EFamily Family)
    {
        const int32 Index = static_cast<int32>(Family);
        return Index < FamilyCount ? Catalog[Index].Name : TEXT("Unknown");
    }

    bool BuildPlanet(const FRecipe& Recipe, FPlanet& Out)
    {
        if (!FMath::IsFinite(Recipe.RadiusCm) || Recipe.RadiusCm <= 0.)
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
            const double Twist = Random.FRand() * 2. * UE_DOUBLE_PI;
            Region.Across = FMath::Cos(Twist) * Tangent + FMath::Sin(Twist) * Bitangent;
            Region.Along = FVector3d::CrossProduct(Region.Center, Region.Across);
            Region.Family = Choices[I];
            const FLandform& Form = Catalog[static_cast<int32>(Region.Family)];
            Region.WidthCm = Recipe.RadiusCm * Form.WidthFraction * (.84 + .32 * Random.FRand());
            Region.ReliefCm = Recipe.RadiusCm * Form.ReliefFraction * (.78 + .44 * Random.FRand());
            Region.Shape = .75 + .5 * Random.FRand();
        }
        return true;
    }

    const FPlanet& DemoPlanet(int32 Index)
    {
        static const auto Planets = []
        {
            const FRecipe Recipes[] = {
                {1403, 12000., {5., 0., 3.}},
                {9551, 16000., {2., 6., 0.}}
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
        double Total = 0., Height = 0., Maximum = 0.;
        FLinearColor Color = FLinearColor::Transparent;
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
            const double Value = Profile(Region, Direction, Planet.RadiusCm);
            Height += Weight * Region.ReliefCm * Value;
            Color += Catalog[static_cast<int32>(Region.Family)].Color * float(Weight * (.85 + .16 * Value));
            Total += Weight;
            Maximum = FMath::Max(Maximum, Weight);
        }
        Color *= float(1. / Total);
        Color.A = 1.f;
        return {Height / Total, Color, Planet.Regions[Closest].Family, Closest, float(Maximum / Total)};
    }
}
