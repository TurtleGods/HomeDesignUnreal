#pragma once
#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "HomeformDocument.h"
#include "HomeDesignItem.generated.h"

class UStaticMeshComponent;
class ULightComponent;
class URectLightComponent;
class UStaticMesh;
class USceneComponent;

struct FHomeformPart
{
    // Structure: Tint and Roughness, or the maps of Surface repeated every Repeat centimetres.
    bool bSurface = false;
    float Roughness = .8f, SurfaceRotation = 0;
    const FHomeformSurface* Surface = nullptr;
    FVector2D Repeat = FVector2D(100, 100);
    FString MeshPath;
    FString MaterialPath;
    FTransform LocalTransform;
    bool bCeiling = false;
    // Clear glass: seen and walked into, but it neither shades nor bounces light.
    bool bGlass = false;
    bool bSheer = false;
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
    virtual void Tick(float DeltaSeconds) override;
    TSharedPtr<FJsonObject> Data;
    bool bMissingModel = false;
    // A placement preview: see-through, no collision, no light source.
    bool bPreview = false;
    // Shape, when given, is the model's open variant: its mesh is shown at the scale and place of Model.
    void BuildModel(const TSharedPtr<FJsonObject>& Item, const FHomeformCatalogEntry* Model, UStaticMesh* RuntimeMesh = nullptr, const FHomeformCatalogEntry* Shape = nullptr);
    // One control per group. All four legs of a built-in table share one key.
    TMap<FString, FString> FinishLabels;
    TMap<FString, FString> OriginalFinishes;
    void ApplyFurnitureFinishes(const class AHomeformWorld& Scene);
    void SetGlow(float Glow);
    void SetShown(bool bShown);
    FString Type() const;
    static FLinearColor ColorOf(const TSharedPtr<FJsonObject>& Item);
    void BuildParts(const TSharedPtr<FJsonObject>& Item, const TArray<FHomeformPart>& Parts, const FVector& SourceSize);
    void ApplyTransform();
    int32 PhotoEmitterCount() const;
    void SetPhotoEmitters(bool bEnabled);
    static bool IsB03Uplight(const TSharedPtr<FJsonObject>& Item);
    static double UplightDensity(const TSharedPtr<FJsonObject>& Item);
    void ApplyLightState(bool bMasterEnabled, float OutputScale = 1.f, double BounceCeilingCm = 0);
    bool HasCurtainGlow() const { return CurtainBack != nullptr; }
    float WashFraction() const;
    void ApplyCurtainLights(bool bEnabled, bool bHasChannel);
    void SetCeilingsVisible(bool bVisible);
    void SetSelected(bool bSelected);
    bool CanSit() const;
    bool HasLight() const { return !Sources.IsEmpty(); }
    // Where the light really comes from, which is rarely the middle of the fitting.
    bool LightPosition(FVector& Out) const;
    float SeatHeight() const;
    FVector SeatPosition() const;
    FVector Facing() const;
    FString Id() const { return FHomeformDocument::String(Data, TEXT("Id")); }
    static FVector SizeOf(const TSharedPtr<FJsonObject>& Item);
    static FVector PositionOf(const TSharedPtr<FJsonObject>& Item);
private:
    UPROPERTY() TObjectPtr<UStaticMesh> FallbackMesh;
    UPROPERTY() TObjectPtr<class UMaterialInterface> CurtainMaterial;
    UPROPERTY() TArray<TObjectPtr<UStaticMeshComponent>> Geometry;
    UPROPERTY() TArray<TObjectPtr<ULightComponent>> Sources;
    UPROPERTY() TObjectPtr<URectLightComponent> CeilingBounce;
    UPROPERTY() TObjectPtr<URectLightComponent> CurtainBack;
    UPROPERTY() TObjectPtr<URectLightComponent> CurtainTop;
    void BuildCurtainLights();
    UPROPERTY() TArray<TObjectPtr<USceneComponent>> SwimRoots;
    TSharedPtr<FJsonObject> Properties;
    float SwimTime = 0;
    float Lumens = 500;
    // Height the light position is measured against; a pendant measures against its shade, not its cord.
    double SourceHeight = 0;
    void ClearGeometry();
    void AddPart(const FHomeformPart& Part, const FVector& Scale);
    void CreateFixture(bool bIndividual = false);
    void BuildAquarium(const FVector& Size);
};
