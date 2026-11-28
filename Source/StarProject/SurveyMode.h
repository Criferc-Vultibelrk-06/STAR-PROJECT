#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/HUD.h"
#include "SurveyMode.generated.h"

class UCameraComponent;
class ASurveyPort;

UCLASS()
class ASurveyPawn : public APawn
{
    GENERATED_BODY()
public:
    ASurveyPawn();
    virtual void BeginPlay() override;
    virtual void Tick(float Dt) override;
    bool IsFlying() const { return bFlying; }
    bool IsOnExpress() const { return bRiding; }
    FString TransitHint() const;
    double Altitude() const;
    double SurfaceClearance() const;
    FVector ShipPosition() const { return Ship->GetActorLocation(); }
private:
    UPROPERTY() TObjectPtr<UCameraComponent> Camera;
    UPROPERTY() TObjectPtr<AActor> Ship;
    FVector Heading = FVector::YAxisVector;
    double Pitch = 0;
    double JumpSpeed = 0;
    bool bFlying = false;
    bool bRiding = false;
    UPROPERTY() TObjectPtr<ASurveyPort> Port;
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
