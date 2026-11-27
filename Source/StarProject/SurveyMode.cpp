#include "SurveyMode.h"
#include "SurveyTerrain.h"
#include "SurveyWorld.h"
#include "EngineUtils.h"
#include "Camera/CameraComponent.h"
#include "Components/DirectionalLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/DirectionalLight.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Materials/MaterialInterface.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/PlayerStart.h"
#include "InputCoreTypes.h"
#include "ProceduralMeshComponent.h"

namespace
{
constexpr double EyeHeight = 175.;
constexpr double ShipHeight = 220.;
FVector Surface(const FVector& Direction, double Height)
{
    return Direction.GetSafeNormal() * (SurveyTerrain::GroundRadius(Direction) + Height);
}

AActor* MakeBody(UWorld* World)
{
    auto* Body = World->SpawnActor<AActor>();
    auto* Root = NewObject<USceneComponent>(Body);
    Body->SetRootComponent(Root);
    Root->RegisterComponent();
    return Body;
}

void Box(AActor* Body, FVector Offset, FVector Size)
{
    auto* Mesh = NewObject<UStaticMeshComponent>(Body);
    Mesh->SetupAttachment(Body->GetRootComponent());
    Mesh->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube")));
    Mesh->SetRelativeLocation(Offset);
    Mesh->SetRelativeScale3D(Size / 100.);
    Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Mesh->RegisterComponent();
}

}

ASurveyMode::ASurveyMode()
{
    DefaultPawnClass = ASurveyPawn::StaticClass();
    HUDClass = ASurveyHUD::StaticClass();
}
AActor* ASurveyMode::ChoosePlayerStart_Implementation(AController* Player)
{
    if (auto* Existing = Super::ChoosePlayerStart_Implementation(Player)) return Existing;
    return GetWorld()->SpawnActor<APlayerStart>(Surface(FVector::XAxisVector,EyeHeight),FRotator::ZeroRotator);
}
void ASurveyMode::StartPlay()
{
    if (!TActorIterator<ASurveyPlanet>(GetWorld()))
        GetWorld()->SpawnActor<ASurveyPlanet>();
    if (!TActorIterator<ASurveyStar>(GetWorld()))
        GetWorld()->SpawnActor<ASurveyStar>(ASurveyStar::InitialPosition(), FRotator::ZeroRotator);
    Super::StartPlay();
}

ASurveyPawn::ASurveyPawn()
{
    PrimaryActorTick.bCanEverTick = true;
    SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Body")));
    Camera = CreateDefaultSubobject<UCameraComponent>(TEXT("View"));
    Camera->SetupAttachment(RootComponent);
}
void ASurveyPawn::BeginPlay()
{
    Super::BeginPlay();
    SetActorLocation(Surface(FVector::XAxisVector,EyeHeight));
    Ship = MakeBody(GetWorld());
    Ship->SetActorLocation(Surface(FVector(1,.031,0),ShipHeight));
    Ship->SetActorRotation(FRotationMatrix::MakeFromZX(Ship->GetActorLocation().GetSafeNormal(),Heading).Rotator());
    Box(Ship,FVector::ZeroVector,FVector(620,240,100));
    Box(Ship,FVector(-55,0,-25),FVector(220,550,30));
    Box(Ship,FVector(75,0,70),FVector(190,155,65));
    for (int X : {-145,165})
        for (int Y : {-86,86})
            Box(Ship,FVector(X,Y,-130),FVector(36,28,180));
}
double ASurveyPawn::Altitude() const
{
    return GetActorLocation().Size() - SurveyTerrain::GroundRadius(GetActorLocation());
}
void ASurveyPawn::Tick(float Dt)
{
    Super::Tick(Dt);
    auto* PC = Cast<APlayerController>(GetController());
    if (!PC || !Ship) return;
    Dt = FMath::Min(Dt,.05f);
    FVector P = GetActorLocation(), Up = P.GetSafeNormal();
    float Dx, Dy;
    PC->GetInputMouseDelta(Dx,Dy);
    Heading = FVector::VectorPlaneProject(Heading,Up).GetSafeNormal().RotateAngleAxis(Dx*.16,Up);
    Pitch = FMath::Clamp(Pitch + Dy*.16,-85.,85.);
    auto Axis = [PC](FKey A, FKey B) { return int(PC->IsInputKeyDown(A))-int(PC->IsInputKeyDown(B)); };
    if (PC->WasInputKeyJustPressed(EKeys::E))
    {
        if (!bFlying && FVector::Dist(P,Ship->GetActorLocation()) < 850.)
        {
            bFlying = true;
            P = Ship->GetActorLocation();
            Ship->SetActorHiddenInGame(true);
            JumpSpeed = 0;
        }
        else if (bFlying && Altitude() < ShipHeight+35.)
        {
            bFlying = false;
            Ship->SetActorHiddenInGame(false);
            P = Surface(P + Heading*520.,EyeHeight);
        }
    }
    Up = P.GetSafeNormal();
    const FVector Right = FVector::CrossProduct(Up,Heading).GetSafeNormal();
    const FVector View = Heading.RotateAngleAxis(-Pitch,Right);
    FVector Move = (bFlying ? View : Heading)*Axis(EKeys::W,EKeys::S) + Right*Axis(EKeys::D,EKeys::A);
    if (bFlying) Move += Up*Axis(EKeys::SpaceBar,EKeys::LeftControl);
    double Speed = bFlying ? (PC->IsInputKeyDown(EKeys::LeftShift) ? 24000. : 4200.) : 560.;
    const FVector Delta = Move.GetClampedToMaxSize(1.) * Speed * Dt;
    double NextRadius = P.Size() + FVector::DotProduct(Delta,Up);
    const FVector NextUp = (P + Delta).GetSafeNormal();
    if (!bFlying && Altitude() <= EyeHeight+1. && JumpSpeed <= 0.)
        NextRadius = SurveyTerrain::GroundRadius(NextUp)+EyeHeight;
    P = NextUp * NextRadius;
    if (!bFlying)
    {
        if (PC->WasInputKeyJustPressed(EKeys::SpaceBar) && Altitude() <= EyeHeight+1.) JumpSpeed = 450.;
        JumpSpeed -= 980.*Dt;
        P += Up*JumpSpeed*Dt;
    }
    const double Floor = bFlying ? ShipHeight : EyeHeight;
    if (P.Size() <= SurveyTerrain::GroundRadius(P) + Floor)
    {
        P = Surface(P,Floor);
        JumpSpeed = 0;
    }
    SetActorLocation(P);
    Heading = FVector::VectorPlaneProject(Heading,P.GetSafeNormal()).GetSafeNormal();
    SetActorRotation(FRotationMatrix::MakeFromZX(P.GetSafeNormal(),Heading).Rotator());
    Camera->SetRelativeRotation(FRotator(Pitch,0,0));
    if (bFlying)
    {
        Ship->SetActorLocationAndRotation(P,GetActorRotation());
    }
}
void ASurveyHUD::DrawHUD()
{
    Super::DrawHUD();
    const auto* Pilot = Cast<ASurveyPawn>(GetOwningPawn());
    if (!Pilot) return;
    DrawText(FString::Printf(TEXT("%s   |   %.1f m"),Pilot->IsFlying()?TEXT("FLIGHT"):TEXT("SURFACE"),Pilot->Altitude()/100.),FLinearColor::White,30,30);
    DrawText(TEXT("WASD move  |  Mouse look  |  E board / exit when landed  |  Space jump / climb  |  Ctrl descend  |  Shift cruise"),FLinearColor::White,30,60);
    const FVector Up = Pilot->GetActorLocation().GetSafeNormal();
    const double Lat = FMath::RadiansToDegrees(FMath::Asin(Up.Z));
    const double Lon = FMath::RadiansToDegrees(FMath::Atan2(Up.Y,Up.X));
    DrawText(FString::Printf(TEXT("LAT  %.2f    LON  %.2f    TERRAIN  %+.1f m"),Lat,Lon,(SurveyTerrain::GroundRadius(Up)-SurveyTerrain::MeanRadius)/100.),FLinearColor::White,30,88);
}
