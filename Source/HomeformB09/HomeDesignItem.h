#pragma once
#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "HomeformDocument.h"
#include "HomeDesignItem.generated.h"

class UStaticMeshComponent;
class ULightComponent;
class UStaticMesh;

struct FHomeformPart
{
    FString MeshPath;
    FString MaterialPath;
    FTransform LocalTransform;
    bool bCeiling = false;
    // Set for geometry that has no prepared asset: a mesh built at run time, or a plain tinted shape.
    UStaticMesh* Mesh = nullptr;
    bool bTint = false;
    FLinearColor Tint = FLinearColor::White;
};

UCLASS()
class HOMEFORMB09_API AHomeDesignItem : public AActor
{
    GENERATED_BODY()
public:
    AHomeDesignItem();
    TSharedPtr<FJsonObject> Data;
    bool bMissingModel = false;
    // A placement preview: see-through, no collision, no light source.
    bool bPreview = false;
    void BuildModel(const TSharedPtr<FJsonObject>& Item, const FHomeformCatalogEntry* Model, UStaticMesh* RuntimeMesh = nullptr);
    void SetGlow(float Glow);
    void SetShown(bool bShown);
    FString Type() const;
    static FLinearColor ColorOf(const TSharedPtr<FJsonObject>& Item);
    void BuildParts(const TSharedPtr<FJsonObject>& Item, const TArray<FHomeformPart>& Parts, const FVector& SourceSize);
    void ApplyTransform();
    void ApplyLightState(bool bMasterEnabled);
    void SetCeilingsVisible(bool bVisible);
    void SetSelected(bool bSelected);
    bool CanSit() const;
    bool HasLight() const { return !Sources.IsEmpty(); }
    float SeatHeight() const;
    FVector SeatPosition() const;
    FVector Facing() const;
    FString Id() const { return FHomeformDocument::String(Data, TEXT("Id")); }
    static FVector SizeOf(const TSharedPtr<FJsonObject>& Item);
    static FVector PositionOf(const TSharedPtr<FJsonObject>& Item);
private:
    UPROPERTY() TObjectPtr<UStaticMesh> FallbackMesh;
    UPROPERTY() TArray<TObjectPtr<UStaticMeshComponent>> Geometry;
    UPROPERTY() TArray<TObjectPtr<ULightComponent>> Sources;
    TSharedPtr<FJsonObject> Properties;
    float Lumens = 500;
    void ClearGeometry();
    void AddPart(const FHomeformPart& Part, const FVector& Scale);
    void CreateFixture();
};
