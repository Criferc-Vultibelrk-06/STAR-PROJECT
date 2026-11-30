#include "Misc/AutomationTest.h"
#if WITH_DEV_AUTOMATION_TESTS && !UE_BUILD_SHIPPING
#include "../SurveyMode.h"
#include "../SurveyPort.h"
#include "Engine/GameViewportClient.h"
#include "EngineUtils.h"
#include "InputKeyEventArgs.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Input/SSearchBox.h"
#include "Widgets/Text/STextBlock.h"

namespace
{
TSharedPtr<SWidget> FindDevWidget(TSharedPtr<SWidget> Root,FName Type,const FString& Label=FString())
{
    if(!Root)return nullptr;
    if(Root->GetType()==Type && (Label.IsEmpty() || (Type=="STextBlock" && StaticCastSharedPtr<STextBlock>(Root)->GetText().ToString()==Label)))return Root;
    auto* Children=Root->GetChildren();
    for(int I=0;I<Children->Num();++I)
        if(auto Found=FindDevWidget(Children->GetChildAt(I),Type,Label))return Found;
    return nullptr;
}
}
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDeveloperMenuActions,"StarProject.Tools.DeveloperMenu",EAutomationTestFlags::ClientContext|EAutomationTestFlags::ProductFilter)
bool FDeveloperMenuActions::RunTest(const FString&)
{
    auto* W=GEngine->GameViewport->GetWorld();
    auto* PC=W->GetFirstPlayerController();
    auto* Pilot=CastChecked<ASurveyPawn>(PC->GetPawn());
    auto* Port=*TActorIterator<ASurveyPort>(W);
    auto Click=[=,this](const FString& Label){
        auto Text=FindDevWidget(Pilot->NavigationPanel,"STextBlock",Label);
        for(auto Node=Text;Node;Node=Node->GetParentWidget()){
            if(Node->GetType()=="SButton"){StaticCastSharedPtr<SButton>(Node)->SimulateClick();return true;}
        }
        AddError(TEXT("Missing button: ")+Label);return false;
    };
    PC->InputKey(FInputKeyEventArgs::CreateSimulated(EKeys::F10,IE_Pressed,1.f));
    FAutomationTestFramework::Get().EnqueueLatentCommand(MakeShared<FDelayedFunctionLatentCommand>([=,this]{
        PC->InputKey(FInputKeyEventArgs::CreateSimulated(EKeys::F10,IE_Released,0.f));
        if(!TestTrue(TEXT("F10 opens separate developer menu"),Pilot->NavigationPanel.IsValid() && PC->bShowMouseCursor))return;
        auto Search=StaticCastSharedPtr<SSearchBox>(FindDevWidget(Pilot->NavigationPanel,"SSearchBox"));
        if(!Search){AddError(TEXT("Missing destination search"));return;}
        Search->SetText(FText::FromString(TEXT("floor 72")));
        if(!Click(TEXT("Residence B / floor 72")))return;
        const int Top=Port->NearbyInteriorStop(Pilot->GetActorLocation());
        if(!TestTrue(TEXT("Search teleports to top floor on foot"),Top>=0 && Port->Stops()[Top].Label==TEXT("Residence B / floor 72") && !Pilot->IsFlying()))return;
        bool Saving=Pilot->bCheckpointEnabled;
        if(Saving){Pilot->MarkPosition(TEXT("Developer snapshot A"),Pilot->GetActorLocation(),TEXT(""));TestTrue(TEXT("Store A"),Pilot->WriteCheckpoint());}
        Pilot->OpenDeveloperMenu();if(!Click(TEXT("Reset pilot + ship")))return;
        TestTrue(TEXT("Reset returns both to hangar 01"),FVector::Dist(Pilot->GetActorLocation(),Port->PadPosition(0))<700. && FVector::Dist(Pilot->ShipPosition(),Port->PadPosition(0))<250.);
        if(Saving){
            Pilot->RenameSelected(TEXT("Developer snapshot B"));TestTrue(TEXT("Store B"),Pilot->WriteCheckpoint());
            TestTrue(TEXT("Saving B again preserves A"),Pilot->WriteCheckpoint());
            Pilot->OpenDeveloperMenu();if(!Click(TEXT("Roll back one save")))return;
            TestEqual(TEXT("Recovered earlier waypoint"),Pilot->TargetLabel(Pilot->Destination),FString(TEXT("Developer snapshot A")));
            TestEqual(TEXT("Recovered prior location"),Port->NearbyInteriorStop(Pilot->GetActorLocation()),Top);
            Pilot->OpenDeveloperMenu();if(!Click(TEXT("Load latest")))return;
            TestEqual(TEXT("Latest snapshot still available"),Pilot->TargetLabel(Pilot->Destination),FString(TEXT("Developer snapshot B")));
        }
        int Air=Port->Stops().IndexOfByPredicate([](auto& S){return S.Label==TEXT("Airport / arrivals");});
        int Hall=Port->Stops().IndexOfByPredicate([](auto& S){return S.Label.StartsWith(TEXT("West hangars"));});
        Pilot->TeleportDeveloper(Port->StopEye(Air));
        TestTrue(TEXT("Enter active lift"),Pilot->StartInteriorTrip(Hall));
        Pilot->OpenDeveloperMenu();Click(TEXT("Hangar 12"));
        TestTrue(TEXT("Teleport cancels lift and arrives at chosen hangar"),Pilot->TravelTarget==INDEX_NONE && FVector::Dist(Pilot->GetActorLocation(),Port->PadPosition(11))<700.);
        Pilot->ResetDeveloperPosition();
    },.2f));
    return true;
}
#endif
