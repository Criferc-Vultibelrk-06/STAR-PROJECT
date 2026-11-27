#pragma once
#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "SurveyGeology.generated.h"

class UHierarchicalInstancedStaticMeshComponent;

UCLASS()
class ASurveyGeology : public AActor
{
    GENERATED_BODY()
public:
    ASurveyGeology();
    virtual void OnConstruction(const FTransform& Transform) override;
    virtual void BeginPlay() override;
    const TArray<TObjectPtr<UHierarchicalInstancedStaticMeshComponent>>& GetBeds() const { return Beds; }
private:
    UPROPERTY(VisibleAnywhere, Category="Geology")
    TArray<TObjectPtr<UHierarchicalInstancedStaticMeshComponent>> Beds;
    void Populate();
};
