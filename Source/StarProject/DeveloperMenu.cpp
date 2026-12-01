#include "SurveyMode.h"
#include "SurveyPort.h"
#include "Camera/CameraComponent.h"
#include "Engine/GameViewportClient.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Input/SSearchBox.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/Text/STextBlock.h"

namespace
{
class SDeveloperPanel : public SCompoundWidget
{
public:
    SLATE_BEGIN_ARGS(SDeveloperPanel){} SLATE_ARGUMENT(ASurveyPawn*,Pilot) SLATE_ARGUMENT(ASurveyPort*,Port) SLATE_END_ARGS()
    void Construct(const FArguments& Args)
    {
        Pilot=Args._Pilot;
        auto Root=SNew(SVerticalBox);
        auto Line=[&](const TCHAR* S){Root->AddSlot().AutoHeight().Padding(0,4)[SNew(STextBlock).Text(FText::FromString(S))];};
        Line(TEXT("Developer menu"));
        auto Actions=SNew(SHorizontalBox);
        auto Button=[&](const TCHAR* S,TFunction<FReply()> Fn){Actions->AddSlot().AutoWidth().Padding(2)[SNew(SButton).Text(FText::FromString(S)).OnClicked_Lambda(MoveTemp(Fn))];};
        Button(TEXT("Reset pilot + ship"),[this]{Pilot->ResetDeveloperPosition();Pilot->CloseNavigation();return FReply::Handled();});
        auto Load=[this](bool Previous){
            if(Pilot->ContinueCheckpoint(Previous))Pilot->CloseNavigation();
            else Message->SetText(FText::FromString(Previous?TEXT("No earlier valid checkpoint."):TEXT("No valid checkpoint.")));
            return FReply::Handled();};
        Button(TEXT("Load latest"),[Load]{return Load(false);});
        Button(TEXT("Roll back one save"),[Load]{return Load(true);});
        Root->AddSlot().AutoHeight()[Actions];
        Line(TEXT("Teleport on foot"));
        Root->AddSlot().AutoHeight()[SNew(SSearchBox).HintText(FText::FromString(TEXT("Find a station, floor or hangar")))
            .OnTextChanged_Lambda([this](const FText& Query){Refresh(Query.ToString());})];
        Root->AddSlot().FillHeight(1).Padding(0,4)[SAssignNew(List,SScrollBox)];
        Root->AddSlot().AutoHeight()[SAssignNew(Message,STextBlock)];
        Root->AddSlot().AutoHeight()[SNew(SButton).Text(FText::FromString(TEXT("Close   [Esc / F10]"))).OnClicked_Lambda([this]{Pilot->CloseNavigation();return FReply::Handled();})];
        auto* Port=Args._Port;
        if(Port){
            auto Add=[&](const FString& Name,const FVector& Eye,FVector Facing=FVector::ZeroVector){Destinations.Add({Name,Eye,Facing});};
            Add(TEXT("Geological Exchange / survey desk"),Port->ExchangeFrame().TransformPosition({0,0,185.}));
            Add(TEXT("Civic express platform"),Port->StationExit(true));
            Add(TEXT("Airport express platform"),Port->StationExit(false));
            for(int I=0;I<Port->Stops().Num();++I){
                const auto& Stop=Port->Stops()[I];
                Add(Stop.Network.ToString().StartsWith(TEXT("Metro"))?Stop.Network.ToString()+TEXT(" / ")+Stop.Label:Stop.Label,Port->StopEye(I));
                if(Stop.Label==TEXT("Trade skywalk")){
                    auto At=[&](FVector Offset){return Port->GetActorTransform().TransformPosition((Stop.Local+FVector(Offset.Y,Offset.X,Offset.Z)+FVector(0,0,1.75))*100.);};
                    Add(TEXT("Market arrival / skywalk entrance"),At({365.,0,0}),Port->GetActorRightVector());
                    const auto Street=Port->PromenadeRoute();
                    for(bool First:{true,false}){
                        const FVector Landing=First?Street[2]:Street[Street.Num()-3];
                        Add(First?TEXT("Exhibition Square"):TEXT("Assembly Garden"),
                            Port->GetActorTransform().TransformPosition((Landing+FVector(0,0,1.75))*100.));
                    }
                    Add(TEXT("Meridian Exchange / trade dome"),At({580,0,0}));
                    Add(TEXT("Forum 01 / exhibitions"),At({475,-405,0}));
                    Add(TEXT("Forum 02 / assembly"),At({685,-405,0}));
                }
                if(Stop.Label==TEXT("West district / neighbourhood station"))
                    Add(TEXT("Medical services"),Port->GetActorTransform().TransformPosition((Stop.Local+FVector(-214,0,1.75))*100.));
            }
            for(int I=0;I<Port->HangarCount;++I){
                const FVector Pad=Port->PadPosition(I);
                Add(FString::Printf(TEXT("Hangar %02d"),I+1),Pad+Pad.GetSafeNormal()*175.-Port->GetActorForwardVector()*600.);
            }
        }
        ChildSlot.HAlign(HAlign_Center).VAlign(VAlign_Center)[SNew(SBox).WidthOverride(550).HeightOverride(432)
            [SNew(SBorder).Padding(16)[Root]]];
        Refresh(TEXT(""));
    }
    bool SupportsKeyboardFocus() const override{return true;}
    FReply OnPreviewKeyDown(const FGeometry& G,const FKeyEvent& E) override{
        if(E.GetKey()==EKeys::Escape || E.GetKey()==EKeys::F10){Pilot->CloseNavigation();return FReply::Handled();}
        return SCompoundWidget::OnPreviewKeyDown(G,E);
    }
private:
    void Refresh(const FString& Filter){
        if(!List)return;
        List->ClearChildren();
        for(const auto& Entry:Destinations){
            if(!Entry.Label.Contains(Filter))continue;
            const FVector Eye=Entry.Eye,Facing=Entry.Facing;
            List->AddSlot()[SNew(SButton).Text(FText::FromString(Entry.Label)).OnClicked_Lambda([this,Eye,Facing]{
                Pilot->TeleportDeveloper(Eye,Facing);Pilot->CloseNavigation();return FReply::Handled();})];
        }
    }
    TWeakObjectPtr<ASurveyPawn> Pilot;
    struct FDestination { FString Label; FVector Eye,Facing; };
    TArray<FDestination> Destinations;
    TSharedPtr<SScrollBox> List;
    TSharedPtr<STextBlock> Message;
};
}
void ASurveyPawn::OpenDeveloperMenu()
{
    auto* PC=Cast<APlayerController>(GetController());
    auto* V=GetWorld()->GetGameViewport();
    if(!PC || !V || NavigationPanel)return;
    NavigationPanel=SNew(SDeveloperPanel).Pilot(this).Port(Port);
    V->AddViewportWidgetContent(NavigationPanel.ToSharedRef(),22);
    FInputModeUIOnly Mode;Mode.SetWidgetToFocus(NavigationPanel);PC->SetInputMode(Mode);PC->bShowMouseCursor=true;
}
void ASurveyPawn::CancelTransit()
{
    TravelTarget=INDEX_NONE;TravelTime=0.;bRiding=false;
}
void ASurveyPawn::TeleportDeveloper(FVector Eye,FVector Facing)
{
    if(!Port || !IsValid(Ship) || Eye.ContainsNaN())return;
    if(bFlying || bInCabin){
        const FVector Pad=Port->PadPosition(0),Up=Pad.GetSafeNormal();
        Ship->SetActorLocationAndRotation(Pad+Up*220.,FRotationMatrix::MakeFromZX(Up,Port->GetActorForwardVector()).Rotator());
    }
    CancelTransit();
    FlightTilt=FRotator::ZeroRotator;
    bFlying=false;bInCabin=false;SetLaddersDeployed(true);Camera->SetRelativeLocation(FVector::ZeroVector);JumpSpeed=0.;VerticalSpeed=0.;Pitch=0.;
    const FVector Up=Eye.GetSafeNormal();
    Heading=FVector::VectorPlaneProject(Facing.IsNearlyZero()?Port->GetActorForwardVector():Facing,Up).GetSafeNormal();
    Camera->SetRelativeRotation(FRotator::ZeroRotator);
    SetActorLocationAndRotation(Eye,FRotationMatrix::MakeFromZX(Up,Heading).Rotator());
    Report(TEXT("Teleported"));
}
void ASurveyPawn::ResetDeveloperPosition()
{
    if(!Port || !IsValid(Ship))return;
    const FVector Pad=Port->PadPosition(0),Up=Pad.GetSafeNormal();
    TeleportDeveloper(Pad+Up*175.-Port->GetActorForwardVector()*600.);
    Ship->SetActorLocationAndRotation(Pad+Up*220.,GetActorRotation());
    SetActorLocation(Pad+Up*175.+Ship->GetActorForwardVector()*220.+Ship->GetActorRightVector()*460.);
    Report(TEXT("Pilot and ship returned to Hangar 01"));
}
