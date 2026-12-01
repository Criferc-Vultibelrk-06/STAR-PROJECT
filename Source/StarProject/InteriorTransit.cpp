#include "SurveyMode.h"
#include "SurveyPort.h"
#include "Engine/GameViewportClient.h"
#include "Engine/StaticMesh.h"
#include "Components/StaticMeshComponent.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/Text/STextBlock.h"

void ASurveyPawn::OpenTransitPanel(int Origin)
{
    auto* PC=Cast<APlayerController>(GetController());
    auto* V=GetWorld()->GetGameViewport();
    if(!PC || !V || NavigationPanel || !Port->Stops().IsValidIndex(Origin))return;
    const auto& Here=Port->Stops()[Origin];
    auto Form=SNew(SVerticalBox);
    Form->AddSlot().AutoHeight().Padding(4)[SNew(STextBlock).Text(FText::FromString(Port->StopTitle(Here)))];
    auto Dest=SNew(SScrollBox);
    // The scroll box can't take keyboard focus, so focus the first destination (or Return).
    TSharedPtr<SButton> First;
    for(int I=0;I<Port->Stops().Num();++I){
        const auto& There=Port->Stops()[I];
        if(I==Origin || Here.Network!=There.Network)continue;
        TSharedRef<SButton> Button=SNew(SButton)
            .Text(FText::FromString(Port->StopTitle(There))).OnClicked_Lambda([this,I]{CloseNavigation();StartInteriorTrip(I);return FReply::Handled();});
        if(!First)First=Button;
        Dest->AddSlot()[Button];
    }
    Form->AddSlot().FillHeight(1)[Dest];
    TSharedRef<SButton> Return=SNew(SButton).Text(FText::FromString(TEXT("Return"))).OnClicked_Lambda([this]{CloseNavigation();return FReply::Handled();});
    Form->AddSlot().AutoHeight()[Return];
    NavigationPanel=SNew(SBox).HAlign(HAlign_Center).VAlign(VAlign_Center)[SNew(SBox).WidthOverride(460).HeightOverride(400)
        [SNew(SBorder).Padding(14)[Form]]];
    V->AddViewportWidgetContent(NavigationPanel.ToSharedRef(),21);
    FInputModeUIOnly Mode;Mode.SetWidgetToFocus(First ? First : TSharedPtr<SWidget>(Return));PC->SetInputMode(Mode);PC->bShowMouseCursor=true;
}
bool ASurveyPawn::StartInteriorTrip(int Index)
{
    if(!Port || bFlying || bRiding || TravelTarget!=INDEX_NONE || !Port->Stops().IsValidIndex(Index))return false;
    int From=Port->NearbyInteriorStop(GetActorLocation());
    if(From<0 || From==Index || Port->Stops()[From].Network!=Port->Stops()[Index].Network)return false;
    if(Port->Stops()[From].Network.ToString().StartsWith(TEXT("Metro")) && Port->RequestMetro(From)!=Index)return false;
    TravelTarget=Index;TravelTime=0.;
    Report(Port->Stops()[Index].Label);return true;
}
void ASurveyPawn::AdvanceInteriorTrip(float Dt)
{
    TravelTime+=Dt;
    if(Port->MetroMoving(TravelTarget)){
        SetActorLocation(Port->MetroPassengerEye(TravelTarget));return;
    }
    if(!Port->MetroAt(TravelTarget) && TravelTime<2.)return;
    SetActorLocation(Port->StopEye(TravelTarget));JumpSpeed=0.;VerticalSpeed=0.;
    Report(Port->Stops()[TravelTarget].Label);TravelTarget=INDEX_NONE;
}
