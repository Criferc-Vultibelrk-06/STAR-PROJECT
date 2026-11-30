#include "QuarryBasaltOutcrop.h"
#include "HAL/FileManager.h"
#include "Materials/MaterialInterface.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "ProceduralMeshComponent.h"
#include "UObject/ConstructorHelpers.h"

namespace
{
// The Blender exporter writes only local metre-space vertices and triangulated faces.
bool LoadOutcrop(const FString& Path, TArray<FVector>& Vertices, TArray<int32>& Indices)
{
    const int64 Bytes = IFileManager::Get().FileSize(*Path);
    FString Source;
    if (Bytes <= 0 || Bytes > 4 * 1024 * 1024 || !FFileHelper::LoadFileToString(Source, *Path))
        return false;

    TArray<FString> Lines, Fields;
    Source.ParseIntoArrayLines(Lines);
    for (FString& Line : Lines)
    {
        Line.TrimStartAndEndInline();
        if (Line.IsEmpty() || Line.StartsWith(TEXT("#"))) continue;
        Line.ParseIntoArrayWS(Fields);
        if (Fields.Num() != 4) return false;
        if (Fields[0] == TEXT("v"))
        {
            if (Vertices.Num() >= 16384) return false;
            FVector P;
            if (!LexTryParseString(P.X, *Fields[1]) || !LexTryParseString(P.Y, *Fields[2])
                || !LexTryParseString(P.Z, *Fields[3]) || P.ContainsNaN() || P.SizeSquared() > 625.)
                return false;
            // Reflect Blender's right-handed coordinates into Unreal's left-handed centimetres.
            Vertices.Emplace(P.X * 100., -P.Y * 100., P.Z * 100.);
        }
        else if (Fields[0] == TEXT("f"))
        {
            if (Indices.Num() >= 32768 * 3) return false;
            for (int32 Corner = 1; Corner <= 3; ++Corner)
            {
                int32 Index;
                if (!LexTryParseString(Index, *Fields[Corner]) || Index < 1 || Index > Vertices.Num())
                    return false;
                Indices.Add(Index - 1);
            }
        }
        else return false;
    }
    return !Indices.IsEmpty();
}
}

AQuarryBasaltOutcrop::AQuarryBasaltOutcrop()
{
    Rock = CreateDefaultSubobject<UProceduralMeshComponent>(TEXT("BasaltExposure"));
    SetRootComponent(Rock);
    Rock->SetCollisionProfileName(TEXT("BlockAll"));
    Rock->SetCollisionResponseToChannel(ECC_GameTraceChannel1, ECR_Block);
    Rock->SetCanEverAffectNavigation(false);
    static ConstructorHelpers::FObjectFinder<UMaterialInterface> Basalt(TEXT("/Game/Survey/Geology/MI_BasaltBlock"));
    if (Basalt.Succeeded()) Rock->SetMaterial(0, Basalt.Object);
}

bool AQuarryBasaltOutcrop::HasGeometry() const
{
    return Rock->GetNumSections() > 0;
}

void AQuarryBasaltOutcrop::OnConstruction(const FTransform& Transform)
{
    Super::OnConstruction(Transform);
    SurveyGeologyMesh::LoadSection(*Rock, TEXT("QuarryBasalt.obj"), true);
}

void SurveyGeologyMesh::LoadSection(UProceduralMeshComponent& Mesh, const TCHAR* Filename, bool bCreateCollision)
{
    if (Mesh.GetNumSections() > 0) return;
    TArray<FVector> Source;
    TArray<int32> Faces;
    const FString Path = FPaths::ProjectContentDir() / TEXT("SurveyData") / Filename;
    if (!LoadOutcrop(Path, Source, Faces))
    {
        UE_LOG(LogTemp, Error, TEXT("Missing or invalid geology mesh: %s"), *Path);
        return;
    }

    // Split normals at the joints so the planar fracture faces stay sharp.
    TArray<FVector> Vertices, Normals;
    TArray<int32> Indices;
    Vertices.Reserve(Faces.Num());
    Normals.Reserve(Faces.Num());
    Indices.Reserve(Faces.Num());
    for (int32 I = 0; I < Faces.Num(); I += 3)
    {
        const FVector& A = Source[Faces[I]];
        const FVector& B = Source[Faces[I+1]];
        const FVector& C = Source[Faces[I+2]];
        const FVector Normal = FVector::CrossProduct(C-A, B-A).GetSafeNormal();
        if (Normal.IsNearlyZero()) continue;
        for (int32 Corner = 0; Corner < 3; ++Corner)
        {
            Indices.Add(Vertices.Add(Source[Faces[I+Corner]]));
            Normals.Add(Normal);
        }
    }
    if (!Indices.IsEmpty())
        Mesh.CreateMeshSection_LinearColor(0, Vertices, Indices, Normals, {}, {}, {}, bCreateCollision);
}
