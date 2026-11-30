#include "SurveyTerrain.h"

namespace
{
struct FFace { FVector N, U, V; };
const FFace TerrainFaces[] = {
    {{1,0,0},{0,1,0},{0,0,1}}, {{-1,0,0},{0,-1,0},{0,0,1}},
    {{0,1,0},{-1,0,0},{0,0,1}}, {{0,-1,0},{1,0,0},{0,0,1}},
    {{0,0,1},{1,0,0},{0,1,0}}, {{0,0,-1},{1,0,0},{0,-1,0}}
};

// A shared cube-face axis keeps borders watertight while resolving the port at
// 40 m intervals. Eight geometric bands link that grid to the planetary mesh.
double AxisCoord(int Index)
{
    const int Signed=Index-SurveyTerrain::Cells/2, I=FMath::Abs(Signed);
    const double FirstGlobal=1./48.;
    double Distance;
    if(I<=16) Distance=I*4000./SurveyTerrain::MeanRadius;
    else if(I<=24) Distance=64000./SurveyTerrain::MeanRadius*FMath::Pow(FirstGlobal*SurveyTerrain::MeanRadius/64000.,(I-16)/8.);
    else Distance=FirstGlobal+(I-24)*(1.-FirstGlobal)/48.;
    return Signed<0?-Distance:Distance;
}
double GridPosition(double Axis)
{
    int Low=0, High=SurveyTerrain::Cells;
    while(High-Low>1)
    {
        const int Mid=(Low+High)/2;
        if(AxisCoord(Mid)<=Axis) Low=Mid; else High=Mid;
    }
    const double A=AxisCoord(Low);
    return Low+FMath::Clamp((Axis-A)/(AxisCoord(High)-A),0.,1.);
}
double SmoothRadius(const FVector& N)
{
    const double Hills = 790.*FMath::Sin(5.*N.Y+3.*N.Z)*FMath::Cos(4.*N.X-2.*N.Z)
        + 230.*FMath::Sin(13.*N.Z+7.*N.X)*FMath::Cos(9.*N.Y);
    // An elongated summit and a neighbouring impact basin near the starting hemisphere.
    const double RidgeRelief = 5100.*FMath::Exp(-FMath::Square((N.Y-.32)/.13)
        -FMath::Square((N.Z-.085)/.24)-5.*FMath::Square(N.X-.94));
    const double BasinDistance = FVector::Dist(N,FVector(.89,.42,-.17).GetSafeNormal());
    const double BasinRelief = -1850.*FMath::Exp(-FMath::Square(BasinDistance/.16))
        + 680.*FMath::Exp(-FMath::Square((BasinDistance-.19)/.055));
    const double SpawnBlend = FMath::SmoothStep(.045,.15,FVector::Dist(N,FVector::XAxisVector));
    const double Natural = SurveyTerrain::MeanRadius + 55.*SpawnBlend*(Hills+RidgeRelief+BasinRelief);
    if(N.X<.85) return Natural;
    // Metropolitan valley: level airport and central avenue, then shallow
    // alluvial fans, rolling dunes and distant foothills, measured in metres.
    const double E=SurveyTerrain::MeanRadius*N.Y/N.X*.01;
    const double S=SurveyTerrain::MeanRadius*N.Z/N.X*.01;
    const double Distance=FMath::Sqrt(FMath::Square((E-265.)/610.)+FMath::Square(S/410.));
    if(Distance>30.) return Natural;
    const double Grade=FMath::SmoothStep(.53,1.55,Distance);
    const double Apron=FMath::SmoothStep(0.,100.,FMath::Max3(-60.-E,E-62.,FMath::Abs(S)-100.));
    const double Fans=8.+6.*FMath::Sin(E/210.+S/155.)+3.*FMath::Cos(S/70.-E/107.);
    const double Foothills=FMath::SmoothStep(1.4,5.3,Distance)*(53.+34.*FMath::Sin(E/690.+S/450.)+18.*FMath::Cos(S/285.));
    const double Local=SurveyTerrain::MeanRadius+(Grade*Apron*Fans+Foothills)*100.;
    return FMath::Lerp(Local,Natural,FMath::SmoothStep(11.,30.,Distance));
}
}

FVector SurveyTerrain::Vertex(int Face, int X, int Y)
{
    const FFace& F = TerrainFaces[Face];
    const FVector N = (F.N + F.U*AxisCoord(X) + F.V*AxisCoord(Y)).GetSafeNormal();
    return N*SmoothRadius(N);
}

double SurveyTerrain::GroundRadius(const FVector& Direction)
{
    const FVector N = Direction.GetSafeNormal();
    int Face = 0;
    for (int I=1; I<6; ++I)
        if (FVector::DotProduct(N,TerrainFaces[I].N)>FVector::DotProduct(N,TerrainFaces[Face].N)) Face=I;
    const FFace& F = TerrainFaces[Face];
    const FVector Cube = N/FVector::DotProduct(N,F.N);
    const double U = GridPosition(FVector::DotProduct(Cube,F.U));
    const double V = GridPosition(FVector::DotProduct(Cube,F.V));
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
    const FVector Du=Sample(N+.00001*U)-Sample(N-.00001*U);
    const FVector Dv=Sample(N+.00001*V)-Sample(N-.00001*V);
    const FVector Result=FVector::CrossProduct(Du,Dv).GetSafeNormal();
    return FVector::DotProduct(Result,N)>0. ? Result : -Result;
}
