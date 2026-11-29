#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "QuarryBasaltOutcrop.generated.h"

class UProceduralMeshComponent;
namespace SurveyGeologyMesh
{
    void LoadSection(UProceduralMeshComponent& Mesh, const TCHAR* Filename, bool bCreateCollision);
}

UCLASS()
class AQuarryBasaltOutcrop : public AActor
{
    GENERATED_BODY()

public:
    AQuarryBasaltOutcrop();
    virtual void OnConstruction(const FTransform& Transform) override;
    bool HasGeometry() const;

private:
    UPROPERTY(VisibleAnywhere) TObjectPtr<class UProceduralMeshComponent> Rock;
};
