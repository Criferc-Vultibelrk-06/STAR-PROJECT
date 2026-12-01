#pragma once

#include "CoreMinimal.h"

// Along-rim breakup of a tableland scarp: a long meander, faceted buttresses, and gullies that bite
// deepest into the caprock, shallow tier by tier, and fade across the talus as chutes. The
// terrain profile (Prototype/TerrainGroups.cpp) and the material preview
// (Preview/VolcanicMaterialPreview.cpp) share this file unchanged, so the preview shows exactly
// what the terrain does.
//
// The offset depends on the position along the rim and on how far out the point is. Across each
// cliff it is constant, so cliff heights and runs keep their authored values and bench heights
// stay level, as flow units are. It changes only across benches, which widen where a gully cuts
// the tier above back further than the tier below, and across the talus and apron, where it fades.
namespace ScarpBreakup
{
    // Outward distances from the rim, metres: the last cliff foot, the talus foot, the apron end,
    // and where each bench starts and ends (top bench first).
    struct FScarp
    {
        double CliffFoot = 0., TalusEnd = 0., End = 0.;
        int32 Benches = 0;
        double BenchStart[3] = {}, BenchEnd[3] = {};
    };

    inline double Hash(int32 Seed, int32 Index)
    {
        uint32 H = uint32(Seed) * 0x9E3779B1u ^ uint32(Index) * 0x85EBCA77u;
        H ^= H >> 15; H *= 0x2C1B3C6Du; H ^= H >> 12; H *= 0x297A2D39u; H ^= H >> 15;
        return H / 4294967295.;
    }

    inline double Smooth(double A, double B, double X)
    {
        const double T = FMath::Clamp((X - A) / (B - A), 0., 1.);
        return T * T * (3. - 2. * T);
    }

    // Value noise in [-1, 1], periodic over U in [0, 1) with Cells cells. Smooth noise curves;
    // Faceted noise is piecewise linear, giving flat faces that meet at sharp edges.
    inline double Periodic(double U, int32 Cells, int32 Seed, bool bFaceted = false)
    {
        const double X = U * Cells;
        const int32 I = FMath::FloorToInt(X);
        const double F = X - I, T = bFaceted ? F : F * F * (3. - 2. * F);
        const auto Value = [&](int32 K) { return 2. * Hash(Seed, ((K % Cells) + Cells) % Cells) - 1.; };
        return FMath::Lerp(Value(I), Value(I + 1), T);
    }

    // Gully depth that remains at an outward distance: 1 on the caprock, stepping down across each
    // bench to .3 below the lowest cliff, then fading across the talus and upper apron.
    inline double GullyReach(const FScarp& Scarp, double Distance)
    {
        double Reach = 1.;
        const double Step = .7 / FMath::Max(1, Scarp.Benches);
        for (int32 B = 0; B < Scarp.Benches; ++B)
        {
            const double Width = Scarp.BenchEnd[B] - Scarp.BenchStart[B];
            Reach -= Step * Smooth(Scarp.BenchStart[B] + .2 * Width, Scarp.BenchEnd[B] - .2 * Width, Distance);
        }
        return Reach * (1. - Smooth(Scarp.CliffFoot, Scarp.TalusEnd + .5 * (Scarp.End - Scarp.TalusEnd), Distance));
    }

    // Metres to add to the outward distance before evaluating the section. Positive moves the scarp
    // back into the table. Along is the position along the rim in metres, periodic over Perimeter.
    inline double Offset(double Along, double Perimeter, int32 Seed, const FScarp& Scarp, double Distance)
    {
        if (Perimeter <= 1. || Scarp.CliffFoot <= 0.)
            return 0.;
        const double U = FMath::Frac(Along / Perimeter);
        const double Band = Scarp.CliffFoot;
        // A smooth meander about 350 m long, scaled to the scarp band, and faceted buttresses like the
        // edges of jointed columns: two irregular octaves about 22 m and 47 m apart, standing out
        // 4-9 m (about a third of their spacing) whatever the size of the scarp.
        const double Meander = .08 * Band * Periodic(U, FMath::Max(3, FMath::RoundToInt(Perimeter / 350.)), Seed);
        const double Relief = FMath::Clamp(.025 * Band, 4., 9.);
        const double Buttress = Relief * (.65 * Periodic(U, FMath::Max(6, FMath::RoundToInt(Perimeter / 22.)), Seed + 1, true)
            + .35 * Periodic(U, FMath::Max(4, FMath::RoundToInt(Perimeter / 47.)), Seed + 6, true));
        // One gully site per ~150 m of rim; under half are cut, 12-72 m wide and 5-35% of the band
        // deep, with small gullies far more common than large ones. Each is V-shaped in plan.
        double Gully = 0.;
        const int32 Sites = FMath::Max(3, FMath::RoundToInt(Perimeter / 150.));
        for (int32 K = 0; K < Sites; ++K)
        {
            if (Hash(Seed + 2, K) > .45)
                continue;
            const double Centre = (K + .1 + .8 * Hash(Seed + 3, K)) / Sites;
            double Gap = U - Centre;
            Gap = (Gap - FMath::RoundToDouble(Gap)) * Perimeter;
            const double Size = Hash(Seed + 5, K);
            const double Width = 6. + 24. * Size * Hash(Seed + 4, K) + 6. * Size;
            Gully += (.05 + .3 * Size * Size) * Band * FMath::Pow(FMath::Max(0., 1. - FMath::Abs(Gap) / Width), 1.4);
        }
        // Across a bench the gully offset falls by its depth times the per-bench step in GullyReach,
        // over the middle 60% of the bench. Cap the depth so that fall stays under .4 of the bench
        // width, which keeps every bench surface descending outward.
        if (Scarp.Benches > 0)
        {
            double Narrowest = TNumericLimits<double>::Max();
            for (int32 B = 0; B < Scarp.Benches; ++B)
                Narrowest = FMath::Min(Narrowest, Scarp.BenchEnd[B] - Scarp.BenchStart[B]);
            Gully = FMath::Min(Gully, .4 * Narrowest / (.7 / Scarp.Benches));
        }
        // The meander moves the whole scarp and talus. Buttresses stop at the cliff foot, fading over
        // half the talus so the scree below stays smooth while the foot line stays jagged.
        const double TalusRun = Scarp.TalusEnd - Scarp.CliffFoot;
        const double Whole = 1. - Smooth(Scarp.TalusEnd, Scarp.End, Distance);
        const double Cliffs = 1. - Smooth(Scarp.CliffFoot, Scarp.CliffFoot + .5 * TalusRun, Distance);
        return Meander * Whole + Buttress * Cliffs + Gully * GullyReach(Scarp, Distance);
    }
}
