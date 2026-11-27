#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/HUD.h"
#include "SurveyMode.generated.h"

class UCameraComponent;

UCLASS()
class ASurveyPawn : public APawn
{
    GENERATED_BODY()
public:
    ASurveyPawn();
    virtual void BeginPlay() override;
    virtual void Tick(float Dt) override;
    bool IsFlying() const { return bFlying; }
    double Altitude() const;
private:
    UPROPERTY() TObjectPtr<UCameraComponent> Camera;
    UPROPERTY() TObjectPtr<AActor> Ship;
    FVector Heading = FVector::YAxisVector;
    double Pitch = 0;
    double JumpSpeed = 0;
    bool bFlying = false;
};

UCLASS()
class ASurveyHUD : public AHUD
{
    GENERATED_BODY()
public:
    virtual void DrawHUD() override;
};

UCLASS()
class ASurveyMode : public AGameModeBase
{
    GENERATED_BODY()
public:
    ASurveyMode();
    virtual AActor* ChoosePlayerStart_Implementation(AController* Player) override;
    virtual void StartPlay() override;
};
