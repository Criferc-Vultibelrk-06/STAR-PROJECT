#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "../Prototype/VolcanicFieldScene.h"
#include "../SurveyWorld.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "GameFramework/GameModeBase.h"
#include "GameFramework/PlayerController.h"
#include "HAL/FileManager.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "UnrealClient.h"

namespace MovingVolcanicField
{
using FField = AVolcanicFieldScene;
struct FMotion
{
    FVector Eye, Aim;
    FString Tag;
};

FVector AboveNative(double East, double North, double M)
{
    return FField::SitePosition(East,North,M-FField::ReliefMeters(East,North));
}

// Render authored geometry from the camera changes used on the approach and on foot.
// Hold the eye fixed for a pair at the actual distance threshold to isolate LOD effects.
class FPass : public IAutomationLatentCommand
{
public:
    FPass(FAutomationTestBase& InTest) : Test(InTest) {}
    bool Update() override
    {
        if (GFrameCounter == LastFrame) return false;
        LastFrame = GFrameCounter;
        if (!Field && !Begin()) return true;
        if (Step == Motion.Num())
        {
            Test.TestTrue(TEXT("Visited the approaching LOD boundary"), SwitchStep != INDEX_NONE);
            Test.TestTrue(TEXT("Trajectory CSV written"),FFileHelper::SaveStringToFile(Trajectory,*FPaths::Combine(Dir,TEXT("Trajectory.csv"))));
            Controller->SetViewTarget(Previous);
            Camera->Destroy(); Star->Destroy(); Field->Destroy();
            return true;
        }
        const FMotion& M = Motion[Step];
        if (Ticks == 0)
        {
            Camera->SetActorLocationAndRotation(M.Eye,FRotationMatrix::MakeFromXZ(M.Aim-M.Eye,M.Eye.GetSafeNormal()).Rotator());
            Field->SelectDetail(M.Eye);
            // Both sides of the boundary are observed at one fixed camera without moving the viewer.
            // Field Tick usually updates detail itself; explicitly select here while holding the pair.
            if (M.Tag == TEXT("SwitchFar")) Field->UpdateFieldDetail(FField::SitePosition(27400.,15350.,18000.));
            else Field->UpdateFieldDetail(M.Eye);
            Trajectory += FString::Printf(TEXT("%d,%llu,%.3f,%.3f,%.3f,%d,%s\n"),Step,GFrameCounter,
                M.Eye.X,M.Eye.Y,M.Eye.Z,int(Field->IsNearDetail()),*M.Tag);
        }
        ++Ticks;
        if (!M.Tag.IsEmpty())
        {
            if (Ticks < 12) return false;
            if (Ticks == 12)
            {
                Image = FPaths::Combine(Dir,M.Tag + TEXT(".png"));
                FScreenshotRequest::RequestScreenshot(Image,false,false);
                Deadline = FPlatformTime::Seconds() + 30.;
                return false;
            }
            if (FScreenshotRequest::IsScreenshotRequested() || IFileManager::Get().FileSize(*Image)<=0)
            {
                if (FPlatformTime::Seconds()<Deadline) return false;
                Test.AddError(TEXT("Missing moving capture: ") + Image);
            }
        }
        ++Step;
        Ticks=0;
        return false;
    }
private:
    bool Begin()
    {
        UGameViewportClient* VP=GEngine->GameViewport;
        UWorld* World=VP?VP->GetWorld():nullptr;
        if (!World || !World->GetAuthGameMode() || World->GetAuthGameMode()->GetClass()!=AGameModeBase::StaticClass() ||
            World->GetOutermost()->GetName()!=TEXT("/Engine/Maps/Entry"))
        {
            Test.AddError(TEXT("MovingField requires a standalone rendered Entry map with Engine.GameModeBase"));
            return false;
        }
        Controller=World->GetFirstPlayerController();
        if (!Test.TestNotNull(TEXT("Rendered controller"),Controller)) return false;
        Field=World->SpawnActor<FField>();
        Star=World->SpawnActor<ASurveyStar>(ASurveyStar::InitialPosition(),FRotator::ZeroRotator);
        Camera=World->SpawnActor<ACameraActor>();
        if (!Field || !Star || !Camera) { Test.AddError(TEXT("Cannot construct camera, star and field")); return false; }
        Previous=Controller->GetViewTarget();
        Camera->GetCameraComponent()->FieldOfView=65.;
        Camera->GetCameraComponent()->bConstrainAspectRatio=false;
        Controller->SetViewTarget(Camera);
        // Drive the same public LOD selector as the live camera, deterministically once per sample.
        Field->SetActorTickEnabled(false);
        Dir=FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir()/TEXT("VolcanicMotion")/FGuid::NewGuid().ToString(EGuidFormats::Digits));
        IFileManager::Get().MakeDirectory(*Dir,true);
        double In=15350., Out=11800.;
        const double Half=.5*FField::ReliefMeters(27400.,15350.);
        for(int32 I=0;I<36;++I)
        {
            const double Mid=.5*(In+Out);
            if(FField::ReliefMeters(27400.,Mid)>Half) In=Mid; else Out=Mid;
        }
        const double Lip=.5*(In+Out);
        const FVector Aim=AboveNative(27400.,Lip,Half);
        for(int32 I=0;I<=192;++I)
        {
            const double T=I/192.;
            const FVector Eye=AboveNative(27400., Lip - FMath::Lerp(12000.,500.,T),FMath::Lerp(3000.,Half,T));
            const bool WasNear=Field->IsNearDetail();
            Field->UpdateFieldDetail(Eye);
            if (I>0 && !WasNear && Field->IsNearDetail())
            {
                SwitchStep=Motion.Num();
                Motion.Add({Eye,Aim,TEXT("SwitchFar")});
                Motion.Add({Eye,Aim,TEXT("SwitchNear")});
            }
            const FString Tag=(I%32==0)?FString::Printf(TEXT("Approach%03d"),I):FString();
            Motion.Add({Eye,Aim,Tag});
        }
        const FVector2D Start=FField::WalkStartEN(), End=FField::WalkEndEN();
        // Ground path approaches the actual cliff. An oblique view follows the ledges during the last section.
        for (int32 I=0;I<=144;++I)
        {
            const FVector2D EN=FMath::Lerp(Start,End,I/144.);
            const FVector Eye=FField::SitePosition(EN.X,EN.Y,1.75);
            const FVector Toward=FField::SitePosition(End.X-90.,End.Y+65.,65.);
            const FString Tag=(I%24==0)?FString::Printf(TEXT("Walk%03d"),I):FString();
            Motion.Add({Eye,Toward,Tag});
        }
        // Southwest oblique separates the small butte from the larger mesa behind
        // it on the canonical 10 km southern view. Distances here are tangent metres.
        Motion.Add({AboveNative(17300.,8500.,2460.),AboveNative(25300.,14500.,155.),TEXT("GroupLayout")});
        Test.AddInfo(FString::Printf(TEXT("Moving field native viewport %dx%d, %d poses; matched switch %d; output %s"),
            VP->Viewport->GetSizeXY().X,VP->Viewport->GetSizeXY().Y,Motion.Num(),SwitchStep,*Dir));
        return true;
    }
    FAutomationTestBase& Test;
    FField* Field=nullptr;
    ACameraActor* Camera=nullptr;
    ASurveyStar* Star=nullptr;
    AActor* Previous=nullptr;
    APlayerController* Controller=nullptr;
    TArray<FMotion> Motion;
    uint64 LastFrame=MAX_uint64;
    int32 Step=0, Ticks=0, SwitchStep=INDEX_NONE;
    double Deadline=0.;
    FString Dir, Image, Trajectory=TEXT("Step,Frame,EyeXcm,EyeYcm,EyeZcm,NearLOD,Capture\n");
};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FVolcanicMovingField, "TerrainLab.Meridian.MovingField",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)
bool FVolcanicMovingField::RunTest(const FString&)
{
    FAutomationTestFramework::Get().EnqueueLatentCommand(MakeShared<MovingVolcanicField::FPass>(*this));
    return true;
}
#endif
