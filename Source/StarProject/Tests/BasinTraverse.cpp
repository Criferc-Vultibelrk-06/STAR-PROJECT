#include "Misc/AutomationTest.h"
#if WITH_DEV_AUTOMATION_TESTS
#include "../SurveyWorld.h"
#include "../SurveyTerrain.h"
#include "../SurveyMode.h"
#include "Camera/CameraActor.h"
#include "Components/VolumetricCloudComponent.h"
#include "Components/DirectionalLightComponent.h"
#include "DynamicRHI.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "EngineUtils.h"
#include "GameFramework/HUD.h"
#include "GameFramework/PlayerController.h"
#include "HAL/FileManager.h"
#include "InputKeyEventArgs.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "UnrealClient.h"

namespace
{
const FVector Basin = FVector(.89,.42,-.17).GetSafeNormal();
constexpr int Frames = 360;
void Key(APlayerController* PC, FKey K, bool Down)
{
    PC->InputKey(FInputKeyEventArgs::CreateSimulated(K, Down ? IE_Pressed : IE_Released, Down ? 1.f : 0.f));
}

// Same camera samples for every lighting configuration. Step through altitude
// with continuous pitch and zero velocity at the ends of each cinematic leg.
double PlaceCamera(ACameraActor* Camera, int Frame)
{
    const double Floor = SurveyTerrain::GroundRadius(Basin) * .00001;
    const double R = SurveyTerrain::MeanRadius * .00001;
    const double Heights[] = {Floor-R+.002, 3., 7., 40., 1100.};
    const double Pitches[] = {12., 8., -6., -32., -76.};
    const int Leg = FMath::Min(Frame / 90, 3);
    const double Alpha = FMath::SmoothStep(0., 1., (Frame-Leg*90)/90.);
    const double Alt = FMath::Lerp(Heights[Leg], Heights[Leg+1], Alpha);
    const double Angle = FMath::DegreesToRadians(FMath::Lerp(Pitches[Leg], Pitches[Leg+1], Alpha));
    const FVector East = FVector::CrossProduct(FVector::ZAxisVector, Basin).GetSafeNormal();
    const FVector Aim = East*FMath::Cos(Angle) + Basin*FMath::Sin(Angle);
    Camera->SetActorLocationAndRotation(Basin*((Alt+R)*1.e5), FRotationMatrix::MakeFromXZ(Aim,Basin).Rotator());
    return Alt;
}

class FCloudRoute : public IAutomationLatentCommand
{
public:
    FCloudRoute(FAutomationTestBase* InTest,APlayerController* InPC,ASurveyPlanet* Planet)
        : Test(InTest), PC(InPC), Cloud(Planet->Clouds), Original(InPC->GetViewTarget()),
          Dir(FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir()/TEXT("CloudTraverse")))
    {
        Camera = PC->GetWorld()->SpawnActor<ACameraActor>();
        PC->SetViewTarget(Camera);
        if (auto* HUD=PC->GetHUD()) { ShowHUD=HUD->bShowHUD; HUD->bShowHUD=false; }
        IFileManager::Get().MakeDirectory(*Dir,true);
        Capture=FParse::Param(FCommandLine::Get(),TEXT("CloudFilm"));
        Csv=TEXT("pass,frame,datum_km,frame_ms,gpu_ms\n");
        PlaceCamera(Camera,0);
        Cloud->SetVisibility(false);
    }
    virtual bool Update() override
    {
        if (++Frame < 0) return false;
        const double Alt=PlaceCamera(Camera,FMath::Min(Frame,Frames));
        if (Pass<2 && Frame>0 && Frame<=Frames)
        {
            Csv+=FString::Printf(TEXT("%d,%d,%.5f,%.4f,%.4f\n"),Pass,Frame,Alt,
                FApp::GetDeltaTime()*1000., FPlatformTime::ToMilliseconds(RHIGetGPUFrameCycles()));
        }
        if (Pass==2 && Frame<=Frames && Frame%2==0)
        {
            const FString Path=Dir/FString::Printf(TEXT("flight_%03d.png"),Frame/2);
            FScreenshotRequest::RequestScreenshot(Path,false,false);
        }
        if (Frame<Frames+2) return false; // Let the viewport finish the final screenshot before restoring its view.
        if (++Pass < (Capture ? 3 : 2))
        {
            Frame=-90;
            Cloud->SetVisibility(true);
            PlaceCamera(Camera,0);
            return false;
        }
        Cloud->SetVisibility(true);
        PC->SetViewTarget(Original);
        if (auto* HUD=PC->GetHUD()) HUD->bShowHUD=ShowHUD;
        Camera->Destroy();
        Test->TestTrue(TEXT("Wrote per-frame benchmark"),FFileHelper::SaveStringToFile(Csv,*(Dir/TEXT("timings.csv"))));
        return true;
    }
private:
    FAutomationTestBase* Test;
    APlayerController* PC;
    UVolumetricCloudComponent* Cloud;
    AActor* Original;
    ACameraActor* Camera;
    FString Dir,Csv;
    int Frame=-90,Pass=0;
    bool ShowHUD=false,Capture=false;
};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBasinTraverse,"StarProject.Atmosphere.BasinTraverse",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)
bool FBasinTraverse::RunTest(const FString&)
{
    auto* World=GEngine->GameViewport ? GEngine->GameViewport->GetWorld() : nullptr;
    if (!World) return false;
    TActorIterator<ASurveyPlanet> Planet(World);
    TActorIterator<ASurveyStar> Star(World);
    if (!Planet || !Star) {AddError(TEXT("Missing survey world"));return false;}
    auto* Cloud=Planet->Clouds.Get();
    if (!TestNotNull(TEXT("Volume and shadow material"),Cloud ? Cloud->GetMaterial() : nullptr)) return false;
    // M_MeridianCloud (driven by UAtmosphereVisualComponent) when it is available; M_BasinCloud otherwise.
    const FString Base=Cloud->GetMaterial()->GetMaterial() ? Cloud->GetMaterial()->GetMaterial()->GetName() : FString();
    TestTrue(TEXT("Uses authored volume"),Base==TEXT("M_MeridianCloud") || Base==TEXT("M_BasinCloud"));
    TestTrue(TEXT("Casts cloud shadows on terrain"),Star->Sunlight->bCastCloudShadows && Star->Sunlight->CloudShadowOnSurfaceStrength>0);
    TestTrue(TEXT("3 to 7 km above datum"),Cloud->LayerBottomAltitude==5.f && Cloud->LayerHeight==4.f);
    ADD_LATENT_AUTOMATION_COMMAND(FCloudRoute(this,World->GetFirstPlayerController(),*Planet));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBasinFlight,"StarProject.Atmosphere.BasinLaunch",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)
bool FBasinFlight::RunTest(const FString&)
{
    auto* PC=GEngine->GameViewport ? GEngine->GameViewport->GetWorld()->GetFirstPlayerController() : nullptr;
    auto* Pilot=PC ? Cast<ASurveyPawn>(PC->GetPawn()) : nullptr;
    if (!TestNotNull(TEXT("Pilot"),Pilot)) return false;
    const FVector Start=Pilot->GetActorLocation();
    const FVector ShipStart=Pilot->ShipPosition();
    Key(PC,EKeys::E,true);
    auto After=[](float Delay,TFunction<void()> Action){
        FAutomationTestFramework::Get().EnqueueLatentCommand(MakeShared<FDelayedFunctionLatentCommand>(MoveTemp(Action),Delay));
    };
    After(.25f,[=,this]{
        Key(PC,EKeys::E,false);
        TestTrue(TEXT("Boarded vessel"),Pilot->IsFlying());
        Pilot->SetActorLocation(Basin*(SurveyTerrain::GroundRadius(Basin)+220.));
        Key(PC,EKeys::SpaceBar,true);
        Key(PC,EKeys::LeftShift,true);
    });
    After(35.f,[=,this]{
        Key(PC,EKeys::SpaceBar,false);
        Key(PC,EKeys::LeftShift,false);
        TestTrue(TEXT("Uninterrupted ascent beyond 40 km and into orbital view"),Pilot->GetActorLocation().Size()>SurveyTerrain::MeanRadius+200.e5);
        TestTrue(TEXT("Remains in flight"),Pilot->IsFlying());
        Pilot->SetActorLocation(ShipStart);
        Key(PC,EKeys::E,true);
    });
    After(.25f,[=]{ Key(PC,EKeys::E,false); Pilot->SetActorLocation(Start); });
    return true;
}
// Keep the camera below the cloud base and pointed at terrain; only change
// the light's surface-shadow multiplier for the reference pair.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBasinShadow,"StarProject.Atmosphere.BasinShadow",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)
bool FBasinShadow::RunTest(const FString&)
{
    auto* World=GEngine->GameViewport ? GEngine->GameViewport->GetWorld() : nullptr;
    if (!World) return false;
    TActorIterator<ASurveyStar> Star(World);
    if (!Star) return false;
    auto* Light=Star->Sunlight.Get();
    auto* PC=World->GetFirstPlayerController();
    auto* Old=PC->GetViewTarget();
    auto* Camera=World->SpawnActor<ACameraActor>();
    Camera->SetActorLocationAndRotation(Basin*(SurveyTerrain::MeanRadius+2.2e5),
        FRotationMatrix::MakeFromXZ(-Basin,FVector::ZAxisVector).Rotator());
    PC->SetViewTarget(Camera);
    auto* Hud=PC->GetHUD();
    bool Visible=Hud && Hud->bShowHUD;
    if(Hud) Hud->bShowHUD=false;
    const float Strength=Light->CloudShadowOnSurfaceStrength;
    auto Apply=[Light](float Value){ Light->CloudShadowOnSurfaceStrength=Value; Light->MarkRenderStateDirty(); };
    const FString Dir=FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir()/TEXT("CloudTraverse"));
    IFileManager::Get().MakeDirectory(*Dir,true);
    auto After=[](float Seconds,TFunction<void()> Action){
        FAutomationTestFramework::Get().EnqueueLatentCommand(MakeShared<FDelayedFunctionLatentCommand>(MoveTemp(Action),Seconds));
    };
    Apply(0.f);
    After(2.f,[=]{FScreenshotRequest::RequestScreenshot(Dir/TEXT("shadow_off.png"),false,false);});
    After(.3f,[=]{Apply(Strength);});
    After(2.f,[=]{FScreenshotRequest::RequestScreenshot(Dir/TEXT("shadow_on.png"),false,false);});
    After(.3f,[=]{PC->SetViewTarget(Old); if(Hud) Hud->bShowHUD=Visible; Camera->Destroy();});
    return true;
}
#endif
