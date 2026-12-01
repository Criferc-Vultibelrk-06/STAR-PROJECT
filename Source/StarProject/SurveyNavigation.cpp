#include "SurveyMode.h"
#include "SurveyVessel.h"
#include "SurveyPort.h"
#include "SurveyTerrain.h"
#include "SurveyGeology.h"
#include "Camera/CameraComponent.h"
#include "Components/HierarchicalInstancedStaticMeshComponent.h"
#include "Engine/TargetPoint.h"
#include "EngineUtils.h"
#include "UObject/UnrealType.h"
#include "Kismet/GameplayStatics.h"

namespace
{
FString CleanName(const FString& S){return S.TrimStartAndEnd().Left(64);}
}
void ASurveyPawn::Report(const FString& Text)
{
    Notice=Text; NoticeUntil=GetWorld()->GetTimeSeconds()+5.;
}
FString ASurveyPawn::TargetLabel(int I) const
{
    if(I==1) return TEXT("Civic Commons");
    if(I>=20 && Marks.IsValidIndex(I-20)) return Marks[I-20].Name;
    return FString::Printf(TEXT("Meridian Spaceport / Hangar %02d"),I==0?1:I);
}
FVector ASurveyPawn::TargetPosition() const
{
    if(Destination>=20 && Marks.IsValidIndex(Destination-20)) return Marks[Destination-20].Fix.Resolve();
    if(!Port) return FVector(SurveyTerrain::MeanRadius,0,0);
    if(Destination==1) return Port->StationExit(true);
    return Port->PadPosition(Destination==0?0:Destination-1);
}
bool ASurveyPawn::PadGuidance(int& Pad,double& Lateral) const
{
    if(!Port || Destination==1 || Destination>=20) return false;
    Pad=Destination==0?1:Destination;
    const FVector T=TargetPosition();
    Lateral=FVector::VectorPlaneProject(GetActorLocation()-T,T.GetSafeNormal()).Size()/100.;
    return FVector::Dist(GetActorLocation(),T)<200000.;
}
bool ASurveyPawn::MarkPosition(FString Name,const FVector& Position,const FString& Source)
{
    Name=CleanName(Name);
    if(Name.IsEmpty() || Position.ContainsNaN() || Position.IsNearlyZero()) return false;
    if(!Source.IsEmpty())
        for(int I=0;I<Marks.Num();++I)
            if(Marks[I].Source==Source && FVector::DistSquared(Marks[I].Fix.Resolve(),Position)<FMath::Square(300.))
            {Destination=20+I;Report(TEXT("Existing contact selected"));return true;}
    FSurveyMark M; M.Name=Name; M.Fix=FSurveyFix::At(Position); M.Source=Source;
    Destination=20+Marks.Add(M); Report(TEXT("Recorded: ")+Name);
    return true;
}
bool ASurveyPawn::EnterCoordinates(const FString& Name,const FString& Lat,const FString& Lon)
{
    double A=0.,B=0.;
    const FString Latitude=Lat.TrimStartAndEnd(),Longitude=Lon.TrimStartAndEnd();
    if(!Latitude.IsNumeric() || !Longitude.IsNumeric() || !LexTryParseString(A,*Latitude) || !LexTryParseString(B,*Longitude)
        || !FMath::IsFinite(A) || !FMath::IsFinite(B) || FMath::Abs(A)>90. || FMath::Abs(B)>180.) return false;
    A=FMath::DegreesToRadians(A); B=FMath::DegreesToRadians(B);
    const FVector N(FMath::Cos(A)*FMath::Cos(B),FMath::Cos(A)*FMath::Sin(B),FMath::Sin(A));
    return MarkPosition(CleanName(Name).IsEmpty()?TEXT("Surface coordinate"):Name,N*SurveyTerrain::GroundRadius(N),TEXT(""));
}
bool ASurveyPawn::RenameSelected(const FString& Name)
{
    if(!Marks.IsValidIndex(Destination-20) || CleanName(Name).IsEmpty()) return false;
    Marks[Destination-20].Name=CleanName(Name); Report(TEXT("Waypoint renamed")); return true;
}
bool ASurveyPawn::Scan()
{
    const FVector P=Camera->GetComponentLocation();
    constexpr double Range=150000.;
    FHitResult H;
    if(GetWorld()->LineTraceSingleByChannel(H,P,P+Camera->GetForwardVector()*Range,ECC_GameTraceChannel1))
    {
        if(auto* Bed=Cast<UHierarchicalInstancedStaticMeshComponent>(H.GetComponent()); Bed && Cast<ASurveyGeology>(H.GetActor())){
            FTransform T;
            if(Bed->GetInstanceTransform(H.Item,T,true))
                return MarkPosition(Bed->GetName(),T.GetLocation(),Bed->GetName());
        }
        if(Port && H.GetActor()==Port)
        {
            for(int I=0;I<ASurveyPort::HangarCount;++I)
                if(FVector::Dist(H.ImpactPoint,Port->PadPosition(I))<2400.)
                    return MarkPosition(FString::Printf(TEXT("Hangar %02d"),I+1),Port->PadPosition(I),TEXT("Landing pad"));
            return MarkPosition(FString::Printf(TEXT("Structure / %s"),*H.GetComponent()->GetName()),H.ImpactPoint,TEXT("Structure"));
        }
    }
    FVector Contact; FString Label; double Best=Range;
    auto Consider=[&](const FString& Name,const FVector& Point){
        const double D=FVector::Dist(P,Point);
        if(D<Best){Best=D;Label=Name;Contact=Point;}
    };
    if(Port){
        Consider(TEXT("Airport express station"),Port->StationExit(false));
        Consider(TEXT("Civic Commons station"),Port->StationExit(true));
    }
    for(TActorIterator<ATargetPoint> It(GetWorld());It;++It){
        const FVector Q=It->GetActorLocation();
        Consider(Q.Z>0.?TEXT("Ridge survey beacon"):TEXT("Basin survey beacon"),Q);
    }
    if(!Label.IsEmpty()) return MarkPosition(Label,Contact,Label);
    if(GetWorld()->LineTraceSingleByChannel(H,P,P+Camera->GetForwardVector()*Range,ECC_Visibility))
        return MarkPosition(TEXT("Terrain survey"),H.ImpactPoint,TEXT("Terrain"));
    Report(TEXT("No contact within 1.5 km. Aim at the surface or press M to mark here."));return false;
}
namespace
{
FVector RestoreFix(UWorld* World,const FSurveyFix& Fix,bool Landed,bool Flight)
{
    const FVector Up=Fix.Direction.GetSafeNormal();
    const double Ground=SurveyTerrain::GroundRadius(Up),Clear=Flight?220.:175.;
    double Radius=Ground+FMath::Max(Clear,Fix.Height);
    const FQuat Rot=FQuat::FindBetweenNormals(FVector::ZAxisVector,Up);
    const auto Shape=Flight?FCollisionShape::MakeSphere(160.f):FCollisionShape::MakeCapsule(32.f,75.f);
    const double Offset=Flight?0.:66.;
    // Recover from new construction or a shifted ledge before tracing back to support.
    double Step=100.;
    while(World->OverlapBlockingTestByChannel(Up*(Radius-Offset),Rot,ECC_GameTraceChannel1,Shape))
    {Radius+=Step;Step=FMath::Min(10000.,Step*2.);}
    if(Landed){
        FHitResult Hit;
        const bool Found=World->LineTraceSingleByChannel(Hit,Up*(Radius+1.),Up*(Ground-3.),ECC_GameTraceChannel1);
        Radius=(Found?FMath::Max(Ground,Hit.ImpactPoint.Size()):Ground)+Clear;
    }
    return Up*Radius;
}
FVector Tangent(const FVector& Forward,const FVector& Up)
{
    FVector F=FVector::VectorPlaneProject(Forward,Up).GetSafeNormal();
    if(F.IsNearlyZero()){FVector Spare;Up.FindBestAxisVectors(F,Spare);}return F;
}
}
bool ASurveyPawn::WriteCheckpoint()
{
    if(!bCheckpointEnabled || bFirstTick || !IsValid(Ship)) return false;
    auto* S=NewObject<USurveyJournal>();
    const FVector P=TravelTarget!=INDEX_NONE && Port?Port->StopEye(TravelTarget):bRiding && Port?Port->StationExit(Port->CityBound()):GetActorLocation();
    S->Version=2;
    S->Pilot=FSurveyFix::At(P);S->Vessel=FSurveyFix::At(ShipPosition());
    S->Forward=Heading;S->ShipForward=Ship->GetActorForwardVector();S->Pitch=Pitch;S->VesselTilt=FlightTilt;
    S->Flying=bFlying;S->PilotLanded=TravelTarget!=INDEX_NONE || bRiding || SurfaceClearance()<=(bFlying?221.:176.);
    S->VesselLanded=(!bFlying && !bInCabin) || (bFlying && S->PilotLanded);
    if(bInCabin){
        S->InCabin=true;S->CabinEye=Ship->GetActorTransform().InverseTransformPosition(P);S->CabinYaw=CabinYaw;
        S->PilotLanded=false; S->VesselLanded=bLaddersDeployed;
    }
    S->Marks=Marks;S->Destination=Destination;S->Generation=SaveGeneration+1;
    // Repeated saves at the same state (e.g. Save and quit followed by window
    // shutdown) must not evict the previous distinct generation.
    if(SaveGeneration>0){
        const FString LastSlot=Profile+FString::FromInt(SaveGeneration%2);
        auto* Last=Cast<USurveyJournal>(UGameplayStatics::LoadGameFromSlot(LastSlot,0));
        if(Last && Last->Generation==SaveGeneration && Last->Valid()){
            bool Same=true;
            for(TFieldIterator<FProperty> It(USurveyJournal::StaticClass(),EFieldIteratorFlags::ExcludeSuper);It;++It){
                if(It->GetFName()!=GET_MEMBER_NAME_CHECKED(USurveyJournal,Generation) && !It->Identical_InContainer(S,Last)){Same=false;break;}
            }
            if(Same){NextSave=GetWorld()->GetTimeSeconds()+30.;return true;}
        }
    }
    if(!S->Valid() || !UGameplayStatics::SaveGameToSlot(S,Profile+FString::FromInt(S->Generation%2),0))
    {Report(TEXT("Save failed; previous checkpoint retained"));return false;}
    SaveGeneration=S->Generation;NextSave=GetWorld()->GetTimeSeconds()+30.;return true;
}
bool ASurveyPawn::SaveAndQuit()
{
    if(!WriteCheckpoint()) return false;
    if(auto* PC=Cast<APlayerController>(GetController())) PC->ConsoleCommand(TEXT("quit"));
    return true;
}
bool ASurveyPawn::ContinueCheckpoint(bool Previous)
{
    if(!bCheckpointEnabled) return false;
    USurveyJournal* Best=nullptr;
    USurveyJournal* Older=nullptr;
    for(int I=0;I<2;++I){
        const FString Slot=Profile+FString::FromInt(I);
        if(!UGameplayStatics::DoesSaveGameExist(Slot,0)) continue;
        auto* S=Cast<USurveyJournal>(UGameplayStatics::LoadGameFromSlot(Slot,0));
        if(!S || !S->Valid())continue;
        if(!Best || S->Generation>Best->Generation){Older=Best;Best=S;}
        else if(S->Generation<Best->Generation)Older=S;
    }
    if(!Best || (Previous && !Older))return false;
    const int64 LatestGeneration=Best->Generation;
    if(Previous)Best=Older;
    CancelTransit();
    bRiding=false;bFlying=Best->Flying;JumpSpeed=0.;VerticalSpeed=0.;
    auto NearestHangar=[&](const FVector& Position){
        int Result=0;double Dist=TNumericLimits<double>::Max();
        for(int I=0;I<ASurveyPort::HangarCount;++I){
            const double D=FVector::DistSquared(Position,Port->PadPosition(I));
            if(D<Dist){Dist=D;Result=I;}
        }
        return Result;
    };
    auto MigrateLanded=[&](FSurveyFix Fix,bool Landed,bool Vessel){
        if(Port && Best->Version==1 && Landed){
            const FVector Old=Fix.Resolve();
            for(int I=0;I<19;++I){
                const FVector Pad=Port->LegacyPadPosition(I);
                const FVector Diff=Old-Pad;
                if(FMath::Abs(Diff.Dot(Pad.GetSafeNormal()))>350.)continue;
                const double Radius=I<3?2600.:3800.;
                if(FVector::VectorPlaneProject(Diff,Pad.GetSafeNormal()).Size()<Radius){
                    const FVector P=Port->PadPosition(NearestHangar(Pad));
                    Fix=FSurveyFix::At(P+P.GetSafeNormal()*(Vessel?220.:175.)+(Vessel?FVector::ZeroVector:FVector::YAxisVector*520.));
                    break;
                }
            }
        }
        return Fix;
    };
    const FVector P=RestoreFix(GetWorld(),MigrateLanded(Best->Pilot,Best->PilotLanded,bFlying),Best->PilotLanded,bFlying);
    const FVector V=bFlying?P:RestoreFix(GetWorld(),MigrateLanded(Best->Vessel,Best->VesselLanded,true),Best->VesselLanded,true);
    const FVector Up=P.GetSafeNormal(),ShipUp=V.GetSafeNormal();
    Heading=Tangent(Best->Forward,Up); Pitch=FMath::Clamp(Best->Pitch,-85.,85.);
    SetActorLocationAndRotation(P,FRotationMatrix::MakeFromZX(Up,Heading).Rotator());
    FlightTilt=Best->VesselTilt;
    const FQuat Level=FRotationMatrix::MakeFromZX(ShipUp,Tangent(Best->ShipForward,ShipUp)).ToQuat();
    Ship->SetActorLocationAndRotation(V,Level*FlightTilt.Quaternion());
    if(bFlying) SetActorRotation(Ship->GetActorQuat());
    bInCabin=Best->InCabin;
    if(bInCabin){
        EnterCabin(Best->CabinEye);CabinYaw=Best->CabinYaw;Pitch=Best->Pitch;
        SetActorRotation(Ship->GetActorQuat()*FRotator(0,CabinYaw,0).Quaternion());Heading=GetActorForwardVector();
    }
    Camera->SetRelativeLocationAndRotation(bFlying?SurveyVessel::SeatEye:FVector::ZeroVector,bFlying?FRotator::ZeroRotator:FRotator(Pitch,0.,0.));
    SetLaddersDeployed(Best->VesselLanded);
    Marks=Best->Marks;Destination=Best->Destination;
    // Journal entries retain their stable IDs (20+). Remap retired pad IDs spatially.
    if(Port && Best->Version==1 && Destination!=1 && Destination<20){
        const FVector Old=Port->LegacyPadPosition(Destination==0?0:Destination-1);
        const int Hangar=NearestHangar(Old);
        Destination=Hangar==0?0:Hangar+1;
    }
    SaveGeneration=LatestGeneration;NextSave=GetWorld()->GetTimeSeconds()+30.;
    Report(TEXT("Checkpoint restored"));return true;
}
