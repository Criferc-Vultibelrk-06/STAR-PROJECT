#include "SurveyMode.h"
#include "SurveyPort.h"
#include "SurveyTerrain.h"
#include "CollisionQueryParams.h"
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

// Standing height includes climbable ledges below the feet. Head-high rock walls
// are handled by the body sweep rather than being treated as a new floor.
double WalkingFloor(UWorld* World, const FVector& Eye, double Clearance=EyeHeight)
{
    const FVector Up=Eye.GetSafeNormal();
    const double Ground=SurveyTerrain::GroundRadius(Up);
    const FVector Feet=Eye-Up*Clearance;
    FHitResult Hit;
    if (World->LineTraceSingleByChannel(Hit,Feet+Up*32.,Up*(Ground-3.),ECC_GameTraceChannel1)
        && FVector::DotProduct(Hit.ImpactNormal,Up)>.55)
        return FMath::Max(Ground,Hit.ImpactPoint.Size());
    // On a convex edge the body can contact a sloping face while the short
    // foot probe starts inside it. Restore standing height before handling input.
    if (Clearance==EyeHeight && Feet.Size()>Ground+1. &&
        World->OverlapBlockingTestByChannel(Eye-Up*66.,FQuat::FindBetweenNormals(FVector::ZAxisVector,Up),
            ECC_GameTraceChannel1,FCollisionShape::MakeCapsule(32.f,75.f)) &&
        World->LineTraceSingleByChannel(Hit,Eye,Feet-Up*4.,ECC_GameTraceChannel1) &&
        !Hit.bStartPenetrating && FVector::DotProduct(Hit.ImpactNormal,Up)>.55)
        return FMath::Max(Ground,Hit.ImpactPoint.Size());
    return Ground;
}

FVector SweepRock(UWorld* World,const FVector& Start,const FVector& End,bool Flying)
{
    const FVector Up=Start.GetSafeNormal();
    // Keep shoe-height chips traversable. The upper part of the capsule blocks boulders.
    const FVector Offset=Flying ? FVector::ZeroVector : Up*(-66.);
    const FCollisionShape Shape=Flying ? FCollisionShape::MakeSphere(160.f) : FCollisionShape::MakeCapsule(32.f,75.f);
    FHitResult Hit;
    const FVector Delta=End-Start;
    const FQuat Rotation=FQuat::FindBetweenNormals(FVector::ZAxisVector,Up);
    if (Delta.IsNearlyZero() || !World->SweepSingleByChannel(Hit,Start+Offset,End+Offset,Rotation,ECC_GameTraceChannel1,Shape))
        return End;
    if (Hit.bStartPenetrating && Hit.PenetrationDepth > 0.)
    {
        const FVector Resolved = Start + Hit.Normal * (Hit.PenetrationDepth + 1.);
        FHitResult Retry;
        if (!World->SweepSingleByChannel(Retry,Resolved+Offset,Resolved+Offset+Delta,Rotation,ECC_GameTraceChannel1,Shape))
            return Resolved + Delta;
        return Resolved;
    }
    const FVector Contact=Start+Delta*FMath::Max(0.,double(Hit.Time)-.002);
    const FVector Remaining=End-Contact;
    const FVector Slide=Remaining-FMath::Min(0.,FVector::DotProduct(Remaining,Hit.Normal))*Hit.Normal;
    if (!Slide.IsNearlyZero() && !World->SweepSingleByChannel(Hit,Contact+Offset,Contact+Offset+Slide,Rotation,ECC_GameTraceChannel1,Shape))
        return Contact+Slide;
    return Contact;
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
    SetActorLocation(Surface(FVector::XAxisVector,EyeHeight+33.));
    TActorIterator<ASurveyPort> Ports(GetWorld());
    if(Ports){ Port=*Ports; AddTickPrerequisiteActor(Port); }
    Ship = MakeBody(GetWorld());
    Ship->SetActorLocation(Surface(FVector(SurveyTerrain::MeanRadius,775,0),ShipHeight+33.));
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
double ASurveyPawn::SurfaceClearance() const
{
    const FVector P=GetActorLocation();
    return P.Size()-WalkingFloor(GetWorld(),P,bFlying?ShipHeight:EyeHeight);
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
    if(Port && !bFlying && !bRiding && PC->WasInputKeyJustPressed(EKeys::T))
        bRiding=Port->RequestTrip(Port->NearbyStation(P));
    if(bRiding)
    {
        JumpSpeed=0.;
        if(Port->IsMoving())
        {
            SetActorLocation(Port->PassengerEye());
            SetActorRotation(FRotationMatrix::MakeFromZX(Up,Heading).Rotator());
            Camera->SetRelativeRotation(FRotator(Pitch,0,0));
            return;
        }
        P=Port->StationExit(Port->CityBound());
        bRiding=false;
    }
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
        else if (bFlying && P.Size()-WalkingFloor(GetWorld(),P,ShipHeight) < ShipHeight+35.)
        {
            for (int32 Side = 0; Side < 8; ++Side)
            {
                const FVector Direction = P + Heading.RotateAngleAxis(45. * Side, Up) * 520.;
                const FVector Probe = Direction.GetSafeNormal() * (P.Size()-ShipHeight+EyeHeight+32.);
                const double ExitFloor = FMath::Max(WalkingFloor(GetWorld(),Probe), P.Size()-ShipHeight-32.);
                const FVector Exit = Direction.GetSafeNormal() * (ExitFloor+EyeHeight);
                const FVector LocalUp = Exit.GetSafeNormal();
                const FQuat Rotation = FQuat::FindBetweenNormals(FVector::ZAxisVector, LocalUp);
                if (GetWorld()->OverlapBlockingTestByChannel(Exit - LocalUp * 66., Rotation,
                    ECC_GameTraceChannel1, FCollisionShape::MakeCapsule(32.f, 75.f)))
                    continue;
                P = Exit;
                bFlying = false;
                Ship->SetActorHiddenInGame(false);
                break;
            }
        }
    }
    const FVector MoveStart=P;
    const double OldFloor=bFlying ? 0. : WalkingFloor(GetWorld(),P);
    const bool Grounded=!bFlying && P.Size()-OldFloor<=EyeHeight+1.;
    Up = P.GetSafeNormal();
    const FVector Right = FVector::CrossProduct(Up,Heading).GetSafeNormal();
    const FVector View = Heading.RotateAngleAxis(-Pitch,Right);
    FVector Move = (bFlying ? View : Heading)*Axis(EKeys::W,EKeys::S) + Right*Axis(EKeys::D,EKeys::A);
    if (bFlying) Move += Up*Axis(EKeys::SpaceBar,EKeys::LeftControl);
    const double Cruise=FMath::Clamp(24000.+FMath::Max(0.,P.Size()-SurveyTerrain::MeanRadius-15000.)*1.8,24000.,8000000.);
    double Speed = bFlying ? (PC->IsInputKeyDown(EKeys::LeftShift) ? Cruise : 4200.) : 560.;
    const FVector Delta = Move.GetClampedToMaxSize(1.) * Speed * Dt;
    double NextRadius = P.Size() + FVector::DotProduct(Delta,Up);
    const FVector NextUp = (P + Delta).GetSafeNormal();
    if (Grounded && JumpSpeed<=0.)
    {
        const double StepFloor = WalkingFloor(GetWorld(),NextUp*NextRadius);
        if (StepFloor >= OldFloor-32.) NextRadius=StepFloor+EyeHeight;
    }
    P = NextUp * NextRadius;
    if (!bFlying)
    {
        if (PC->WasInputKeyJustPressed(EKeys::SpaceBar) && Grounded) JumpSpeed = 450.;
        JumpSpeed -= 980.*Dt;
        P += Up*JumpSpeed*Dt;
    }
    P=SweepRock(GetWorld(),MoveStart,P,bFlying);
    const double Floor=bFlying ? ShipHeight : EyeHeight;
    // Probe from the previous foot height as well as the destination so a fast descent
    // cannot start the support trace inside a slab and skip its upper face.
    const FVector Probe=P.GetSafeNormal()*FMath::Max(P.Size(),MoveStart.Size());
    const double Support=WalkingFloor(GetWorld(),Probe,Floor);
    if (P.Size() <= Support+Floor)
    {
        P = P.GetSafeNormal()*(Support+Floor);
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
FString ASurveyPawn::TransitHint() const
{
    if(!Port || bFlying) return {};
    if(bRiding) return Port->CityBound()?TEXT("MERIDIAN EXPRESS  >  Civic Commons"):TEXT("MERIDIAN EXPRESS  >  Spaceport");
    const FVector P=GetActorLocation();
    const int Stop=Port->NearbyStation(P);
    if(Stop!=INDEX_NONE)
    {
        if(Port->IsMoving()) return TEXT("MERIDIAN EXPRESS  |  Train in service");
        return Stop==int(Port->CityBound()) ? TEXT("MERIDIAN EXPRESS  |  T to board") : TEXT("MERIDIAN EXPRESS  |  T to call train");
    }
    const double Distance=FVector::Dist(P,Port->StationExit(false))/100.;
    if(Distance<120.) return FString::Printf(TEXT("City express platform  |  %.0f m east of apron entrance ahead"),Distance);
    return {};
}
void ASurveyHUD::DrawHUD()
{
    Super::DrawHUD();
    const auto* Pilot = Cast<ASurveyPawn>(GetOwningPawn());
    if (!Pilot) return;
    DrawText(FString::Printf(TEXT("%s   |   %.1f m"),Pilot->IsFlying()?TEXT("FLIGHT"):TEXT("SURFACE"),Pilot->Altitude()/100.),FLinearColor::White,30,30);
    DrawText(TEXT("WASD move  |  Mouse look  |  E board / exit when landed  |  Space jump / climb  |  Ctrl descend  |  Shift cruise"),FLinearColor::White,30,60);
    const FString Hint=Pilot->TransitHint();
    if(!Hint.IsEmpty()) DrawText(Hint,FLinearColor(.42f,.9f,1.f),30,116);
    const FVector Up = Pilot->GetActorLocation().GetSafeNormal();
    const double Lat = FMath::RadiansToDegrees(FMath::Asin(Up.Z));
    const double Lon = FMath::RadiansToDegrees(FMath::Atan2(Up.Y,Up.X));
    DrawText(FString::Printf(TEXT("LAT  %.2f    LON  %.2f    TERRAIN  %+.1f m"),Lat,Lon,(SurveyTerrain::GroundRadius(Up)-SurveyTerrain::MeanRadius)/100.),FLinearColor::White,30,88);
}
