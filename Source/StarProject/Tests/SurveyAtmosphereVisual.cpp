#include "Misc/AutomationTest.h"
#if WITH_DEV_AUTOMATION_TESTS
#include "../SurveyTerrain.h"
#include "../SurveyWorld.h"
#include "Camera/CameraActor.h"
#include "Components/DirectionalLightComponent.h"
#include "Components/SkyAtmosphereComponent.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "EngineUtils.h"
#include "GameFramework/HUD.h"
#include "GameFramework/PlayerController.h"
#include "UnrealClient.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSurveyAtmosphereVisual, "StarProject.Atmosphere.SkyViews",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FSurveyAtmosphereVisual::RunTest(const FString&)
{
    UWorld* World=GEngine->GameViewport ? GEngine->GameViewport->GetWorld() : nullptr;
    if (!TestNotNull(TEXT("Game viewport world"),World)) return false;
    TActorIterator<ASurveyPlanet> Planet(World);
    TActorIterator<ASurveyStar> Star(World);
    if (!Planet || !Star) { AddError(TEXT("Missing survey system")); return false; }
    const auto* Sky=Planet->Atmosphere.Get();
    if (!TestNotNull(TEXT("Native atmosphere"),Sky)) return false;
    TestTrue(TEXT("Atmosphere shares planet centre"),Sky->TransformMode==ESkyAtmosphereTransformMode::PlanetCenterAtComponentTransform);
    TestTrue(TEXT("Gas column spans the terrain radius"),Sky->BottomRadius<1500.f && Sky->BottomRadius+Sky->AtmosphereHeight>1500.f);
    TestTrue(TEXT("Meridian molecular scale height in kilometres"),Sky->RayleighExponentialDistribution>20.f && Sky->RayleighExponentialDistribution<26.f);
    TestTrue(TEXT("Shorter waves scatter more strongly"),Sky->RayleighScattering.B>Sky->RayleighScattering.G && Sky->RayleighScattering.G>Sky->RayleighScattering.R);
    TestTrue(TEXT("Existing star illuminates the atmosphere"),Star->Sunlight->IsUsedAsAtmosphereSunLight());
    auto* PC=World->GetFirstPlayerController();
    if (!PC) return false;
    auto* Camera=World->SpawnActor<ACameraActor>();
    auto* Previous=PC->GetViewTarget();
    auto* Hud=PC->GetHUD();
    const bool bShowHud=Hud && Hud->bShowHUD;
    if (Hud) Hud->bShowHUD=false;
    PC->SetViewTarget(Camera);
    auto Delay=[](float Seconds,TFunction<void()> Action)
    {
        FAutomationTestFramework::Get().EnqueueLatentCommand(
            MakeShared<FDelayedFunctionLatentCommand>(MoveTemp(Action),Seconds));
    };
    auto Frame=[&](const TCHAR* Name,FVector Eye,FVector Aim,FVector Up)
    {
        Delay(.1f,[=]{Camera->SetActorLocationAndRotation(Eye,FRotationMatrix::MakeFromXZ(Aim,Up).Rotator());});
        Delay(1.f,[=]{FScreenshotRequest::RequestScreenshot(FString(Name),false,false);});
    };
    const double R=SurveyTerrain::MeanRadius;
    const FVector Sun=Star->GetActorLocation().GetSafeNormal();
    const FVector SolarTangent=FVector::CrossProduct(FVector::ZAxisVector,Sun).GetSafeNormal();
    const FVector Orbit=(SolarTangent+.45*Sun).GetSafeNormal()*R*2.7;
    Frame(TEXT("MeridianAtmosphereOrbit.png"),Orbit,-Orbit,FVector::ZAxisVector);
    const FVector Limb=SolarTangent*(R+140.e5);
    Frame(TEXT("MeridianAtmosphereLimb.png"),Limb,Sun-.36*SolarTangent,SolarTangent);
    const FVector Approach=FVector(R+300000.,-500000.,-80000.);
    Frame(TEXT("MeridianAtmosphereApproach.png"),Approach,FVector(R,0.,0.)-Approach,FVector::XAxisVector);
    Delay(.1f,[=]{PC->SetViewTarget(Previous); if (Hud) Hud->bShowHUD=bShowHud; Camera->Destroy();});
    return true;
}
#endif
