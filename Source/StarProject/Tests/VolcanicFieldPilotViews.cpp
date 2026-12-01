#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "../Prototype/VolcanicFieldScene.h"
#include "VolcanicFieldMaterialHit.h"
#if __has_include("../SurveyVessel.h")
#include "../SurveyVessel.h"
#endif
#include "Camera/CameraComponent.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "HAL/FileManager.h"
#include "InputKeyEventArgs.h"
#include "Misc/Paths.h"
#include "ProceduralMeshComponent.h"
#include "UnrealClient.h"

namespace VolcanicPilotViews
{
const FVector2D Crown(27400.,15350.);
const FVector2D South(0.,-1.);
const FVector2D Northwest = FVector2D(-.65,.76).GetSafeNormal();

FVector Site(FVector2D EN, double Height = 0.)
{
    return AVolcanicFieldScene::SitePosition(EN.X,EN.Y,Height);
}

// Preserve the benchmark's half-height convention on either side of the mesa.
FVector2D CliffMidpoint(FVector2D Direction)
{
    const double Half = .5 * AVolcanicFieldScene::ReliefMeters(Crown.X,Crown.Y);
    double Low = 0., High = 3000.;
    for (int32 I = 0; I < 36; ++I)
    {
        const double Middle = (Low + High) * .5;
        const FVector2D EN = Crown + Direction * Middle;
        if (AVolcanicFieldScene::ReliefMeters(EN.X,EN.Y) > Half) Low = Middle;
        else High = Middle;
    }
    return Crown + Direction * ((Low + High) * .5);
}

struct FApronView
{
    FVector2D Center{}, Out{}, Toe{}, Plain{}, HalfFade{}, InnerFade{};
};

bool FindNativeStation(AVolcanicFieldScene& Field, FApronView& Result)
{
    // Use a real zero-relief location within the specified distance of the talus toe.
    // The small detached remnant has a shorter apron than the main mesa.
    const FVector2D Centers[] = {Crown,{27750.,12900.}};
    for (const FVector2D& Center : Centers)
    {
        const double Height = Field.ReliefMeters(Center.X,Center.Y);
        for (int32 I=0; I<24; ++I)
        {
            const double Angle = -UE_DOUBLE_PI/4. + I * UE_DOUBLE_TWO_PI/24.;
            const FVector2D Out(FMath::Cos(Angle),FMath::Sin(Angle));
            const auto Crossing = [&](double Fraction){ return Field.ProfileCrossing(Center,Out,Fraction); };
            // 36% buried relief, with one quarter remaining at the toe of Meridian's talus.
            const double Toe = VolcanicFieldMaterialHit::Crossing(Center,Out,.9999);
            const double Zero = Crossing(.000001 / Height);
            const double Range = FMath::Max(300.,Zero-Toe+80.);
            if (Range > 800.) continue;
            const FVector2D Eye = Center + Out*(Toe+Range);
            if (Field.ReliefMeters(Eye.X,Eye.Y) > .000001) continue;
            const FVector2D Half = Center + Out*VolcanicFieldMaterialHit::Crossing(Center,Out,.5);
            const FVector2D Inner = Center + Out*VolcanicFieldMaterialHit::Crossing(Center,Out,.78);
            Result = {Center,Out,Center+Out*Toe,Eye,Half,Inner};
            return true;
        }
    }
    return false;
}
}

// The opt-in scene owns its pilot, ship, HUD and light. Only position and look
// direction are staged. Touchdown, exit, the parked vessel and the HUD use gameplay.
class FVolcanicPilotCapture : public IAutomationLatentCommand
{
public:
    FVolcanicPilotCapture(FAutomationTestBase& InTest, AVolcanicFieldScene& InField, AVolcanicFieldPilot& InPilot,
        APlayerController& InController, FString InDir)
        : Test(InTest), Field(InField), Pilot(InPilot), PC(InController), Dir(MoveTemp(InDir))
    {}

    bool Update() override
    {
        using namespace VolcanicPilotViews;
        if (GFrameCounter == LastFrame) return false;
        LastFrame = GFrameCounter;
        if (Phase == EPhase::Prepare)
        {
            if (++View >= 7) return true;
            if (View == 0 || View == 1)
            {
                const FVector2D Out = View == 0 ? South : Northwest;
                const FVector2D Mid = CliffMidpoint(Out), Eye = Mid + Out * 500.;
                const double Half = .5 * Field.ReliefMeters(Crown.X,Crown.Y);
                const FVector Aim = Site(Mid);
                const FVector AlongEast = Site(Mid + FVector2D(1.,0.)) - Site(Mid - FVector2D(1.,0.));
                const FVector AlongNorth = Site(Mid + FVector2D(0.,1.)) - Site(Mid - FVector2D(0.,1.));
                const FVector Normal = FVector::CrossProduct(AlongEast,AlongNorth).GetSafeNormal();
                const FVector ToStar = (ASurveyStar::InitialPosition() - Aim).GetSafeNormal();
                Test.AddInfo(FString::Printf(TEXT("%s mid-scarp E %.2f N %.2f m, eye E %.2f N %.2f m. Facet normal dot star direction %.3f"),
                    Name(), Mid.X,Mid.Y,Eye.X,Eye.Y, Normal.Dot(ToStar)));
                Pose(Site(Eye,Half-Field.ReliefMeters(Eye.X,Eye.Y)),Aim);
                StartExposure();
            }
            else if (View == 2)
            {
                // Crown margin just inboard of the first bench. Face inward to
                // exit on that side; then turn back toward the vessel and scarp.
                LandingSite = Crown + FVector2D(Field.ProfileCrossing(Crown,{1.,0.},.999)-28.,0.);
                Pose(Site(LandingSite,30.),Site(Crown));
                Frames = 0;
                Deadline = FPlatformTime::Seconds() + 25.;
                Key(EKeys::LeftControl,true);
                Phase = EPhase::Descend;
            }
            else
            {
                FVector2D Foot = Field.WalkEndEN();
                FVector2D Eye = Foot + FVector2D(6.,0.);
                FVector Aim = Site(Foot + FVector2D(-10.,18.),5.);
                if (View == 6)
                {
                    // Stand inside the southern cap and look obliquely across the rim.
                    // Keep the separate landed-ship station at its original position.
                    const double Rim = Field.ProfileCrossing(Crown,South,.999);
                    Eye = Crown + South * (Rim - .75);
                    Foot = Crown + South * Field.ProfileCrossing(Crown,South,.36);
                    const FVector2D Ahead = Eye + FVector2D(100.,-45.);
                    Aim = Site(Ahead,Field.ReliefMeters(Eye.X,Eye.Y) - Field.ReliefMeters(Ahead.X,Ahead.Y) - 45.);
                }
                if (View == 4 || View == 5)
                {
                    if (View == 4 && !FindNativeStation(Field,ApronView))
                        return Fail(TEXT("No native plain station at 300-800 m from a volcanic talus toe"));
                    Foot = ApronView.Toe;
                    Eye = View == 4 ? ApronView.Plain : ApronView.InnerFade;
                    // The first view looks back at the outcrop from native ground. The second
                    // looks outward across the half-covered apron, with real ground on both sides.
                    const FVector2D Across(-ApronView.Out.Y,ApronView.Out.X);
                    Aim = View == 4 ? Site(ApronView.Center + ApronView.Out*
                        Field.ProfileCrossing(ApronView.Center,ApronView.Out,.5)) : Site(ApronView.HalfFade + Across*14.);
                }
                // Use the collision face for 1.75 m eye height on the talus or plain.
                const FVector Reference = Site(Eye);
                FHitResult Hit;
                const FVector Above = Reference.GetSafeNormal() * 10000.;
                FCollisionQueryParams FloorQuery(SCENE_QUERY_STAT(VolcanicPilotFloor),true);
                FloorQuery.bReturnFaceIndex = true;
                if (!Field.GetWorld()->LineTraceSingleByChannel(Hit,Reference+Above,Reference-Above,ECC_GameTraceChannel1,
                    FloorQuery) || Hit.GetComponent() != Field.SurfaceMesh())
                    return Fail(TEXT("Fixed walking pose missed the active field mesh"));
                if (View == 4 || View == 5)
                {
                    double Coverage, Slope;
                    if (!VolcanicFieldMaterialHit::Read(*Field.SurfaceMesh(),Hit,Coverage,Slope))
                        return Fail(TEXT("Native/apron shot did not hit an identified visible facet"));
                    Test.AddInfo(FString::Printf(TEXT("%s camera facet volcanic material coverage %.6f; outcrop center E %.1f N %.1f"),
                        Name(),Coverage,ApronView.Center.X,ApronView.Center.Y));
                    if ((View==4 && Coverage > .001) || (View==5 && (Coverage <= .5 || Coverage >= 1.)))
                        return Fail(TEXT("Camera facet misses its native or blended material coverage"));
                }
                Test.AddInfo(FString::Printf(TEXT("%s eye east %.2f north %.2f, distance from foot %.2f m, local relief %.6f m"),
                    Name(),Eye.X,Eye.Y,FVector2D::Distance(Eye,Foot), Field.ReliefMeters(Eye.X,Eye.Y)));
                Pose(Hit.ImpactPoint + Reference.GetSafeNormal()*175., Aim);
                StartExposure();
            }
            return false;
        }
        if (Phase == EPhase::Descend)
        {
            Frames = FMath::Abs(Pilot.SurfaceClearance()-220.) <= 2. && FMath::Abs(Pilot.VerticalSpeed) < .05 ? Frames+1 : 0;
            if (Frames < 6)
            {
                if (FPlatformTime::Seconds() >= Deadline) return Fail(TEXT("Crown touchdown timed out"));
                return false;
            }
            Key(EKeys::LeftControl,false);
            Parked = Pilot.ShipPosition();
            Test.AddInfo(FString::Printf(TEXT("V4 crown touchdown by Ctrl from 30 m. Clearance %.3f m vertical speed %.3f m/s"),
                Pilot.SurfaceClearance()*.01,Pilot.VerticalSpeed));
            Key(EKeys::E,true);
            Phase = EPhase::Exit;
            Frames = 0;
            return false;
        }
        if (Phase == EPhase::Exit)
        {
            if (++Frames < 3) return false;
            Key(EKeys::E,false);
            if (Pilot.IsFlying() || Pilot.Ship->IsHidden() || !Pilot.ShipPosition().Equals(Parked,.1))
                return Fail(TEXT("E did not disembark beside the parked, visible ship"));
            // Walk inboard from the normal exit until the entire production vessel
            // and the outer shelf fit in the 65 degree field of view.
            Key(EKeys::W,true);
            Phase = EPhase::Walk;
            Deadline = FPlatformTime::Seconds() + 12.;
            return false;
        }
        if (Phase == EPhase::Walk)
        {
            if (FVector::Dist(Pilot.GetActorLocation(),Parked) < 2100.)
            {
                if (FPlatformTime::Seconds() >= Deadline) return Fail(TEXT("Pilot failed to walk away from the ship"));
                return false;
            }
            Key(EKeys::W,false);
            // Look at the parked vessel and the horizon beyond it. A point on the
            // plain hundreds of metres below the lip would aim into the crown.
            const FVector Up = Parked.GetSafeNormal();
            const FVector ToShip = Parked - Pilot.GetActorLocation();
            const FVector Side = FVector::CrossProduct(Up,ToShip.GetSafeNormal()).GetSafeNormal();
            Look(ToShip + Side*330. - Up*50.);
            StartExposure();
            return false;
        }
        if (Phase == EPhase::Expose)
        {
            if (++Frames < 40) return false;
            if (PC.GetViewTarget() != &Pilot || Pilot.IsFlying() != (View < 2) ||
                !PC.GetHUD()->bShowHUD || (View == 2 && (Pilot.Ship->IsHidden() || !Pilot.ShipPosition().Equals(Parked,.1))))
                return Fail(TEXT("Pilot, flight state, HUD or parked vessel changed before exposure"));
            FVector Eye; FRotator Rotation;
            PC.GetPlayerViewPoint(Eye,Rotation);
            if (View < 2 && (!Eye.Equals(RequestedEye,.5)
                || Rotation.Vector().Dot(RequestedLook) < .99999))
                return Fail(TEXT("Possessed flight camera missed the fixed eye position or aim"));
#if __has_include("../SurveyVessel.h")
            if (View < 2 && (Pilot.Ship->IsHidden() || !Pilot.Camera->GetRelativeLocation().Equals(SurveyVessel::SeatEye,.1)))
                return Fail(TEXT("Cockpit view requires the visible vessel and physical pilot seat"));
#endif
            Test.AddInfo(FString::Printf(TEXT("%s actual camera %s rotation %s; altitude %.3f m AGL %.3f m; ship distance %.3f m; %s"),
                Name(), *Eye.ToString(), *Rotation.ToString(),Pilot.Altitude()*.01,Pilot.SurfaceClearance()*.01,
                FVector::Distance(Eye,Pilot.ShipPosition())*.01,Pilot.IsFlying()?TEXT("FLIGHT"):TEXT("SURFACE")));
            Image = FPaths::Combine(Dir,FString(Name())+TEXT(".png"));
            FScreenshotRequest::RequestScreenshot(Image,false,false);
            Deadline = FPlatformTime::Seconds() + 15.;
            Phase = EPhase::Write;
            return false;
        }
        if (FScreenshotRequest::IsScreenshotRequested() || IFileManager::Get().FileSize(*Image) <= 0)
        {
            if (FPlatformTime::Seconds() >= Deadline) return Fail(TEXT("Viewport PNG missing"));
            return false;
        }
        Phase = EPhase::Prepare;
        return false;
    }
private:
    enum class EPhase { Prepare, Descend, Exit, Walk, Expose, Write };
    EPhase Phase = EPhase::Prepare;
    FAutomationTestBase& Test;
    AVolcanicFieldScene& Field;
    AVolcanicFieldPilot& Pilot;
    APlayerController& PC;
    FString Dir, Image;
    FVector Parked{};
    FVector RequestedEye{}, RequestedLook{};
    FVector2D LandingSite{};
    VolcanicPilotViews::FApronView ApronView;
    uint64 LastFrame = MAX_uint64;
    int32 View = -1, Frames = 0;
    double Deadline = 0.;

    const TCHAR* Name() const
    {
        constexpr const TCHAR* PilotViewNames[] = {TEXT("V2-Approach-HUD"),TEXT("V6-Shade"),TEXT("V4-MesaTop-HUD"),
            TEXT("V3-CliffFoot"),TEXT("V5-Boundary"),TEXT("V5-ApronFade"),TEXT("V4-Rim-HUD")};
        return PilotViewNames[View];
    }
    void Key(FKey K, bool Down)
    {
        PC.InputKey(FInputKeyEventArgs::CreateSimulated(K,Down?IE_Pressed:IE_Released,Down?1.f:0.f));
    }
    void Look(const FVector& Direction)
    {
        const FVector Up = Pilot.GetActorLocation().GetSafeNormal();
        Pilot.Heading = FVector::VectorPlaneProject(Direction,Up).GetSafeNormal();
        Pilot.Pitch = FMath::RadiansToDegrees(FMath::Asin(FMath::Clamp(Direction.GetSafeNormal().Dot(Up),-1.,1.)));
    }
    void Pose(const FVector& Eye, const FVector& Aim)
    {
        RequestedEye = Eye;
        RequestedLook = (Aim-Eye).GetSafeNormal();
        Pilot.StageView(Eye,Aim);
        Pilot.Camera->FieldOfView = 65.f;
        Field.UpdateFieldDetail(Eye);
    }
    void StartExposure()
    {
        // The production V instrument adds datum altitude to the standard AGL HUD.
        Key(EKeys::V, View == 0 || View == 2 || View == 6);
        Phase = EPhase::Expose;
        Frames = 0;
    }
    bool Fail(const TCHAR* Message)
    {
        Key(EKeys::LeftControl,false);
        Key(EKeys::W,false);
        Key(EKeys::E,false);
        Key(EKeys::V,false);
        Test.AddError(FString(Name())+TEXT(": ")+Message);
        return true;
    }
};

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FVolcanicPilotViews,"TerrainLab.Meridian.PilotViews",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)
bool FVolcanicPilotViews::RunTest(const FString&)
{
    UGameViewportClient* Viewport = GEngine->GameViewport;
    UWorld* World = Viewport ? Viewport->GetWorld() : nullptr;
    if (!World || !Viewport->Viewport || World->GetOutermost()->GetName() != TEXT("/Engine/Maps/Entry")
        || !Cast<AVolcanicFieldMode>(World->GetAuthGameMode()))
    {
        AddError(TEXT("Needs a rendered -game viewport on /Engine/Maps/Entry?game=/Script/StarProject.VolcanicFieldMode"));
        return false;
    }
    APlayerController* PC = World->GetFirstPlayerController();
    AVolcanicFieldPilot* Pilot = PC ? Cast<AVolcanicFieldPilot>(PC->GetPawn()) : nullptr;
    TActorIterator<AVolcanicFieldScene> Field(World);
    if (!TestTrue(TEXT("Possessed field pilot in flight with the live survey HUD"), Field && Pilot && Pilot->IsFlying()
        && PC->GetViewTarget() == Pilot && Cast<ASurveyHUD>(PC->GetHUD()) && PC->GetHUD()->bShowHUD)) return false;
    const FString Dir = FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir()/TEXT("VolcanicPilotViews")/
        FGuid::NewGuid().ToString(EGuidFormats::Digits));
    if (!TestTrue(TEXT("Create capture directory"),IFileManager::Get().MakeDirectory(*Dir,true))) return false;
    const FIntPoint Size = Viewport->Viewport->GetSizeXY();
    AddInfo(FString::Printf(TEXT("Pilot views: %s. Viewport %dx%d; 65 degree FOV, 40 warmup frames per pose"),*Dir,Size.X,Size.Y));
    FAutomationTestFramework::Get().EnqueueLatentCommand(MakeShared<FVolcanicPilotCapture>(*this,**Field,*Pilot,*PC,Dir));
    return true;
}
#endif
