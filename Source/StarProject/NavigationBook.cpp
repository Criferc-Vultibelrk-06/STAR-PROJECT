#include "SurveyMode.h"
#include "SurveyPort.h"
#include "SurveyTerrain.h"
#include "Engine/GameViewportClient.h"
#include "GameFramework/PlayerController.h"
#include "Framework/Application/SlateApplication.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Input/SEditableTextBox.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/Text/STextBlock.h"

namespace
{
class SNavigationBook : public SCompoundWidget
{
public:
    SLATE_BEGIN_ARGS(SNavigationBook){} SLATE_ARGUMENT(ASurveyPawn*,Pilot) SLATE_END_ARGS()
    void Construct(const FArguments& Args)
    {
        Pilot=Args._Pilot;
        auto Form=SNew(SVerticalBox);
        auto Text=[&](const TCHAR* S){Form->AddSlot().AutoHeight().Padding(0,3)[SNew(STextBlock).Text(FText::FromString(S))];};
        Text(TEXT("FLIGHT NAVIGATION"));
        Form->AddSlot().AutoHeight().Padding(0,4)[SNew(STextBlock).ColorAndOpacity(FLinearColor(.42,.88,1)).Text_Lambda([this]{
            return FText::FromString(TEXT("Active   ")+Pilot->TargetLabel(Pilot->Destination));})];
        Form->AddSlot().AutoHeight()[SNew(SBox).HeightOverride(150)[SAssignNew(List,SScrollBox)]];
        Form->AddSlot().AutoHeight().Padding(0,6)[SAssignNew(Name,SEditableTextBox).HintText(FText::FromString(TEXT("Waypoint name")))];
        auto Row=SNew(SHorizontalBox);
        auto Button=[](const TCHAR* Label,TFunction<FReply()> Fn){return SNew(SButton).Text(FText::FromString(Label)).OnClicked_Lambda(MoveTemp(Fn));};
        Row->AddSlot().AutoWidth()[Button(TEXT("Mark here"),[this]{const bool OK=Pilot->MarkPosition(Name->GetText().ToString(),Pilot->GetActorLocation(),TEXT(""));Set(OK,TEXT("Marked"),TEXT("Enter a name"));return FReply::Handled();})];
        Row->AddSlot().AutoWidth()[Button(TEXT("Rename selected"),[this]{Set(Pilot->RenameSelected(Name->GetText().ToString()),TEXT("Renamed"),TEXT("Select a journal entry and enter a name"));return FReply::Handled();})];
        Form->AddSlot().AutoHeight()[Row];
        auto Coords=SNew(SHorizontalBox);
        Coords->AddSlot().FillWidth(1)[SAssignNew(Lat,SEditableTextBox).HintText(FText::FromString(TEXT("Latitude -90 to 90")))];
        Coords->AddSlot().FillWidth(1)[SAssignNew(Lon,SEditableTextBox).HintText(FText::FromString(TEXT("Longitude -180 to 180")))];
        Coords->AddSlot().AutoWidth()[Button(TEXT("Plot"),[this]{
            Set(Pilot->EnterCoordinates(Name->GetText().ToString(),Lat->GetText().ToString(),Lon->GetText().ToString()),TEXT("Course plotted"),TEXT("Enter valid decimal degrees"));return FReply::Handled();})];
        Form->AddSlot().AutoHeight().Padding(0,6)[Coords];
        Form->AddSlot().AutoHeight()[SAssignNew(Status,STextBlock)];
        Form->AddSlot().AutoHeight().Padding(0,5)[Button(TEXT("Return to view   [Esc]"),[this]{Pilot->CloseNavigation();return FReply::Handled();})];
        Form->AddSlot().AutoHeight()[Button(TEXT("Save and quit"),[this]{
            if(!Pilot->SaveAndQuit()) Status->SetText(FText::FromString(TEXT("Could not save. Game is still open.")));
            return FReply::Handled();})];
        ChildSlot.HAlign(HAlign_Center).VAlign(VAlign_Center)[SNew(SBox).WidthOverride(480)[SNew(SBorder)
            .BorderBackgroundColor(FLinearColor(.035,.065,.09,.99)).Padding(18)[Form]]];
        Refresh();
    }
    bool SupportsKeyboardFocus() const override{return true;}
    FReply OnPreviewKeyDown(const FGeometry& G,const FKeyEvent& E) override{
        if(E.GetKey()==EKeys::Escape){Pilot->CloseNavigation();return FReply::Handled();}
        return SCompoundWidget::OnPreviewKeyDown(G,E);
    }
private:
    void Set(bool OK,const TCHAR* A,const TCHAR* B){Status->SetText(FText::FromString(OK?A:B));if(OK) Refresh();}
    void Refresh()
    {
        List->ClearChildren();
        auto Add=[this](int I){
            FString Label=Pilot->TargetLabel(I);
            if(I>=20){
                const auto N=Pilot->Marks[I-20].Fix.Direction;
                Label+=FString::Printf(TEXT("   %.5f, %.5f"),FMath::RadiansToDegrees(FMath::Asin(N.Z)),FMath::RadiansToDegrees(FMath::Atan2(N.Y,N.X)));
            }
            List->AddSlot()[SNew(SButton).Text(FText::FromString(Label)).OnClicked_Lambda([this,I]{Pilot->Destination=I;
                if(I>=20) Name->SetText(FText::FromString(Pilot->Marks[I-20].Name));
                return FReply::Handled();})];
        };
        Add(0);Add(1);
        for(int I=Pilot->Marks.Num()-1;I>=0;--I)Add(20+I);
        for(int I=2;I<=ASurveyPort::HangarCount;++I)Add(I);
    }
    TWeakObjectPtr<ASurveyPawn> Pilot;
    TSharedPtr<SScrollBox> List;
    TSharedPtr<SEditableTextBox> Name,Lat,Lon;
    TSharedPtr<STextBlock> Status;
};
}
void ASurveyPawn::OpenNavigation()
{
    auto* PC=Cast<APlayerController>(GetController());
    auto* V=GetWorld()->GetGameViewport();
    if(!PC || !V || NavigationPanel.IsValid())return;
    NavigationPanel=SNew(SNavigationBook).Pilot(this);
    V->AddViewportWidgetContent(NavigationPanel.ToSharedRef(),20);
    FInputModeUIOnly Mode;Mode.SetWidgetToFocus(NavigationPanel);PC->SetInputMode(Mode);PC->bShowMouseCursor=true;
}
void ASurveyPawn::CloseNavigation()
{
    if(!NavigationPanel.IsValid())return;
    if(auto* V=GetWorld()->GetGameViewport())V->RemoveViewportWidgetContent(NavigationPanel.ToSharedRef());
    NavigationPanel.Reset();
    if(auto* PC=Cast<APlayerController>(GetController())){PC->SetInputMode(FInputModeGameOnly());PC->bShowMouseCursor=false;}
}
