#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "../Prototype/VolcanicFieldScene.h"
#include "../SurveyWorld.h"
#include "../SurveyTerrain.h"
#include "ProceduralMeshComponent.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "GameFramework/GameModeBase.h"
#include "GameFramework/HUD.h"
#include "GameFramework/PlayerController.h"
#include "HAL/FileManager.h"
#include "Misc/App.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "RHIStats.h"
#include "UnrealClient.h"

namespace VolcanicFieldViews
{
struct FView
{
    const TCHAR* Name;
    FVector Eye, Aim;
};

FVector AboveBase(double E, double N, double HeightM)
{
    return AVolcanicFieldScene::SitePosition(E, N, HeightM - AVolcanicFieldScene::ReliefMeters(E, N));
}

TArray<FView> MakeViews()
{
    // Locate the halfway point on the southern scarp without depending on mesh resolution.
    const double East = 27400., North = 15350.;
    const double HalfRelief = .5 * AVolcanicFieldScene::ReliefMeters(East, North);
    double Inside = North, Outside = North - 3000.;
    for (int32 I = 0; I < 36; ++I)
    {
        const double Mid = (Inside + Outside) * .5;
        if (AVolcanicFieldScene::ReliefMeters(East, Mid) > HalfRelief) Inside = Mid;
        else Outside = Mid;
    }
    const double Lip = (Inside + Outside) * .5;
    const FVector Aim = AboveBase(East, Lip, HalfRelief);
    return {
        {TEXT("V1"), AboveBase(East, Lip - 10000., 3000.), Aim},
        {TEXT("V2"), AboveBase(East, Lip - 500., HalfRelief), Aim},
    };
}

// Compare the same visible, undisplaced ground in the enabled and disabled V1 captures.
bool SaveNativeProbes(AVolcanicFieldScene& Site, const FView& View, const FString& Folder)
{
    auto EastNorth = [](FVector P) { return FVector2D(P.Y,P.Z)*(SurveyTerrain::MeanRadius*.01/P.X); };
    const FVector2D Lo = EastNorth(SurveyTerrain::Vertex(0,95,94));
    const FVector2D Hi = EastNorth(SurveyTerrain::Vertex(0,96,95));
    auto* PC = Site.GetWorld()->GetFirstPlayerController();
    int32 Width = 0, Height = 0, Inside = 0, Controls = 0;
    PC->GetViewportSize(Width,Height);
    FString Csv = TEXT("Region,X,Y,EastM,NorthM\n");
    const FCollisionQueryParams Query(SCENE_QUERY_STAT(VolcanicViewSamples),true);
    for (int32 Y=-10; Y<50; ++Y)
    {
        for (int32 X=-10; X<50; ++X)
        {
            const FVector2D UV((X+.5)/40.,(Y+.5)/40.);
            const bool InCell = UV.X>0. && UV.X<1. && UV.Y>0. && UV.Y<1.;
            const FVector2D M = Lo+UV*(Hi-Lo);
            if (Site.ReliefMeters(M.X,M.Y)>.00001) continue;
            const FVector At = Site.SitePosition(M.X,M.Y,0.);
            FVector2D Pixel;
            if (!PC->ProjectWorldLocationToScreen(At,Pixel) || Pixel.X<4 || Pixel.Y<4
                || Pixel.X>Width-5 || Pixel.Y>Height-5) continue;
            FHitResult Hit;
            if (!Site.GetWorld()->LineTraceSingleByChannel(Hit,View.Eye,At+(At-View.Eye).GetSafeNormal()*5000.,
                ECC_GameTraceChannel1,Query) || FVector::Distance(Hit.ImpactPoint,At)>100.
                || Hit.GetActor()!=&Site || (Hit.GetComponent()==Site.SurfaceMesh())!=InCell) continue;
            Csv += FString::Printf(TEXT("%s,%d,%d,%.2f,%.2f\n"),InCell?TEXT("Cell"):TEXT("Surrounding"),
                FMath::RoundToInt(Pixel.X),FMath::RoundToInt(Pixel.Y),M.X,M.Y);
            if (InCell) ++Inside;
            else ++Controls;
        }
    }
    const bool bSaved = FFileHelper::SaveStringToFile(Csv,*FPaths::Combine(Folder,TEXT("V1-NativeProbes.csv")));
    UE_LOG(LogTemp,Display,TEXT("Projected visible native-ground probes: %d inside, %d outside"),Inside,Controls);
    return bSaved && Inside>=20 && Controls>=20;
}

class FMeasure : public IAutomationLatentCommand
{
public:
    FMeasure(FAutomationTestBase& InTest, AVolcanicFieldScene* InSite, ACameraActor* InCamera, FView InView,
             bool bInEnabled, int32 InPass, FString InDir)
        : Test(InTest), Site(InSite), Camera(InCamera), View(InView), bEnabled(bInEnabled), Pass(InPass), Dir(MoveTemp(InDir)) {}

    bool Update() override
    {
        if (Tick == 0)
        {
            Site->SetGroupEnabled(bEnabled);
            Camera->SetActorLocationAndRotation(View.Eye,
                FRotationMatrix::MakeFromXZ(View.Aim - View.Eye, View.Eye.GetSafeNormal()).Rotator());
            Site->UpdateFieldDetail(View.Eye);
        }
        if (++Tick <= 48) return false;
        // Measure actual game frames after camera/LOD, exposure and render-thread state have settled.
        if (Durations.Num() < 96)
        {
            if (LastFrame != GFrameCounter)
            {
                LastFrame = GFrameCounter;
                const double Ms = FApp::GetDeltaTime() * 1000.;
                const int32 Calls = GNumDrawCallsRHI[0];
                Durations.Add(Ms);
                Draws.Add(Calls);
                Csv += FString::Printf(TEXT("%llu,%.5f,%d\n"), LastFrame, Ms, Calls);
            }
            return false;
        }
        const FString Tag = FString::Printf(TEXT("%s-%s-%d"), View.Name, bEnabled ? TEXT("Group") : TEXT("Base"), Pass);
        if (!bWritten)
        {
            Test.TestTrue(TEXT("Render samples written"), FFileHelper::SaveStringToFile(Csv, *FPaths::Combine(Dir, Tag + TEXT(".csv"))));
            Durations.Sort();
            Draws.Sort();
            Test.TestTrue(TEXT("RHI counted draws"), Draws[47] > 0);
            Test.AddInfo(FString::Printf(TEXT("%s: 96 frames, median %.3f ms, p95 %.3f ms, median %d draws. Eye %s, Aim %s"),
                *Tag, (Durations[47] + Durations[48]) * .5, Durations[91], Draws[47], *View.Eye.ToString(), *View.Aim.ToString()));
            bWritten = true;
            if (Pass == 0)
            {
                if (bEnabled && FString(View.Name)==TEXT("V1"))
                    Test.TestTrue(TEXT("Captured unobstructed native ground in and around the field cell"),
                        SaveNativeProbes(*Site,View,Dir));
                Image = FPaths::Combine(Dir, Tag + TEXT(".png"));
                FScreenshotRequest::RequestScreenshot(Image, false, false);
                Deadline = FPlatformTime::Seconds() + 15.;
                return false;
            }
        }
        if (!Image.IsEmpty() && (FScreenshotRequest::IsScreenshotRequested() || IFileManager::Get().FileSize(*Image) <= 0))
        {
            if (FPlatformTime::Seconds() < Deadline) return false;
            Test.AddError(TEXT("Screenshot missing: ") + Image);
        }
        return true;
    }
private:
    FAutomationTestBase& Test;
    AVolcanicFieldScene* Site;
    ACameraActor* Camera;
    FView View;
    bool bEnabled;
    int32 Pass;
    FString Dir, Image, Csv = TEXT("Frame,Milliseconds,DrawCalls\n");
    TArray<double> Durations;
    TArray<int32> Draws;
    int32 Tick = 0;
    uint64 LastFrame = 0;
    bool bWritten = false;
    double Deadline = 0.;
};
}

// Opt-in viewport benchmark; normal gameplay and the regular automation suite never start it.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FVolcanicFieldViews, "TerrainLab.Meridian.FixedViews",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)
bool FVolcanicFieldViews::RunTest(const FString&)
{
    using namespace VolcanicFieldViews;
    UGameViewportClient* Viewport = GEngine->GameViewport;
    UWorld* World = Viewport ? Viewport->GetWorld() : nullptr;
    if (!World || World->GetOutermost()->GetName() != TEXT("/Engine/Maps/Entry") ||
        !World->GetAuthGameMode() || World->GetAuthGameMode()->GetClass() != AGameModeBase::StaticClass())
    {
        AddError(TEXT("Run with a rendered game viewport on /Engine/Maps/Entry and Engine.GameModeBase."));
        return false;
    }
    APlayerController* PC = World->GetFirstPlayerController();
    if (!TestNotNull(TEXT("View controller"), PC)) return false;
    const FIntPoint Resolution = Viewport->Viewport->GetSizeXY();
    AddInfo(FString::Printf(TEXT("Rendered game viewport %d x %d, horizontal FOV 65 degrees, 48 warmup and 96 measured frames per block"),
        Resolution.X, Resolution.Y));
    auto* Site = World->SpawnActor<AVolcanicFieldScene>();
    auto* Star = World->SpawnActor<ASurveyStar>(ASurveyStar::InitialPosition(), FRotator::ZeroRotator);
    auto* Camera = World->SpawnActor<ACameraActor>();
    if (!TestNotNull(TEXT("Terrain scene"), Site) || !TestNotNull(TEXT("Star"), Star) || !TestNotNull(TEXT("Camera"), Camera)) return false;
    Camera->GetCameraComponent()->FieldOfView = 65.f;
    Camera->GetCameraComponent()->bConstrainAspectRatio = false;
    AActor* Previous = PC->GetViewTarget();
    AHUD* Hud = PC->GetHUD();
    const bool bShowHUD = Hud && Hud->bShowHUD;
    if (Hud) Hud->bShowHUD = false;
    PC->SetViewTarget(Camera);
    const FString Dir = FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / TEXT("VolcanicFieldViews") /
        FGuid::NewGuid().ToString(EGuidFormats::Digits));
    AddInfo(TEXT("Fixed view evidence: ") + Dir);
    IFileManager::Get().MakeDirectory(*Dir, true);
    auto& Framework = FAutomationTestFramework::Get();
    for (const FView& View : MakeViews())
    {
        for (int32 Pass = 0; Pass < 2; ++Pass)
        {
            // Reverse the order on pass 2 to reduce the effect of thermal and cache drift.
            for (bool bEnabled : {Pass != 0, Pass == 0})
                Framework.EnqueueLatentCommand(MakeShared<FMeasure>(*this, Site, Camera, View, bEnabled, Pass, Dir));
        }
    }
    Framework.EnqueueLatentCommand(MakeShared<FDelayedFunctionLatentCommand>([=]
    {
        PC->SetViewTarget(Previous);
        if (Hud) Hud->bShowHUD = bShowHUD;
        Camera->Destroy();
        Star->Destroy();
        Site->Destroy();
    }, .1f));
    return true;
}
#endif
