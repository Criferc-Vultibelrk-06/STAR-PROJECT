#include "VolcanicMaterialPreview.h"
#include "Materials/MaterialInterface.h"
#include "ProceduralMeshComponent.h"
#include "Async/ParallelFor.h"
#include "../Prototype/ScarpBreakup.h"

namespace VolcanicMaterialPreview
{
    // The PR #6 body styles (Docs/TablelandArtPass.md) for the matched mesa's relief, with the
    // seeded tier shares fixed: two benches, a 1.25x caprock tier, and benches as wide as the tier above.
    struct FStyle
    {
        double Relief, CliffDegrees, TalusDegrees, TalusShare, Rounding, BenchScale, ApronMeters;
        double CrownRock, PlainRock, TalusRock, ScarpRock;
    };
    const FStyle Styles[] = {
        {434.08, 70., 33., .36, .28, 1.15, 680., .05, .10, .50, .75}, // Meridian
        {271.30, 82., 35., .20, .04, .80, 320., .62, .18, .85, .30}, // Cinder: scoria settles on benches
    };

    double Smooth(double A, double B, double X)
    {
        const double T = FMath::Clamp((X - A) / (B - A), 0., 1.);
        return T * T * (3. - 2. * T);
    }
    double TanDegrees(double D) { return FMath::Tan(FMath::DegreesToRadians(D)); }

    // Height against outward distance from the rim: a piecewise-linear section whose corners
    // are box-filtered, as in the art pass.
    struct FSection
    {
        double Top = 0., CliffFoot = 0., End = 0.;
        double BenchFrom[2] = {}, BenchTo[2] = {};
        ScarpBreakup::FScarp Breakup() const
        {
            ScarpBreakup::FScarp Scarp{CliffFoot, At[At.Num() - 2], End, 2};
            for (int32 B = 0; B < 2; ++B) { Scarp.BenchStart[B] = BenchFrom[B]; Scarp.BenchEnd[B] = BenchTo[B]; }
            return Scarp;
        }
        TArray<double> At, Slope, Round;

        explicit FSection(const FStyle& S)
        {
            Top = S.Relief;
            const double Buried = S.Relief * S.TalusShare, Exposed = S.Relief - Buried;
            const double Dip = TanDegrees(3.), Cliff = TanDegrees(S.CliffDegrees), Talus = TanDegrees(S.TalusDegrees);
            const double Share[3] = {1.25, 1., 1.};
            double Tier[3], Bench[2], DipTotal = 0.;
            for (int32 I = 0; I < 3; ++I) Tier[I] = Exposed * Share[I] / 3.25;
            for (int32 I = 0; I < 2; ++I) { Bench[I] = Tier[I] * S.BenchScale; DipTotal += Bench[I] * Dip; }
            const double Scale = (Exposed - DipTotal) / Exposed;
            double X = 0.;
            for (int32 I = 0; I < 3; ++I)
            {
                const double H = Tier[I] * Scale;
                Add(X, -Cliff, S.Rounding * H);
                X += H / Cliff;
                if (I < 2) { Add(X, -Dip, .5 * S.Rounding * H); BenchFrom[I] = X; X += Bench[I]; BenchTo[I] = X; }
                else Add(X, -Talus, .02 * H + .5);
            }
            CliffFoot = X;
            const double TalusRun = .75 * Buried / Talus;
            X += TalusRun;
            Add(X, -.25 * Buried / S.ApronMeters, .15 * TalusRun);
            X += S.ApronMeters;
            Add(X, 0., .45 * S.ApronMeters);
            End = X;
            for (int32 I = 0; I < At.Num(); ++I)
            {
                double Room = TNumericLimits<double>::Max();
                if (I > 0) Room = FMath::Min(Room, At[I] - At[I - 1]);
                if (I + 1 < At.Num()) Room = FMath::Min(Room, At[I + 1] - At[I]);
                Round[I] = FMath::Clamp(Round[I], .05, .45 * Room);
            }
        }
        void Add(double X, double S, double R) { At.Add(X); Slope.Add(S); Round.Add(R); }

        double Height(double D, double& Gradient) const
        {
            double H = Top, Previous = 0.;
            Gradient = 0.;
            for (int32 I = 0; I < At.Num(); ++I)
            {
                const double Change = Slope[I] - Previous;
                Previous = Slope[I];
                const double T = D - At[I], W = Round[I];
                if (T <= -W) continue;
                if (T >= W) { H += Change * T; Gradient += Change; }
                else { H += Change * (T + W) * (T + W) / (4. * W); Gradient += Change * (T + W) / (2. * W); }
            }
            return H;
        }
    };

    // Signed distance in metres from a rectangular crown (negative inside).
    double RimDistance(double X, double Y)
    {
        const double QX = FMath::Abs(X) - AVolcanicMaterialPreview::HalfLength;
        const double QY = FMath::Abs(Y) - AVolcanicMaterialPreview::HalfWidth;
        const double OX = FMath::Max(QX, 0.), OY = FMath::Max(QY, 0.);
        return FMath::Sqrt(OX * OX + OY * OY) + FMath::Min(FMath::Max(QX, QY), 0.);
    }

    // The art pass's TablelandMaterials: rock weight from slope, crown/plain height and the scarp band.
    float RockWeight(const FStyle& S, const FSection& Section, double D, double H, double Gradient)
    {
        const double Degrees = FMath::RadiansToDegrees(FMath::Atan(FMath::Abs(Gradient)));
        const double OnTalus = Smooth(14., 30., Degrees), OnCliff = Smooth(38., 55., Degrees);
        const double SlopeRock = OnTalus * S.TalusRock + OnCliff * (1. - S.TalusRock);
        const double Flat = FMath::Lerp(S.PlainRock, S.CrownRock, Smooth(.85, .97, H / S.Relief));
        const double Band = Smooth(-Section.Round[0] - 1., 0., D) * (1. - Smooth(Section.CliffFoot - 6., Section.CliffFoot + 6., D));
        const double Rock = FMath::Max(SlopeRock, Flat * (1. - OnTalus));
        return float(FMath::Clamp(FMath::Lerp(Rock, FMath::Max(Rock, S.ScarpRock), Band), 0., 1.));
    }

    // Position along the crown rim, metres, counter-clockwise from the +X/-Y corner: the parameter of
    // the nearest rim point, so lines of constant position run straight out from the scarp.
    double RimPosition(double X, double Y)
    {
        const double A = AVolcanicMaterialPreview::HalfLength, B = AVolcanicMaterialPreview::HalfWidth;
        const double QX = FMath::Abs(X) - A, QY = FMath::Abs(Y) - B;
        double PX, PY;
        if (QX > 0. && QY > 0.) { PX = FMath::Sign(X) * A; PY = FMath::Sign(Y) * B; }
        else if (QX > QY) { PX = FMath::Sign(X) * A; PY = FMath::Clamp(Y, -B, B); }
        else { PX = FMath::Clamp(X, -A, A); PY = FMath::Sign(Y) * B; }
        if (PX >= A) return PY + B;
        if (PY >= B) return 2. * B + (A - PX);
        if (PX <= -A) return 2. * B + 2. * A + (B - PY);
        return 4. * B + 2. * A + (PX + A);
    }

    constexpr int32 BreakupSeed = 1403; // the same rim on both bodies

    // Section height at a point, with the rim breakup the terrain applies (ScarpBreakup.h).
    double Height(const FSection& Section, double X, double Y, double& D, double& Gradient)
    {
        const double Rim = RimDistance(X, Y);
        const double Perimeter = 4. * (AVolcanicMaterialPreview::HalfLength + AVolcanicMaterialPreview::HalfWidth);
        D = Rim + ScarpBreakup::Offset(RimPosition(X, Y), Perimeter, BreakupSeed, Section.Breakup(), Rim);
        return Section.Height(D, Gradient);
    }

    // Grid coordinates along one axis, metres: Fine spacing across the scarp band (from inside the
    // deepest gully to past the talus), Crown spacing on the crown, coarser on the apron and plain.
    TArray<double> Lines(const FSection& Section, double Half, double Fine, double Crown)
    {
        const double Inner = Half - .6 * Section.CliffFoot - 10., Outer = Half + Section.At.Last(1) + 40.;
        TArray<double> Positive;
        const auto Span = [&](double A, double B, double Step)
        {
            const int32 Steps = FMath::Max(1, FMath::CeilToInt((B - A) / Step));
            for (int32 S = 0; S < Steps; ++S) Positive.Add(A + (B - A) * S / Steps);
        };
        Span(0., FMath::Max(Inner, 1.), Crown);
        Span(FMath::Max(Inner, 1.), Outer, Fine);
        Span(Outer, Half + Section.End, 6.);
        Span(Half + Section.End, Half + Section.End + 6000., 60.); // plain out to the capture horizon
        Positive.Add(Half + Section.End + 6000.);
        TArray<double> Result;
        for (int32 I = Positive.Num() - 1; I > 0; --I) Result.Add(-Positive[I]);
        Result.Append(Positive);
        return Result;
    }
}

AVolcanicMaterialPreview::AVolcanicMaterialPreview()
{
    Surface = CreateDefaultSubobject<UProceduralMeshComponent>(TEXT("Surface"));
    SetRootComponent(Surface);
    Surface->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Surface->SetCanEverAffectNavigation(false);
}

void AVolcanicMaterialPreview::OnConstruction(const FTransform& Transform)
{
    Super::OnConstruction(Transform);
    Rebuild();
}

double AVolcanicMaterialPreview::ReliefMeters() const
{
    return VolcanicMaterialPreview::Styles[FMath::Clamp(Body, 0, 1)].Relief;
}

double AVolcanicMaterialPreview::CliffFootMeters() const
{
    return VolcanicMaterialPreview::FSection(VolcanicMaterialPreview::Styles[FMath::Clamp(Body, 0, 1)]).CliffFoot;
}

double AVolcanicMaterialPreview::SurfaceHeight(double X, double Y) const
{
    using namespace VolcanicMaterialPreview;
    const FSection Section(Styles[FMath::Clamp(Body, 0, 1)]);
    double D, Gradient;
    return 100. * Height(Section, X * .01, Y * .01, D, Gradient);
}

void AVolcanicMaterialPreview::Rebuild()
{
    using namespace VolcanicMaterialPreview;
    const FStyle& Style = Styles[FMath::Clamp(Body, 0, 1)];
    const FSection Section(Style);
    // Dense across the scarps at both X ends, which the cameras face (cliff runs down to about 9 m
    // on Cinder), and 2.5 m along them, enough for flutes and gullies. The long sides are only seen
    // from afar.
    const TArray<double> Xs = Lines(Section, HalfLength, Body == 1 ? 1. : 1.5, 3.);
    const TArray<double> Ys = Lines(Section, HalfWidth, 2.5, 2.5);
    const int32 Count = Xs.Num() * Ys.Num();
    TArray<FVector> Vertices, Normals;
    TArray<FLinearColor> Colors;
    TArray<int32> Indices;
    Vertices.SetNum(Count);
    Normals.SetNum(Count);
    Colors.SetNum(Count);
    ParallelFor(Ys.Num(), [&](int32 J)
    {
        for (int32 I = 0; I < Xs.Num(); ++I)
        {
            const double X = Xs[I], Y = Ys[J];
            double D, Gradient, UD, UG;
            const double H = Height(Section, X, Y, D, Gradient);
            constexpr double E = .2;
            const double DX = Height(Section, X + E, Y, UD, UG) - Height(Section, X - E, Y, UD, UG);
            const double DY = Height(Section, X, Y + E, UD, UG) - Height(Section, X, Y - E, UD, UG);
            const int32 K = J * Xs.Num() + I;
            Vertices[K] = FVector(X, Y, H) * 100.;
            Normals[K] = FVector(-DX, -DY, 2. * E).GetSafeNormal();
            // The weights take the surface slope, which the breakup now tilts along the rim too.
            const double Slope = FMath::Sqrt(DX * DX + DY * DY) / (2. * E);
            const float Rock = RockWeight(Style, Section, D, H, Slope);
            Colors[K] = FLinearColor(Rock, 1.f - Rock, 0.f, 1.f);
        }
    });
    const int32 Row = Xs.Num();
    Indices.Reserve((Xs.Num() - 1) * (Ys.Num() - 1) * 6);
    for (int32 J = 0; J + 1 < Ys.Num(); ++J)
        for (int32 I = 0; I + 1 < Xs.Num(); ++I)
        {
            const int32 A = J * Row + I, B = A + 1, C = A + Row, D = C + 1;
            Indices.Append({A, C, B, B, C, D});
        }
    Surface->ClearAllMeshSections();
    Surface->CreateMeshSection_LinearColor(0, Vertices, Indices, Normals, {}, Colors, {}, false);
    if (Material) Surface->SetMaterial(0, Material);
}
