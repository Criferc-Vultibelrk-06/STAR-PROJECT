#pragma once

#include "ProceduralMeshComponent.h"
#include "../Prototype/VolcanicFieldScene.h"

namespace VolcanicFieldMaterialHit
{
inline double Crossing(FVector2D Center,FVector2D Bearing,double Fraction)
{
    double Inside=0., Outside=0.;
    while (Outside<4500. && AVolcanicFieldScene::VolcanicCoverage(Center+Bearing*Outside)>Fraction)
    {
        Inside=Outside;
        Outside+=10.;
    }
    for (int32 I=0; I<20; ++I)
    {
        const double Mid=.5*(Inside+Outside);
        if (AVolcanicFieldScene::VolcanicCoverage(Center+Bearing*Mid)>Fraction) Inside=Mid;
        else Outside=Mid;
    }
    return .5*(Inside+Outside);
}

// FaceIndex counts cooked triangles in section order.
inline bool Read(UProceduralMeshComponent& Mesh,const FHitResult& Hit,double& Coverage,double& Slope)
{
    if (Hit.FaceIndex < 0) return false;
    int32 Face = Hit.FaceIndex;
    for (int32 Slot=0; Slot<Mesh.GetNumSections(); ++Slot)
    {
        const FProcMeshSection* S = Mesh.GetProcMeshSection(Slot);
        if (!S || !S->bEnableCollision) continue;
        const int32 Count = S->ProcIndexBuffer.Num()/3;
        if (Face >= Count) { Face -= Count; continue; }
        const uint32* Tri = &S->ProcIndexBuffer[3*Face];
        const auto& V=S->ProcVertexBuffer;
        const auto& A=V[Tri[0]]; const auto& B=V[Tri[1]]; const auto& C=V[Tri[2]];
        const FVector Local=Mesh.GetComponentTransform().InverseTransformPosition(Hit.ImpactPoint);
        const FVector W=FMath::ComputeBaryCentric2D(Local,A.Position,B.Position,C.Position);
        Coverage=Slot==1 ? 0. : (W.X*A.Color.A + W.Y*B.Color.A + W.Z*C.Color.A)/255.;
        const FVector Normal=(W.X*A.Normal + W.Y*B.Normal + W.Z*C.Normal).GetSafeNormal();
        Slope=FMath::RadiansToDegrees(FMath::Acos(FMath::Clamp(Normal.Dot(Hit.ImpactPoint.GetSafeNormal()),-1.,1.)));
        return true;
    }
    return false;
}
}
