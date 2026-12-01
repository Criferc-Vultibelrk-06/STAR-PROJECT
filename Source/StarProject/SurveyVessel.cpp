#include "SurveyVessel.h"
#include "ProceduralMeshComponent.h"
#include "Components/PointLightComponent.h"
#include "Materials/MaterialInterface.h"
#include "GameFramework/Actor.h"

namespace
{
enum Finish { Alloy, Composite, Glass, Lamp, Amber, FinishCount };
struct FSurface
{
    TArray<FVector> Positions, Normals;
    TArray<int32> Indices;
    TArray<FVector2D> UV;
};

struct FBuilder
{
    FSurface Surfaces[FinishCount];

    void Quad(Finish M, FVector A, FVector B, FVector C, FVector D)
    {
        auto& S = Surfaces[M];
        const int I = S.Positions.Num();
        const FVector N = FVector::CrossProduct(B-A,C-A).GetSafeNormal();
        S.Positions.Append({A,B,C,D});
        S.Normals.Append({N,N,N,N});
        S.Indices.Append({I,I+2,I+1,I,I+3,I+2});
        S.UV.Append({{0,0},{1,0},{1,1},{0,1}});
    }

    // Extrude a convex outline. Front, back and edge faces retain flat facet normals.
    void Plate(Finish M, TArray<FVector> P, FVector Depth)
    {
        for(int I=1; I+1<P.Num(); ++I)
        {
            Quad(M,P[0],P[I],P[I+1],P[I+1]);
            Quad(M,P[0]+Depth,P[I+1]+Depth,P[I]+Depth,P[I]+Depth);
        }
        for(int I=0; I<P.Num(); ++I)
        {
            const FVector A=P[I], B=P[(I+1)%P.Num()];
            Quad(M,B,A,A+Depth,B+Depth);
        }
    }

    void Beam(Finish M, FVector A, FVector B, double Width, double Height)
    {
        const FVector Axis=(B-A).GetSafeNormal();
        const FVector Right=FVector::CrossProduct(FMath::Abs(Axis.Z)>.95 ? FVector::XAxisVector : FVector::ZAxisVector,Axis).GetSafeNormal()*Width*.5;
        const FVector Up=FVector::CrossProduct(Axis,Right).GetSafeNormal()*Height*.5;
        Plate(M,{A+Right+Up,A+Right-Up,A-Right-Up,A-Right+Up},B-A);
    }

    void Ring(Finish M,FVector Center,FVector Axis,double Outer,double Inner,double Length)
    {
        FVector U,V;
        Axis.FindBestAxisVectors(U,V);
        for(int I=0; I<32; ++I)
        {
            auto Radial=[&](int K){const double T=K*UE_TWO_PI/32.;return U*FMath::Cos(T)+V*FMath::Sin(T);};
            const FVector A=Radial(I), B=Radial(I+1), End=Center+Axis*Length;
            Quad(M,Center+A*Outer,Center+B*Outer,End+B*Outer,End+A*Outer);
            Quad(M,End+A*Outer,End+B*Outer,End+B*Inner,End+A*Inner);
            Quad(M,End+A*Inner,End+B*Inner,Center+B*Inner,Center+A*Inner);
            Quad(M,Center+B*Outer,Center+A*Outer,Center+A*Inner,Center+B*Inner);
        }
    }

    UProceduralMeshComponent* Install(AActor& Ship,const TCHAR* Name)
    {
        auto* Mesh=NewObject<UProceduralMeshComponent>(&Ship,Name);
        Mesh->SetupAttachment(Ship.GetRootComponent());
        Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        const TCHAR* Paths[]={TEXT("/Game/Survey/Vessel/M_Alloy"),TEXT("/Game/Survey/Vessel/M_Composite"),
            TEXT("/Game/Survey/Vessel/M_Laminate"),TEXT("/Game/Survey/Port/M_IceLight"),TEXT("/Game/Survey/Port/M_AmberLight")};
        for(int I=0; I<FinishCount; ++I)
        {
            const auto& S=Surfaces[I];
            if(S.Positions.IsEmpty()) continue;
            Mesh->CreateMeshSection_LinearColor(I,S.Positions,S.Indices,S.Normals,S.UV,{}, {},false);
            Mesh->SetMaterial(I,LoadObject<UMaterialInterface>(nullptr,Paths[I]));
        }
        Mesh->RegisterComponent();
        return Mesh;
    }
};
}

void SurveyVessel::Build(AActor& Ship,TArray<TObjectPtr<UProceduralMeshComponent>>& LadderStages)
{
    FBuilder H;
    // Each section traces the lower chine, shoulder and roof. The forward
    // pressure shell is hollow, with continuous glazing above the sill.
    struct FStation { double X,Width,Base,Sill,Roof,RoofWidth; };
    const FStation Stations[]={
        {-865,133,-85,45,102,102},{-675,175,-106,66,135,112},
        {-145,157,-110,71,150,91},{95,149,-110,68,151,95},
        {351,149,-110,68,151,95},{565,134,-108,28,149,87},
        {851,76,-85,-13,47,44},{950,20,-59,-38,-26,13}};
    auto Loop=[](FStation S,TArray<FVector>& P){
        for(auto YZ : TArray<FVector2D>{{-S.Width*.72,S.Base},{S.Width*.72,S.Base},{S.Width,S.Sill},
            {S.RoofWidth,S.Roof},{-S.RoofWidth,S.Roof},{-S.Width,S.Sill}})
            P.Emplace(S.X,YZ.X,YZ.Y);
    };
    TArray<FVector> Last;
    for(int I=0; I<UE_ARRAY_COUNT(Stations); ++I)
    {
        TArray<FVector> P; Loop(Stations[I],P);
        if(I==0 || I==UE_ARRAY_COUNT(Stations)-1)
            H.Plate(Composite,P,FVector(I==0?1.:-1.,0,0));
        if(I>0) for(int J=0; J<6; ++J)
        {
            const int K=(J+1)%6;
            const bool Pane=I>=5 && J>=2 && J<=4;
            H.Quad(Pane?Glass:Composite,Last[J],Last[K],P[K],P[J]);
            if(I>=4 && J!=0)
            {
                // Terminate the longitudinal rails inside the nose cap.
                const FVector RailEnd=I==UE_ARRAY_COUNT(Stations)-1 ? FMath::Lerp(P[J],Last[J],.05) : P[J];
                H.Beam(Alloy,Last[J],RailEnd,6,6);
                if(I==5) H.Beam(Alloy,P[J],P[K],6,6);
            }
        }
        Last=MoveTemp(P);
    }
    H.Plate(Alloy,{{94,-114,-96},{710,-82,-96},{785,0,-96},{710,82,-96},{94,114,-96}},{0,0,-7});
    H.Plate(Composite,{{95,-140,-95},{95,140,-95},{95,94,149},{95,-94,149}},{-8,0,0});
    for(double S : {-1.,1.})
    {
        const FVector Axis(0,S,0);
        const FVector Door(220,S*149,9);
        H.Ring(Alloy,Door,Axis,120,104,16);
        H.Ring(Composite,Door+Axis*15,Axis,104,0,3);
        H.Ring(Alloy,Door+Axis*19,Axis,91,87,2);
        H.Beam(Alloy,Door+Axis*22+FVector(-80,0,-6),Door+Axis*22+FVector(80,0,-6),8,12);
        // Inner pressure-door lining and mechanical latch.
        const FVector Lining(220,S*103,9);
        H.Ring(Composite,Lining,Axis,99,0,4);
        H.Ring(Alloy,Lining-Axis*3,Axis,101,93,4);
        H.Beam(Alloy,Lining+FVector(-49,-S*6,0),Lining+FVector(49,-S*6,0),6,7);
        H.Beam(Amber,Lining+FVector(-20,-S*10,13),Lining+FVector(20,-S*10,13),3,3);
        // Upper and lower wings on each side, swept back at the leading edge.
        for(double Tier : {-1.,1.})
        {
            const double Z=Tier*98, Tip=Tier>0?405.:437.5;
            auto Wing=[&](double X,double Y,double Lift){return FVector(X,S*Y,Z+Tier*Lift);};
            H.Plate(Alloy,{Wing(60,128,0),Wing(-139,Tip-27,18),Wing(-660,Tip,25),
                Wing(-803,Tip-45,19),Wing(-714,142,0)},FVector(0,0,-12*Tier));
            H.Plate(Composite,{Wing(-14,164,5),Wing(-164,Tip-50,22),Wing(-647,Tip-20,29),
                Wing(-739,Tip-52,24),Wing(-683,168,5)},FVector(0,0,-4*Tier));
            for(int I=0;I<5;++I)
                H.Beam(Alloy,Wing(-510-25*I,Tip-112,25),Wing(-529-25*I,Tip-38,30),6,4);
        }
        // Raised armour islands and a narrow swept spar break up each wing deck.
        for(double Tier : {-1.,1.})
        {
            const double Z=Tier*98.;
            auto W=[&](double X,double Y,double D){return FVector(X,S*Y,Z+Tier*D);};
            for(int I=0;I<3;++I)
            {
                const double X=-210.-I*126;
                H.Plate(Composite,{W(X,226,20),W(X-22,307,27),W(X-114,317,29),
                    W(X-100,220,20)},FVector(0,0,Tier*5.));
                H.Beam(Alloy,W(X-17,226,27),W(X-38,295,33),4,4);
            }
            H.Beam(Alloy,W(-76,180,15),W(-242,330,35),9,6);
        }
        // Twin recessed exhaust bells, jackets, longitudinal conduits and hot rings.
        const FVector Exhaust(-850,S*92,8), Back(-1,0,0);
        H.Ring(Alloy,Exhaust,Back,83,64,73);
        H.Ring(Composite,Exhaust+Back*72,Back,76,53,28);
        H.Ring(Lamp,Exhaust+Back*89,Back,56,47,3);
        H.Ring(Composite,Exhaust+Back*48,Back,61,0,3);
        for(int I=0;I<6;++I) H.Ring(Alloy,{-580.-I*38,S*92,65},Back,74,61,13);
        H.Beam(Alloy,{-820,S*88,115},{-126,S*97,154},23,22);
        H.Beam(Composite,{-657,S*72,162},{-283,S*76,202},42,40);
        H.Beam(Alloy,{-492,S*77,209},{-297,S*76,222},12,15);
        H.Beam(Alloy,{-325,S*76,225},{-297,S*76,225},12,10);
        // Deployed composite ladder sleeves and alloy rungs nest below each hatch.
        for(int I=0;I<4;++I)
        {
            FBuilder Steps;
            const FVector Step(220,S*(173+I*21),-107-I*32);
            Steps.Beam(Alloy,Step-FVector(47,0,0),Step+FVector(47,0,0),18,7);
            for(double X : {-46.,46.})
                Steps.Beam(Composite,Step+FVector(X,-S*14,20),Step+FVector(X,S*10,-15),11-I,11-I);
            LadderStages.Add(Steps.Install(Ship,*FString::Printf(TEXT("Ladder_%s_%d"),S<0?TEXT("Port"):TEXT("Starboard"),I)));
        }
        // Landing skids support the closed hull independently of ladder deployment.
        for(double X : {-540.,320.})
        {
            H.Beam(Alloy,{X,S*80,-99},{X-42,S*119,-211},18,19);
            H.Beam(Composite,{X-108,S*119,-213},{X+37,S*119,-213},30,14);
        }
        H.Beam(Lamp,{120,S*93,-84},{421,S*93,-84},4,3);
        H.Beam(Alloy,{606,S*59,-85},{646,S*59,16},12,14);
        H.Beam(Alloy,{520,S*32,-54},{520,S*32,-29},6,8);
        H.Beam(Composite,{508,S*32,-27},{551,S*32,-27},10,7);
        H.Beam(Composite,{157,S*60,-95},{438,S*60,-95},4,2);
    }
    // Pilot's station, with a clear standing aisle behind the seat.
    H.Beam(Alloy,{540,0,-94},{540,0,-58},17,22);
    H.Beam(Composite,{508,0,-55},{560,0,-55},55,14);
    H.Beam(Composite,{507,0,-54},{496,0,23},52,12);
    // Three inset instrument screens face the seated pilot. Keep the panel
    // below the horizon so the wraparound windshield stays clear.
    H.Beam(Alloy,{651,-86,16},{651,86,16},26,13);
    for(int Panel=-1; Panel<=1; ++Panel)
    {
        const double Y=Panel*49.;
        auto Screen=[Y](double U,double V){return FVector(635.+V*.36,Y+U,14.+V);};
        H.Plate(Composite,{Screen(-23,0),Screen(23,0),Screen(23,18),Screen(-23,18)},{4,0,-1});
        for(int Line=0;Line<3;++Line)
            H.Beam(Line==1 && Panel<0?Amber:Lamp,Screen(-18,4+Line*4)-FVector(1,0,0),
                Screen(12.-Line*5,4+Line*4)-FVector(1,0,0),1.1,1.);
    }
    H.Beam(Composite,{499,0,17},{496,0,36},35,11);
    H.Install(Ship,TEXT("SurveyVesselHull"));
    auto* Light=NewObject<UPointLightComponent>(&Ship,TEXT("CabinReadingLight"));
    Light->SetupAttachment(Ship.GetRootComponent());
    Light->SetRelativeLocation(FVector(420,0,128));
    Light->SetIntensity(1050.f);
    Light->SetAttenuationRadius(630.f);
    Light->SetLightColor(FLinearColor(.82f,.91f,1.f));
    Light->SetCastShadows(true);
    Light->RegisterComponent();
}
