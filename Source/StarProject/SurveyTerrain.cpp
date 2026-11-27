#include "SurveyTerrain.h"

namespace
{
struct FFace { FVector N, U, V; };
const FFace Faces[] = {
    {{1,0,0},{0,1,0},{0,0,1}}, {{-1,0,0},{0,-1,0},{0,0,1}},
    {{0,1,0},{-1,0,0},{0,0,1}}, {{0,-1,0},{1,0,0},{0,0,1}},
    {{0,0,1},{1,0,0},{0,1,0}}, {{0,0,-1},{1,0,0},{0,-1,0}}
};

double SmoothRadius(const FVector& N)
{
    const double Hills = 790.*FMath::Sin(5.*N.Y+3.*N.Z)*FMath::Cos(4.*N.X-2.*N.Z)
        + 230.*FMath::Sin(13.*N.Z+7.*N.X)*FMath::Cos(9.*N.Y);
    // An elongated summit and a neighbouring impact basin near the starting hemisphere.
    const double Ridge = 5100.*FMath::Exp(-FMath::Square((N.Y-.32)/.13)
        -FMath::Square((N.Z-.085)/.24)-5.*FMath::Square(N.X-.94));
    const double BasinDistance = FVector::Dist(N,FVector(.89,.42,-.17).GetSafeNormal());
    const double Basin = -1850.*FMath::Exp(-FMath::Square(BasinDistance/.16))
        + 680.*FMath::Exp(-FMath::Square((BasinDistance-.19)/.055));
    const double SpawnBlend = FMath::SmoothStep(.045,.15,FVector::Dist(N,FVector::XAxisVector));
    return SurveyTerrain::MeanRadius + SpawnBlend*(Hills+Ridge+Basin);
}
}

FVector SurveyTerrain::Vertex(int Face, int X, int Y)
{
    const FFace& F = Faces[Face];
    const FVector N = (F.N + F.U*((2.*X-Cells)/Cells) + F.V*((2.*Y-Cells)/Cells)).GetSafeNormal();
    return N*SmoothRadius(N);
}

double SurveyTerrain::GroundRadius(const FVector& Direction)
{
    const FVector N = Direction.GetSafeNormal();
    int Face = 0;
    for (int I=1; I<6; ++I)
        if (FVector::DotProduct(N,Faces[I].N)>FVector::DotProduct(N,Faces[Face].N)) Face=I;
    const FFace& F = Faces[Face];
    const FVector Cube = N/FVector::DotProduct(N,F.N);
    const double U = (1.+FVector::DotProduct(Cube,F.U))*Cells*.5;
    const double V = (1.+FVector::DotProduct(Cube,F.V))*Cells*.5;
    const int X = FMath::Clamp(FMath::FloorToInt(U),0,Cells-1);
    const int Y = FMath::Clamp(FMath::FloorToInt(V),0,Cells-1);
    const FVector B = Vertex(Face,X+1,Y), C = Vertex(Face,X,Y+1);
    const FVector A = U-X+V-Y<=1. ? Vertex(Face,X,Y) : Vertex(Face,X+1,Y+1);
    const FVector Plane = FVector::CrossProduct(B-A,C-A);
    return FVector::DotProduct(Plane,A)/FVector::DotProduct(Plane,N);
}

FVector SurveyTerrain::Normal(const FVector& N)
{
    FVector U,V;
    N.FindBestAxisVectors(U,V);
    auto Sample=[](FVector P){ P.Normalize(); return P*SmoothRadius(P); };
    const FVector Du=Sample(N+.001*U)-Sample(N-.001*U);
    const FVector Dv=Sample(N+.001*V)-Sample(N-.001*V);
    const FVector Result=FVector::CrossProduct(Du,Dv).GetSafeNormal();
    return FVector::DotProduct(Result,N)>0. ? Result : -Result;
}
