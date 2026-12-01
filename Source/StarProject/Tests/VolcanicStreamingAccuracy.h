// Included within the VolcanicStreaming test namespace. Positions use the same
// body-space reprojection as the streamed payload for this exact group placement.
namespace OverviewAccuracy
{
constexpr int32 Bins = 384;
constexpr double ReferenceX = SurveyTerrain::MeanRadius;

double CrossXY(FVector A,FVector B,FVector C)
{
    return (B.X-A.X)*(C.Y-A.Y)-(B.Y-A.Y)*(C.X-A.X);
}

struct FFace
{
    FVector V[3];
    double Orientation, DX, DY;
    int32 LastSeen=INDEX_NONE;

    void Prepare()
    {
        Orientation=CrossXY(V[0],V[1],V[2]);
        const FVector A=V[1]-V[0], B=V[2]-V[0];
        DX=(A.Z*B.Y-B.Z*A.Y)/Orientation;
        DY=(A.X*B.Z-B.X*A.Z)/Orientation;
    }

    double InverseDepth(FVector P) const { return V[0].Z+DX*(P.X-V[0].X)+DY*(P.Y-V[0].Y); }
};

// In a central (cube-face) projection a plane's inverse axial depth is affine.
// The maximum of the difference of two such functions on a convex polygon is at
// a vertex. Clip each reference triangle by every touching overview triangle so
// sharp scarps and diagonals never depend on a random sample or a probe spacing.
void Overlap(const FVector (&Ref)[3],const FFace& Far,double& MaxError,double& Area)
{
    FVector Current[9], Next[9];
    int32 N=3;
    for (int32 J=0; J<3; ++J) Current[J]=Ref[J];
    for (int32 Edge=0; Edge<3 && N; ++Edge)
    {
        int32 Out=0;
        FVector Last=Current[N-1];
        const FVector A=Far.V[Edge], B=Far.V[(Edge+1)%3];
        const double Sign=Far.Orientation<0. ? -1. : 1.;
        double Old=Sign*CrossXY(A,B,Last);
        for (int32 J=0; J<N; ++J)
        {
            const FVector P=Current[J];
            const double New=Sign*CrossXY(A,B,P);
            if ((Old<0.)!=(New<0.)) Next[Out++]=FMath::Lerp(Last,P,Old/(Old-New));
            if (New>=0.) Next[Out++]=P;
            Last=P; Old=New;
        }
        N=Out;
        for (int32 J=0; J<N; ++J) Current[J]=Next[J];
    }
    if (N<3) return;
    double DoubleArea=0.;
    for (int32 J=1; J+1<N; ++J) DoubleArea+=CrossXY(Current[0],Current[J],Current[J+1]);
    if (FMath::Abs(DoubleArea)<1.e-10) return;
    Area+=FMath::Abs(DoubleArea);
    for (int32 J=0; J<N; ++J)
        MaxError=FMath::Max(MaxError,FMath::Abs(Current[J].Z-Far.InverseDepth(Current[J])));
}
}

bool ValidateOverview(UProceduralMeshComponent& High,UProceduralMeshComponent& Low,
    const FGroup& Original,const FGroup& Dest,FAutomationTestBase& Test)
{
    using namespace OverviewAccuracy;
    TArray<FFace> Coarse;
    TArray<TArray<int32>> Buckets;
    Buckets.SetNum(Bins*Bins);
    auto Cell=[&](double P,double Start,double Extent)
    { return FMath::Clamp(FMath::FloorToInt((P-Start)*Bins/Extent),0,Bins-1); };
    auto Bounds=[&](const FVector (&V)[3])
    {
        return FIntRect(Cell(FMath::Min3(V[0].X,V[1].X,V[2].X),Dest.Low.X,Dest.Extent.X),
                        Cell(FMath::Min3(V[0].Y,V[1].Y,V[2].Y),Dest.Low.Y,Dest.Extent.Y),
                        Cell(FMath::Max3(V[0].X,V[1].X,V[2].X),Dest.Low.X,Dest.Extent.X),
                        Cell(FMath::Max3(V[0].Y,V[1].Y,V[2].Y),Dest.Low.Y,Dest.Extent.Y));
    };
    double MaxAxial=0.,MaxRadius=0.,MaxRayRatio=1.,MaxError=0.,ReferenceArea=0.,MatchedArea=0.;
    int32 Checked=0;
    for (auto* Mesh : {&Low,&High})
    {
        for (int32 Slot=0; Slot<Mesh->GetNumSections(); ++Slot)
        {
            const auto* Section=Mesh->GetProcMeshSection(Slot);
            if (!Section || !Section->bEnableCollision) return false;
            TArray<FVector> Vertices;
            Vertices.Reserve(Section->ProcVertexBuffer.Num());
            for (const auto& Vertex:Section->ProcVertexBuffer)
            {
                const FVector Source=Mesh->GetComponentTransform().TransformPosition(Vertex.Position);
                const FVector World=Reproject(Source,Original,Dest);
                const double Radius=World.Size();
                MaxAxial=FMath::Max(MaxAxial,World.X);
                MaxRadius=FMath::Max(MaxRadius,Radius);
                MaxRayRatio=FMath::Max(MaxRayRatio,Radius/World.X);
                const FVector2D Grid=GridPoint(World);
                Vertices.Emplace(Grid.X,Grid.Y,ReferenceX*(ReferenceX/World.X-1.));
            }
            for (int32 I=0; I<Section->ProcIndexBuffer.Num(); I+=3)
            {
                const auto* Index=Section->ProcIndexBuffer.GetData()+I;
                const FVector V[]={Vertices[Index[0]],Vertices[Index[1]],Vertices[Index[2]]};
                const FIntRect Box=Bounds(V);
                if (Mesh==&Low)
                {
                    const int32 Id=Coarse.AddDefaulted();
                    FFace& Face=Coarse[Id];
                    for (int32 J=0; J<3; ++J) Face.V[J]=V[J];
                    if (FMath::Abs(CrossXY(V[0],V[1],V[2]))<1.e-10) continue;
                    Face.Prepare();
                    for (int32 Y=Box.Min.Y; Y<=Box.Max.Y; ++Y)
                        for (int32 X=Box.Min.X; X<=Box.Max.X; ++X) Buckets[Y*Bins+X].Add(Id);
                }
                else
                {
                    ++Checked;
                    ReferenceArea+=FMath::Abs(CrossXY(V[0],V[1],V[2]));
                    for (int32 Y=Box.Min.Y; Y<=Box.Max.Y; ++Y)
                        for (int32 X=Box.Min.X; X<=Box.Max.X; ++X)
                            for (int32 Id:Buckets[Y*Bins+X])
                            {
                                FFace& Far=Coarse[Id];
                                if (Far.LastSeen==Checked) continue;
                                Far.LastSeen=Checked;
                                Overlap(V,Far,MaxError,MatchedArea);
                            }
                }
            }
        }
    }
    double MinEyeRadius=TNumericLimits<double>::Max();
    for (int32 I=0; I<=TravelFrames; ++I)
        MinEyeRadius=FMath::Min(MinEyeRadius,EyeAt(FVector2D(90000.,-65000.)*(1.-double(I)/TravelFrames),36000.).Size());
    // For normalized screen position q and world displacement d, the change
    // in q is (d.xy - q*d.z)/(z + d.z). If either endpoint is visible, the
    // numerator norm is at most |d|*sqrt(1+|q|^2) and z >= range/sqrt(1+|q|^2).
    // This also bounds points crossing a screen edge, without a probe-spacing limit.
    const double Gap=MaxError*FMath::Square(MaxAxial/ReferenceX)*MaxRayRatio;
    const double Focal=640./FMath::Tan(FMath::DegreesToRadians(46.));
    const double MinDistance=MinEyeRadius-MaxRadius;
    const double CornerFactor=FMath::Sqrt(1.+FMath::Square(640./Focal)+FMath::Square(360./Focal));
    const double MinDepth=MinDistance/CornerFactor-Gap;
    const double Pixels=Focal*CornerFactor*Gap/MinDepth;
    const double Coverage=MatchedArea/ReferenceArea;
    Test.AddInfo(FString::Printf(TEXT("Overview complete face overlay: %d reference / %d overview triangles; area ratio %.10f; maximum radial bound %.3f m; minimum distance %.3f km; projected bound %.4f px (1280x720, HFOV 92)"),
        Checked,Coarse.Num(),Coverage,Gap*.01,MinDistance*.00001,Pixels));
    UE_LOG(LogTemp,Display,TEXT("Overview overlay: %d vs %d triangles, %.3f m, %.4f px, area %.10f"),Checked,Coarse.Num(),Gap*.01,Pixels,Coverage);
    return Test.TestTrue(TEXT("Overview covers the complete native footprint"),FMath::Abs(1.-Coverage)<1.e-7)
        && Test.TestTrue(TEXT("Full-route geometric displacement stays below one screen pixel"),
            MinDepth>0. && Pixels<=1.);
}
