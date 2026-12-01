#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "VolcanicFieldPerimeter.h"
#include "../Prototype/VolcanicFieldScene.h"
#include "../SurveyTerrain.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/WorldSettings.h"
#include "InputKeyEventArgs.h"
#include "ProceduralMeshComponent.h"
#include "Tests/AutomationCommon.h"

namespace VolcanicTraversal
{
constexpr double Step = 1. / 30.;
constexpr double EyeHeightCm = 175.;
constexpr double ShipHeightCm = 220.;
constexpr double ContactToleranceCm = 2.;
const FVector2D CrownEN(27400., 15350.);

FVector Site(const FVector2D& EN, double HeightM = 0.)
{
    return AVolcanicFieldScene::SitePosition(EN.X, EN.Y, HeightM);
}

FVector2D EastNorth(const FVector& P)
{
    return FVector2D(P.Y, P.Z) * (SurveyTerrain::MeanRadius * .01 / P.X);
}

bool TraceField(AVolcanicFieldScene& Field, const FVector& Reference, double ReachCm, FHitResult& Hit)
{
    const FVector Offset = Reference.GetSafeNormal() * ReachCm;
    return Field.GetWorld()->LineTraceSingleByChannel(Hit, Reference + Offset, Reference - Offset,
        ECC_GameTraceChannel1, FCollisionQueryParams(SCENE_QUERY_STAT(VolcanicTraversal), true))
        && Hit.GetComponent() == Field.SurfaceMesh();
}

// Intersect the submitted render indices independently of Chaos face numbering and the height function.
bool MeasureFacet(AVolcanicFieldScene& Field, const FVector& Reference, double& Radius, double& ErrorCm)
{
    UProceduralMeshComponent* Mesh = Field.SurfaceMesh();
    FHitResult Hit;
    constexpr double Reach = 100000.;
    if (!Mesh || !Mesh->IsVisible() || !TraceField(Field, Reference, Reach, Hit)) return false;

    const FTransform& Transform = Mesh->GetComponentTransform();
    const FVector Offset = Reference.GetSafeNormal() * Reach;
    const FVector From = Transform.InverseTransformPosition(Reference + Offset);
    const FVector To = Transform.InverseTransformPosition(Reference - Offset);
    double Nearest = TNumericLimits<double>::Max();
    FVector VisiblePoint = FVector::ZeroVector;
    for (int32 S = 0; S < Mesh->GetNumSections(); ++S)
    {
        const FProcMeshSection* Section = Mesh->GetProcMeshSection(S);
        if (!Section || !Section->bSectionVisible || !Section->bEnableCollision) continue;
        const auto& V = Section->ProcVertexBuffer;
        const auto& I = Section->ProcIndexBuffer;
        for (int32 T = 0; T < I.Num(); T += 3)
        {
            FVector Point, Normal;
            if (!FMath::SegmentTriangleIntersection(From, To, V[I[T]].Position, V[I[T+1]].Position,
                V[I[T+2]].Position, Point, Normal)) continue;
            const double DistSq = FVector::DistSquared(From, Point);
            if (DistSq < Nearest)
            {
                Nearest = DistSq;
                VisiblePoint = Transform.TransformPosition(Point);
            }
        }
    }
    if (Nearest == TNumericLimits<double>::Max()) return false;
    Radius = VisiblePoint.Size();
    ErrorCm = FVector::Dist(VisiblePoint, Hit.ImpactPoint);
    return true;
}

bool ProbeDetail(FAutomationTestBase& Test, AVolcanicFieldScene& Field, bool bNear,
    const TArray<FVector2D>& Sites, TArray<double>& Radii)
{
    const UProceduralMeshComponent* Active = Field.SurfaceMesh();
    const UProceduralMeshComponent* Inactive = Field.MeshForDetail(!bNear);
    if (!Test.TestTrue(TEXT("Flight selected one visible, colliding field detail"),
        Field.IsNearDetail() == bNear && Active && Inactive && Active != Inactive && Active->IsVisible()
        && !Inactive->IsVisible() && Active->GetCollisionEnabled() != ECollisionEnabled::NoCollision
        && Inactive->GetCollisionEnabled() == ECollisionEnabled::NoCollision)) return false;
    double MaxError = 0.;
    for (const FVector2D& EN : Sites)
    {
        double Radius = 0., Error = 0.;
        if (!Test.TestTrue(FString::Printf(TEXT("%s detail: radial trace and visible facet at (%.1f, %.1f) m"),
            bNear ? TEXT("Near") : TEXT("Far"), EN.X, EN.Y), MeasureFacet(Field, Site(EN), Radius, Error))) return false;
        Radii.Add(Radius);
        MaxError = FMath::Max(MaxError, Error);
    }
    Test.AddInfo(FString::Printf(TEXT("%s detail: %d crown, flank and outer-blend probes; maximum facet/collision error %.4f cm"),
        bNear ? TEXT("Near") : TEXT("Far"), Sites.Num(), MaxError));
    return Test.TestTrue(TEXT("Active field collision agrees with visible facets within 2 cm"), MaxError <= ContactToleranceCm);
}

struct FPilotControls
{
    FTestWorldWrapper& Scene;
    ASurveyPawn& Pilot;
    APlayerController& PC;
    TSet<FKey> Held;

    void Key(FKey K, bool Down)
    {
        if (Held.Contains(K) == Down) return;
        PC.InputKey(FInputKeyEventArgs::CreateSimulated(K, Down ? IE_Pressed : IE_Released, Down ? 1.f : 0.f));
        if (Down) Held.Add(K); else Held.Remove(K);
    }

    void Tick() { Scene.TickTestWorld(float(Step)); }

    void Release()
    {
        const TArray<FKey> Keys = Held.Array();
        for (const FKey& K : Keys) Key(K, false);
        Tick();
    }

    void Interact()
    {
        Key(EKeys::E, true);
        Tick();
        Release();
    }

    void Steer(const FVector& Delta, bool Flying)
    {
        const FVector Up = Pilot.GetActorLocation().GetSafeNormal();
        const double Fwd = Delta.Dot(Pilot.GetActorForwardVector()), Right = Delta.Dot(Pilot.GetActorRightVector());
        const double Vertical = Flying ? Delta.Dot(Up) : 0.;
        const double Largest = FMath::Max3(FMath::Abs(Fwd), FMath::Abs(Right), FMath::Abs(Vertical));
        const double DeadZone = FMath::Max(3., .35 * Largest);
        Key(EKeys::W, Fwd > DeadZone);
        Key(EKeys::S, Fwd < -DeadZone);
        Key(EKeys::D, Right > DeadZone);
        Key(EKeys::A, Right < -DeadZone);
        Key(EKeys::SpaceBar, Vertical > DeadZone);
        Key(EKeys::LeftControl, Vertical < -DeadZone);
        Key(EKeys::LeftShift, Flying && Largest > 100000.);
        Key(EKeys::LeftAlt, Flying && Largest < 2500.);
    }

    bool FlyTo(FAutomationTestBase& Test, const TCHAR* Label, const FVector& Target)
    {
        for (int32 Frame = 0; Frame < 5400; ++Frame)
        {
            const FVector Delta = Target - Pilot.GetActorLocation();
            if (Delta.Size() < 40.) { Release(); return true; }
            Steer(Delta, true);
            Tick();
        }
        Release();
        Test.AddError(FString::Printf(TEXT("%s: stopped %.2f m from the airborne waypoint"),
            Label, FVector::Dist(Target, Pilot.GetActorLocation()) * .01));
        return false;
    }
};

// The one-piece vessel includes the four skid soles in the hull sections. Use
// the area-weighted centre of the rendered bottom faces in each hull quadrant.
void AppendHullFeet(UProceduralMeshComponent& Hull, TArray<FVector>& Feet)
{
    const double Bottom = Hull.CalcBounds(FTransform::Identity).GetBox().Min.Z;
    FVector WeightedCenters[4] = {FVector::ZeroVector, FVector::ZeroVector, FVector::ZeroVector, FVector::ZeroVector};
    double Areas[4] = {};
    for (int32 I = 0; I < Hull.GetNumSections(); ++I)
    {
        const FProcMeshSection* Section = Hull.GetProcMeshSection(I);
        if (!Section || !Hull.IsMeshSectionVisible(I)) continue;
        for (int32 T = 0; T < Section->ProcIndexBuffer.Num(); T += 3)
        {
            const auto& Vertices = Section->ProcVertexBuffer;
            const auto& Indices = Section->ProcIndexBuffer;
            const FVector A = Vertices[Indices[T]].Position;
            const FVector B = Vertices[Indices[T+1]].Position;
            const FVector C = Vertices[Indices[T+2]].Position;
            if (FMath::Max3(A.Z, B.Z, C.Z) > Bottom + .01) continue;
            const FVector Center = (A+B+C) / 3.;
            const double Area = .5 * FMath::Abs(FVector::CrossProduct(B-A, C-A).Z);
            const int32 Quadrant = (Center.X > 0. ? 1 : 0) + (Center.Y > 0. ? 2 : 0);
            WeightedCenters[Quadrant] += Area * Center;
            Areas[Quadrant] += Area;
        }
    }
    for (int32 I = 0; I < 4; ++I)
        if (Areas[I] > 0.)
            Feet.Add(Hull.GetComponentTransform().TransformPosition(WeightedCenters[I] / Areas[I]));
}

bool Land(FAutomationTestBase& Test, FPilotControls& Controls, AActor& Ship, AVolcanicFieldScene& Field,
    const TCHAR* Label, const FVector2D& EN)
{
    ASurveyPawn& Pilot = Controls.Pilot;
    if (!Controls.FlyTo(Test, Label, Site(EN, 70.))) return false;
    const double Before = Pilot.SurfaceClearance();
    Controls.Key(EKeys::LeftControl, true);
    int32 SettledTicks = 0;
    for (int32 Frame = 0; Frame < 180 && SettledTicks < 12; ++Frame)
    {
        Controls.Tick();
        SettledTicks = FMath::Abs(Pilot.SurfaceClearance() - ShipHeightCm) < 2.
            && FMath::Abs(Pilot.VerticalSpeed) < .05 ? SettledTicks + 1 : 0;
    }
    Controls.Release();
    if (!Test.TestTrue(FString::Printf(TEXT("%s: controlled descent to a stable landing"), Label),
        Pilot.IsFlying() && Before > 5000. && SettledTicks == 12 && FVector2D::Distance(EastNorth(Pilot.GetActorLocation()), EN) < 2.)) return false;

    // Use the real vessel's mesh transforms and lower faces to locate the four feet.
    const FVector Up = Ship.GetActorLocation().GetSafeNormal();
    double WorstFootGap = 0., WorstFacetError = 0.;
    TArray<FVector> Feet;
    if (auto* Hull = FindObjectFast<UProceduralMeshComponent>(&Ship, TEXT("SurveyVesselHull")))
        AppendHullFeet(*Hull, Feet);
    else
    {
        TInlineComponentArray<UStaticMeshComponent*> Pieces(&Ship);
        for (UStaticMeshComponent* Piece : Pieces)
        {
            if (!Test.TestTrue(TEXT("The ship assembly contains a loaded physical-size mesh"), Piece->GetStaticMesh() != nullptr)) return false;
            FVector Min, Max;
            Piece->GetLocalBounds(Min, Max);
            const FVector Foot = Piece->GetComponentTransform().TransformPosition(
                FVector((Min.X + Max.X) * .5, (Min.Y + Max.Y) * .5, Min.Z));
            if ((Ship.GetActorLocation() - Foot).Dot(Up) >= 200.) Feet.Add(Foot);
        }
    }
    for (const FVector& Foot : Feet)
    {
        double Radius = 0., Error = 0.;
        if (!Test.TestTrue(TEXT("A ship foot overlaps a visible field facet and its actual collider"),
            MeasureFacet(Field, Foot, Radius, Error))) return false;
        const double SignedGap = Foot.Size() - Radius;
        const FVector LegLocal = Ship.GetActorTransform().InverseTransformPosition(Foot);
        Test.AddInfo(FString::Printf(TEXT("%s: skid (%.0f, %.0f) cm, signed radial gap to visible facet %+.3f cm, facet/collision error %.4f cm"),
            Label, LegLocal.X, LegLocal.Y, SignedGap, Error));
        WorstFootGap = FMath::Max(WorstFootGap, FMath::Abs(SignedGap));
        WorstFacetError = FMath::Max(WorstFacetError, Error);
    }
    Test.AddInfo(FString::Printf(TEXT("%s: descended from %.2f m clearance, %d feet, maximum foot/facet gap %.3f cm, facet/collision error %.3f cm"),
        Label, Before * .01, Feet.Num(), WorstFootGap, WorstFacetError));
    const bool RealFeet = Test.TestEqual(TEXT("Four distinct production skid bottoms sampled"), Feet.Num(), 4);
    const bool FeetContact = Test.TestTrue(TEXT("Every skid bottom rests within 2 cm of its own visible facet"),
        WorstFootGap <= ContactToleranceCm);
    const bool MatchesMesh = Test.TestTrue(TEXT("Each skid probe's collider matches its visible facet within 2 cm"),
        WorstFacetError <= ContactToleranceCm);
    return RealFeet && FeetContact && MatchesMesh;
}

bool ExitAndReboard(FAutomationTestBase& Test, FPilotControls& Controls, AVolcanicFieldScene& Field, const TCHAR* SiteLabel)
{
    ASurveyPawn& Pilot = Controls.Pilot;
    const FVector Parked = Pilot.ShipPosition();
    Controls.Interact();
    FHitResult Floor;
    const FVector Eye = Pilot.GetActorLocation();
    if (!Test.TestTrue(FString::Printf(TEXT("%s: exit onto the active field surface"), SiteLabel),
        !Pilot.IsFlying() && TraceField(Field, Eye, 500., Floor)
        && FMath::Abs(Eye.Size() - Floor.ImpactPoint.Size() - EyeHeightCm) <= ContactToleranceCm
        && Pilot.ShipPosition().Equals(Parked, .1))) return false;
    Controls.Interact();
    return Test.TestTrue(FString::Printf(TEXT("%s: board the same parked ship again"), SiteLabel),
        Pilot.IsFlying() && Pilot.GetActorLocation().Equals(Parked, 2.));
}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FVolcanicFieldTraversal, "StarProject.Prototype.TerrainGroups.FullScaleTraversal",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FVolcanicFieldTraversal::RunTest(const FString&)
{
    using namespace VolcanicTraversal;
    FTestWorldWrapper Scene;
    if (!TestTrue(TEXT("Create isolated native world"), Scene.CreateTestWorld(EWorldType::Game))) return false;
    UWorld* World = Scene.GetTestWorld();
    World->GetWorldSettings()->DefaultGameMode = AGameModeBase::StaticClass();
    if (!TestTrue(TEXT("Begin play"), Scene.BeginPlayInTestWorld())) return false;
    auto* Field = World->SpawnActor<AVolcanicFieldScene>();
    auto* Pilot = World->SpawnActor<ASurveyPawn>();
    auto* PC = World->SpawnActor<APlayerController>();
    if (!TestTrue(TEXT("Spawn the full-scale field, production pilot and controller"), Field && Pilot && PC && Pilot->Ship)) return false;
    Pilot->bCheckpointEnabled = false;
    if (!VerifyVolcanicFieldPerimeter(*this, *Field)) return false;
    PC->SetAsLocalPlayerController();
    PC->Possess(Pilot);
    PC->SetViewTarget(Pilot);
    FPilotControls Controls{Scene, *Pilot, *PC, {}};
    Controls.Tick();
    Controls.Interact();
    if (!TestTrue(TEXT("Board the real ship at its native spawn"), Pilot->IsFlying())) return false;

    // Stage only the initial high approach. Every subsequent displacement comes from player controls.
    Pilot->SetActorLocation(AVolcanicFieldScene::SitePosition(27400., 3750., 2350.));
    for (int32 I = 0; I < 30; ++I) Controls.Tick();
    const FVector Start = Pilot->GetActorLocation();
    const FVector2D Toe = Field->WalkStartEN(), Inside = Field->WalkEndEN();
    const TArray<FVector2D> Sites = {CrownEN, FMath::Lerp(CrownEN, Toe, .60),
        FMath::Lerp(CrownEN, Toe, .78), FMath::Lerp(CrownEN, Toe, .89), Inside, Toe};
    TArray<double> FarRadii, NearRadii;
    if (!ProbeDetail(*this, *Field, false, Sites, FarRadii)) return false;
    if (!Controls.FlyTo(*this, TEXT("High approach"), Site(CrownEN, 300.))) return false;
    if (!ProbeDetail(*this, *Field, true, Sites, NearRadii)) return false;
    double MaxLodDelta = 0.;
    for (int32 I = 0; I < Sites.Num(); ++I)
        MaxLodDelta = FMath::Max(MaxLodDelta, FMath::Abs(NearRadii[I] - FarRadii[I]));
    AddInfo(FString::Printf(TEXT("Flown high-to-low approach: %.2f km, far->near; largest LOD displacement at %d probes %.3f m"),
        FVector::Distance(Start, Pilot->GetActorLocation()) * .00001, Sites.Num(), MaxLodDelta * .01));
    if (!TestTrue(TEXT("Pilot covered 10 km and the sampled near/far facets agree within 4 m"),
        FVector::Distance(Start, Pilot->GetActorLocation()) > 1000000. && MaxLodDelta <= 400.)) return false;

    if (!Land(*this, Controls, *Pilot->Ship, *Field, TEXT("Mesa crown"), CrownEN)) return false;
    if (!ExitAndReboard(*this, Controls, *Field, TEXT("Mesa crown"))) return false;
    if (!Controls.FlyTo(*this, TEXT("Lift off the crown"), Site(CrownEN, 200.))) return false;
    if (!Controls.FlyTo(*this, TEXT("Apron approach"), Site(Toe, 650.))) return false;
    if (!Land(*this, Controls, *Pilot->Ship, *Field, TEXT("Outer apron"), Toe)) return false;
    if (!ExitAndReboard(*this, Controls, *Field, TEXT("Outer apron"))) return false;

    const FVector Parked = Pilot->ShipPosition();
    Controls.Interact();
    if (!TestFalse(TEXT("Disembark on the field"), Pilot->IsFlying())) return false;
    const FVector WalkStart = Pilot->GetActorLocation(), Goal = Site(Inside);
    double WorstEyeError = 0., WorstFacetError = 0.;
    int32 Samples = 0;
    // Give the native 5.6 m/s walk time to cross the measured apron, including a turn on exit.
    const int32 WalkFrames = FMath::CeilToInt((FVector2D::Distance(Toe, Inside) / 5.6 + 30.) / Step);
    for (int32 Frame = 0; Frame < WalkFrames; ++Frame)
    {
        const FVector Position = Pilot->GetActorLocation(), Up = Position.GetSafeNormal();
        FHitResult Floor;
        if (!TestTrue(TEXT("Every walking step is supported by the active field collider"),
            TraceField(*Field, Position, 500., Floor))) return false;
        WorstEyeError = FMath::Max(WorstEyeError, FMath::Abs((Position - Floor.ImpactPoint).Dot(Up) - EyeHeightCm));
        const FVector Delta = FVector::VectorPlaneProject(Goal - Position, Up);
        const bool AtGoal = Delta.Size() < 35.;
        if (Frame % 120 == 0 || AtGoal)
        {
            double Radius = 0., Error = 0.;
            if (!TestTrue(TEXT("Walking support also intersects the rendered facet"),
                MeasureFacet(*Field, Position, Radius, Error))) return false;
            WorstFacetError = FMath::Max(WorstFacetError, Error);
            ++Samples;
        }
        if (AtGoal) break;
        Controls.Steer(Delta, false);
        Controls.Tick();
    }
    Controls.Release();
    const FVector2D From = EastNorth(WalkStart), To = EastNorth(Pilot->GetActorLocation());
    const double FirstRelief = Field->ReliefMeters(From.X, From.Y), LastRelief = Field->ReliefMeters(To.X, To.Y);
    const double CrownRelief = Field->ReliefMeters(CrownEN.X, CrownEN.Y);
    auto EastSlope = [&](double East)
    {
        const double Rise = Field->ReliefMeters(East-.5,To.Y)-Field->ReliefMeters(East+.5,To.Y);
        return FMath::RadiansToDegrees(FMath::Atan(Rise));
    };
    const double EndSlope = EastSlope(To.X), WallSlope = EastSlope(To.X-6.);
    AddInfo(FString::Printf(TEXT("Eastern transect: %.3f degrees at standing foot, %.3f degrees 6 m towards the crown"),EndSlope,WallSlope));
    AddInfo(FString::Printf(TEXT("Walked %.2f m across apron, relief %.3f -> %.3f m (%.1f%% of crown), east %.2f -> %.2f m, max eye error %.4f cm, %d visible probes, max facet/collision error %.4f cm"),
        FVector2D::Distance(From, To), FirstRelief, LastRelief, 100. * LastRelief / CrownRelief, From.X, To.X,
        WorstEyeError, Samples, WorstFacetError));
    return TestTrue(TEXT("Pilot walked across the full apron to the scarp foot with continuous 2 cm support; vessel stayed parked"),
        !Pilot->IsFlying() && FVector2D::Distance(To, Inside) < 1. && FVector2D::Distance(From, To) > 680.
        && FirstRelief < .05 && LastRelief > .30*CrownRelief && LastRelief < .40*CrownRelief
        && EndSlope >= 20. && EndSlope < 45. && WallSlope > 50.
        && Samples >= 20 && WorstEyeError <= ContactToleranceCm
        && WorstFacetError <= ContactToleranceCm && Pilot->ShipPosition().Equals(Parked, .1));
}
#endif
