#include "VolcanicMaterialPreview.h"
#include "Materials/MaterialInterface.h"
#include "ProceduralMeshComponent.h"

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
        {271.30, 82., 35., .20, .04, .80, 320., .62, .18, .85, .90}, // Cinder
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
                if (I < 2) { Add(X, -Dip, .5 * S.Rounding * H); X += Bench[I]; }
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

    // Grid coordinates along one axis, metres: coarse on the crown and plain, dense on the section's
    // cliffs and rounded corners, with a line on every breakpoint.
    TArray<double> Lines(const FSection& Section, double Half)
    {
        TArray<double> Knots = {0., Half};
        for (int32 I = 0; I < Section.At.Num(); ++I)
            for (const double Offset : {-Section.Round[I], 0., Section.Round[I]})
                Knots.Add(Half + Section.At[I] + Offset);
        Knots.Add(Half + Section.End + 6000.); // plain out to the capture horizon
        Knots.Sort();
        TArray<double> Half1;
        for (int32 K = 0; K + 1 < Knots.Num(); ++K)
        {
            const double A = Knots[K], B = Knots[K + 1], Length = B - A;
            if (Length < .01) continue;
            double Gradient;
            Section.Height((A + B) * .5 - Half, Gradient);
            const bool bSteep = FMath::Abs(Gradient) > 1.5 && A >= Half - .01;
            const double Target = bSteep ? FMath::Clamp(Length / 24., .4, 1.5) : FMath::Clamp(Length / 12., .5, 30.);
            const int32 Steps = FMath::Max(1, FMath::CeilToInt(Length / Target));
            for (int32 S = 0; S < Steps; ++S)
                Half1.Add(A + Length * S / Steps);
        }
        Half1.Add(Knots.Last());
        TArray<double> Result;
        for (int32 I = Half1.Num() - 1; I > 0; --I) Result.Add(-Half1[I]);
        Result.Append(Half1);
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
    double Gradient;
    return 100. * Section.Height(RimDistance(X * .01, Y * .01), Gradient);
}

void AVolcanicMaterialPreview::Rebuild()
{
    using namespace VolcanicMaterialPreview;
    const FStyle& Style = Styles[FMath::Clamp(Body, 0, 1)];
    const FSection Section(Style);
    const TArray<double> Xs = Lines(Section, HalfLength), Ys = Lines(Section, HalfWidth);
    const auto HeightAt = [&](double X, double Y, double& D, double& Gradient)
    {
        D = RimDistance(X, Y);
        return Section.Height(D, Gradient);
    };

    TArray<FVector> Vertices, Normals;
    TArray<FLinearColor> Colors;
    TArray<int32> Indices;
    Vertices.Reserve(Xs.Num() * Ys.Num());
    Normals.Reserve(Xs.Num() * Ys.Num());
    Colors.Reserve(Xs.Num() * Ys.Num());
    for (const double Y : Ys)
        for (const double X : Xs)
        {
            double D, Gradient, Unused;
            const double H = HeightAt(X, Y, D, Gradient);
            constexpr double E = .2;
            const double DX = HeightAt(X + E, Y, Unused, Unused) - HeightAt(X - E, Y, Unused, Unused);
            const double DY = HeightAt(X, Y + E, Unused, Unused) - HeightAt(X, Y - E, Unused, Unused);
            Vertices.Add(FVector(X, Y, H) * 100.);
            Normals.Add(FVector(-DX, -DY, 2. * E).GetSafeNormal());
            const float Rock = RockWeight(Style, Section, D, H, Gradient);
            Colors.Add(FLinearColor(Rock, 1.f - Rock, 0.f, 1.f));
        }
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
