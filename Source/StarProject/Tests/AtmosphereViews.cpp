#include "Misc/AutomationTest.h"
#if WITH_DEV_AUTOMATION_TESTS
#include "../AtmosphereVisuals.h"
#include "../SurveyMode.h"
#include "../SurveyPort.h"
#include "../SurveySettlement.h"
#include "../SurveyTerrain.h"
#include "../SurveyWorld.h"
#include "Camera/CameraActor.h"
#include "Components/DirectionalLightComponent.h"
#include "Components/VolumetricCloudComponent.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "EngineUtils.h"
#include "GameFramework/HUD.h"
#include "GameFramework/PlayerController.h"
#include "HAL/FileManager.h"
#include "InputKeyEventArgs.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "Tests/AutomationCommon.h"
#include "UnrealClient.h"

// Matched atmosphere views for before/after comparison. Every camera is derived from
// terrain and star geometry, so the same command reproduces the same frames on any
// branch. Output: Saved/AtmosphereViews/<Tag>/NN_name.png, Tag from -AtmosphereViewTag=.
namespace AtmosphereViews
{
const FVector Basin = FVector(.89,.42,-.17).GetSafeNormal();      // Impact Basin, about -10 deg lat, +25 deg lon
const FVector Ridge = FVector(.94,.32,.085).GetSafeNormal();      // elongated summit north-west of the basin
constexpr double Km = 1.e5;

FVector Tangent(const FVector& Up, const FVector& V) { return (V - FVector::DotProduct(V,Up)*Up).GetSafeNormal(); }
FVector East(const FVector& Up) { return FVector::CrossProduct(FVector::ZAxisVector, Up).GetSafeNormal(); }
FVector Aim(const FVector& Up, const FVector& Heading, double PitchDeg)
{
    const double A = FMath::DegreesToRadians(PitchDeg);
    return Heading*FMath::Cos(A) + Up*FMath::Sin(A);
}
FVector AboveGround(const FVector& Dir, double Metres) { return Dir*(SurveyTerrain::GroundRadius(Dir) + Metres*100.); }
FVector AboveDatum(const FVector& Dir, double DatumKm) { return Dir*(SurveyTerrain::MeanRadius + DatumKm*Km); }

struct FView
{
    FString Name;
    FVector Eye, Forward, Up;
    TFunction<void()> Before, After; // optional reversible scene changes
    float Settle = 3.f;
};

void Delay(float Seconds, TFunction<void()> Action)
{
    FAutomationTestFramework::Get().EnqueueLatentCommand(MakeShared<FDelayedFunctionLatentCommand>(MoveTemp(Action), Seconds));
}

FString OutputDir()
{
    FString Tag = TEXT("Current");
    FParse::Value(FCommandLine::Get(), TEXT("AtmosphereViewTag="), Tag);
    return FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir()/TEXT("AtmosphereViews")/Tag);
}

// Development-only lighting harness. Moves the existing star and its light together so
// the visible photosphere and the light direction always agree; Restore puts both back.
struct FSunOverride
{
    ASurveyStar* Star = nullptr;
    FVector Location;
    FRotator LightRotation;
    void Apply(const FVector& SunDir)
    {
        Location = Star->GetActorLocation();
        LightRotation = Star->Sunlight->GetComponentRotation();
        Star->SetActorLocation(SunDir.GetSafeNormal()*Location.Size());
        Star->Sunlight->SetWorldRotation((-SunDir).Rotation());
    }
    void Restore() const
    {
        Star->SetActorLocation(Location);
        Star->Sunlight->SetWorldRotation(LightRotation);
    }
};

TArray<FView> BuildViews(UWorld* World, ASurveyStar* Star, ASurveyPlanet* Planet)
{
    TArray<FView> Views;
    const FVector Sun = Star->GetActorLocation().GetSafeNormal();
    const FVector BE = East(Basin);
    auto Add = [&](const TCHAR* Name, const FVector& Eye, const FVector& Up, const FVector& Heading, double Pitch)
    {
        FView V; V.Name = Name; V.Eye = Eye; V.Up = Up; V.Forward = Aim(Up, Heading, Pitch);
        Views.Add(MoveTemp(V));
        return &Views.Last();
    };
    // Surface.
    Add(TEXT("01_basin_ground"), AboveGround(Basin,1.8), Basin, BE, 3.);
    const FVector Approach = FMath::Lerp(Ridge, Basin, .13).GetSafeNormal();
    Add(TEXT("02_ridge_aerial_perspective"), AboveGround(Approach,400.), Approach, Tangent(Approach, Ridge-Approach), 1.5);
    if (TActorIterator<ASurveyPort> Port(World); Port)
    {
        const FVector Up = Port->GetActorLocation().GetSafeNormal();
        const FVector PE = Port->GetActorTransform().GetUnitAxis(EAxis::X);
        Add(TEXT("03_port_airport"), Port->GetActorLocation() + Up*4500. - PE*40000., Up, PE, -4.);
    }
    for (TActorIterator<ASurveySettlement> Site(World); Site; ++Site)
        if (Site->IsQuarry())
        {
            const FVector Up = Site->GetActorLocation().GetSafeNormal();
            const FVector Out = Site->GetActorTransform().GetUnitAxis(EAxis::X);
            Add(TEXT("03b_quarry04"), Site->GetActorLocation() + Up*2500. - Out*9000., Up, Out, -2.);
        }
    // Atmospheric flight above the basin floor (about -1 km datum).
    Add(TEXT("04_below_cloud_base"), AboveDatum(Basin,1.5), Basin, BE, 18.);
    Add(TEXT("05_lit_cloud_edges"), AboveDatum(Basin,2.6), Basin, FVector::CrossProduct(Basin,Tangent(Basin,Sun)), 6.);
    Add(TEXT("06_inside_cloud_layer"), AboveDatum(Basin,5.), Basin, BE, 0.);
    Add(TEXT("07_above_cloud_tops"), AboveDatum(Basin,8.5), Basin, BE, -12.);
    Add(TEXT("08_regional_30km"), AboveDatum(Basin,30.), Basin, BE, -40.);
    // Space transition.
    Add(TEXT("09_gameplay_line_40km"), AboveDatum(Basin,40.), Basin, BE, -15.);
    Add(TEXT("10_upper_atmosphere_150km"), AboveDatum(Basin,150.), Basin, BE, -45.);
    const FVector SolarTangent = FVector::CrossProduct(FVector::ZAxisVector, Sun).GetSafeNormal();
    {
        FView V; V.Name = TEXT("11_limb_140km"); V.Eye = SolarTangent*(SurveyTerrain::MeanRadius+140.*Km);
        V.Forward = (Sun-.36*SolarTangent).GetSafeNormal(); V.Up = SolarTangent;
        Views.Add(MoveTemp(V));
    }
    Add(TEXT("12_orbit_1100km"), AboveDatum(Basin,1100.), Basin, BE, -62.);
    // Cloud shadow pairs. The visual component re-applies its state every tick, so switch
    // the shadow through the state; the light is set too for the same frame.
    UAtmosphereVisualComponent* Visuals = Planet->Visuals;
    auto* Light = Star->Sunlight.Get();
    auto SetShadow = [Visuals, Light](float Strength)
    {
        if (Visuals) Visuals->State.CloudShadowStrength = Strength;
        Light->CloudShadowOnSurfaceStrength = Strength;
        Light->MarkRenderStateDirty();
    };
    const float Strength = Visuals ? Visuals->State.CloudShadowStrength : Light->CloudShadowOnSurfaceStrength;
    const FVector Low = AboveDatum(Basin, .2);
    for (const bool bShadow : {false, true})
    {
        // Straight down from 2.2 km above datum: the camera of StarProject.Atmosphere.BasinShadow.
        FView V; V.Name = bShadow ? TEXT("13_cloud_shadow_on") : TEXT("13_cloud_shadow_off");
        V.Eye = Basin*(SurveyTerrain::MeanRadius+2.2e5); V.Forward = -Basin; V.Up = FVector::ZAxisVector;
        V.Before = [SetShadow,bShadow,Strength]{ SetShadow(bShadow ? Strength : 0.f); };
        V.After = [SetShadow,Strength]{ SetShadow(Strength); };
        Views.Add(MoveTemp(V));
        // Oblique, across the basin floor toward the rim, where the pattern reads at distance.
        FView* O = Add(bShadow ? TEXT("13b_cloud_shadow_oblique_on") : TEXT("13b_cloud_shadow_oblique_off"),
            Low, Basin, BE, -14.);
        O->Before = [SetShadow,bShadow,Strength]{ SetShadow(bShadow ? Strength : 0.f); };
        O->After = [SetShadow,Strength]{ SetShadow(Strength); };
    }
    // Visual presets (rendering states, not weather): same ground and distance cameras as 01/02.
    if (Visuals)
    {
        using AtmosphereVisuals::EPreset;
        for (const EPreset P : {EPreset::Clear, EPreset::Haze, EPreset::Dust, EPreset::Overcast})
        {
            const FString Tag = FString(AtmosphereVisuals::PresetName(P)).ToLower();
            for (int32 Shot = 0; Shot < 2; ++Shot)
            {
                FView* V = Shot == 0
                    ? Add(*(TEXT("14_") + Tag + TEXT("_basin_ground")), AboveGround(Basin,1.8), Basin, BE, 3.)
                    : Add(*(TEXT("14_") + Tag + TEXT("_basin_from_2km")), AboveDatum(Basin,1.), Basin, BE, -6.);
                V->Before = [Visuals,P]{ Visuals->ApplyPreset(P); };
                V->After = [Visuals]{ Visuals->ApplyPreset(EPreset::Authored); };
            }
        }
    }
    // Low sun: 7 deg above the basin's eastern horizon. Looking east the clouds are backlit,
    // looking west they are front-lit.
    auto Sunset = MakeShared<FSunOverride>();
    Sunset->Star = Star;
    const FVector LowSun = Aim(Basin, BE, 7.);
    struct FLowSunView { const TCHAR* Name; FVector Heading; double Alt, Pitch; };
    const FLowSunView LowSunViews[] = {
        {TEXT("15_low_sun_backlit"), BE, 1.5, 10.},
        {TEXT("15_low_sun_frontlit"), -BE, 1.5, 10.},
        {TEXT("15_low_sun_above_tops"), BE, 9., -6.}};
    for (const FLowSunView& L : LowSunViews)
    {
        FView* V = Add(L.Name, AboveDatum(Basin,L.Alt), Basin, L.Heading, L.Pitch);
        V->Before = [Sunset,LowSun]{ Sunset->Apply(LowSun); };
        V->After = [Sunset]{ Sunset->Restore(); };
    }
    return Views;
}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAtmosphereMatchedViews, "StarProject.Atmosphere.Visual.MatchedViews",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)
bool FAtmosphereMatchedViews::RunTest(const FString&)
{
    namespace AV = AtmosphereViews;
    UWorld* World = GEngine->GameViewport ? GEngine->GameViewport->GetWorld() : nullptr;
    if (!TestNotNull(TEXT("Game world"), World)) return false;
    TActorIterator<ASurveyPlanet> Planet(World);
    TActorIterator<ASurveyStar> Star(World);
    APlayerController* PC = World->GetFirstPlayerController();
    if (!Planet || !Star || !PC) { AddError(TEXT("Missing survey world")); return false; }
    const FString Dir = AV::OutputDir();
    IFileManager::Get().MakeDirectory(*Dir, true);
    // Volumetric cloud shaders take minutes to compile on a cold cache; until they finish the
    // renderer draws no clouds at all, which would silently corrupt the comparison.
    ADD_LATENT_AUTOMATION_COMMAND(FWaitForShadersToFinishCompilingInGame);
    auto* Camera = World->SpawnActor<ACameraActor>();
    AActor* Previous = PC->GetViewTarget();
    AHUD* Hud = PC->GetHUD();
    const bool bHud = Hud && Hud->bShowHUD;
    if (Hud) Hud->bShowHUD = false;
    PC->SetViewTarget(Camera);
    const FVector StarLocation = Star->GetActorLocation();
    const FRotator LightRotation = Star->Sunlight->GetComponentRotation();
    const float ShadowStrength = Star->Sunlight->CloudShadowOnSurfaceStrength;
    for (const AV::FView& View : AV::BuildViews(World, *Star, *Planet))
    {
        AV::Delay(.05f, [Camera, View]
        {
            if (View.Before) View.Before();
            Camera->SetActorLocationAndRotation(View.Eye, FRotationMatrix::MakeFromXZ(View.Forward, View.Up).Rotator());
        });
        AV::Delay(View.Settle, [Dir, Name = View.Name]
        {
            FScreenshotRequest::RequestScreenshot(Dir/(Name + TEXT(".png")), false, false);
        });
        AV::Delay(.4f, [After = View.After]{ if (After) After(); });
    }
    ASurveyStar* StarActor = *Star;
    ASurveyPlanet* PlanetActor = *Planet;
    AV::Delay(.1f, [this, PC, Previous, Hud, bHud, Camera, StarActor, PlanetActor, StarLocation, LightRotation, ShadowStrength]
    {
        PC->SetViewTarget(Previous);
        if (Hud) Hud->bShowHUD = bHud;
        Camera->Destroy();
        TestTrue(TEXT("Star position restored after lighting harness"), StarActor->GetActorLocation().Equals(StarLocation, 1.));
        TestTrue(TEXT("Light direction restored"), StarActor->Sunlight->GetComponentRotation().Equals(LightRotation, .01));
        TestEqual(TEXT("Cloud shadow strength restored"), StarActor->Sunlight->CloudShadowOnSurfaceStrength, ShadowStrength);
        if (UAtmosphereVisualComponent* Visuals = PlanetActor->Visuals)
            TestTrue(TEXT("Visual state back to the authored preset"), Visuals->GetPreset() == AtmosphereVisuals::EPreset::Authored
                && Visuals->State.CloudShadowStrength == AtmosphereVisuals::MakePreset(AtmosphereVisuals::EPreset::Authored).CloudShadowStrength);
    });
    return true;
}

// The player-controlled version of the ascent: board the real vessel with the real keys,
// climb with Space+Shift through the cloud layer to beyond the 40 km gameplay line and
// capture what the pilot sees at fixed datum altitudes.
namespace AtmosphereViews
{
void Key(APlayerController* PC, FKey K, bool Down)
{
    PC->InputKey(FInputKeyEventArgs::CreateSimulated(K, Down ? IE_Pressed : IE_Released, Down ? 1.f : 0.f));
}
class FPilotAscent : public IAutomationLatentCommand
{
public:
    FPilotAscent(FAutomationTestBase* InTest, APlayerController* InPC, ASurveyPawn* InPilot)
        : Test(InTest), PC(InPC), Pilot(InPilot), Dir(OutputDir()/TEXT("Pilot")) { IFileManager::Get().MakeDirectory(*Dir,true); }
    virtual bool Update() override
    {
        const double DatumKm = (Pilot->GetActorLocation().Size() - SurveyTerrain::MeanRadius)/Km;
        MaxKm = FMath::Max(MaxKm, DatumKm);
        static const double Marks[] = {.5, 3., 5., 7.5, 15., 40.};
        if (Next < UE_ARRAY_COUNT(Marks) && DatumKm >= Marks[Next])
        {
            FScreenshotRequest::RequestScreenshot(Dir/FString::Printf(TEXT("pilot_%02d_%gkm.png"), Next, Marks[Next]), false, false);
            ++Next;
        }
        const double Elapsed = FPlatformTime::Seconds() - Start;
        if (Next < UE_ARRAY_COUNT(Marks) && Elapsed < 90.) return false;
        Test->TestTrue(TEXT("Pilot climbed through the cloud layer beyond the 40 km line"), MaxKm > 40.);
        Test->TestTrue(TEXT("Still flying after the climb"), Pilot->IsFlying());
        return true;
    }
private:
    FAutomationTestBase* Test;
    APlayerController* PC;
    ASurveyPawn* Pilot;
    FString Dir;
    double Start = FPlatformTime::Seconds(), MaxKm = -10.;
    int32 Next = 0;
};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAtmospherePilotAscent, "StarProject.Atmosphere.Visual.PilotAscent",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)
bool FAtmospherePilotAscent::RunTest(const FString&)
{
    namespace AV = AtmosphereViews;
    APlayerController* PC = GEngine->GameViewport ? GEngine->GameViewport->GetWorld()->GetFirstPlayerController() : nullptr;
    ASurveyPawn* Pilot = PC ? Cast<ASurveyPawn>(PC->GetPawn()) : nullptr;
    if (!TestNotNull(TEXT("Pilot"), Pilot)) return false;
    const FVector Start = Pilot->GetActorLocation(), ShipStart = Pilot->ShipPosition();
    ADD_LATENT_AUTOMATION_COMMAND(FWaitForShadersToFinishCompilingInGame);
    AV::Delay(.05f, [PC]{ AV::Key(PC, EKeys::E, true); });
    AV::Delay(.25f, [this, PC, Pilot]
    {
        AV::Key(PC, EKeys::E, false);
        TestTrue(TEXT("Boarded the vessel with the interaction key"), Pilot->IsFlying());
        // Same developer reposition as StarProject.Atmosphere.BasinLaunch: hover over the basin floor.
        Pilot->SetActorLocation(AV::Basin*(SurveyTerrain::GroundRadius(AV::Basin)+220.));
        AV::Key(PC, EKeys::SpaceBar, true);
        AV::Key(PC, EKeys::LeftShift, true);
    });
    ADD_LATENT_AUTOMATION_COMMAND(AV::FPilotAscent(this, PC, Pilot));
    // Put the vessel back on its pad, let it come to rest, then leave it with the real key so
    // the next test starts on foot beside the ship, as it would without this one.
    AV::Delay(.1f, [PC, Pilot, ShipStart]
    {
        AV::Key(PC, EKeys::SpaceBar, false);
        AV::Key(PC, EKeys::LeftShift, false);
        Pilot->SetActorLocation(ShipStart);
    });
    AV::Delay(2.f, [PC]{ AV::Key(PC, EKeys::E, true); });
    AV::Delay(.25f, [this, PC, Pilot, Start]
    {
        AV::Key(PC, EKeys::E, false);
        TestFalse(TEXT("Left the vessel on its pad"), Pilot->IsFlying());
        Pilot->SetActorLocation(Start);
    });
    return true;
}
#endif
