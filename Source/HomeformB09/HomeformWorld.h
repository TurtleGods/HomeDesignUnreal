#pragma once
#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "HomeformDocument.h"
#include "HomeformPacks.h"
#include "HomeformWorld.generated.h"

class AHomeDesignItem;
class UStaticMesh;
class UMaterialInstanceDynamic;

// One oriented box of a structure, relative to its item's origin (centimetres).
struct FHomeformBox
{
    FVector Local = FVector::ZeroVector;
    FVector Size = FVector(100);
    FString Material;
};

// Keeps the level in step with the project document. Structure that still
// matches the pre-built B09 geometry keeps its distance-field meshes; anything
// else is rebuilt as movable runtime geometry.
UCLASS()
class HOMEFORMB09_API AHomeformWorld : public AActor
{
    GENERATED_BODY()
public:
    FHomeformDocument Document;
    // Prepared assets shipped with the game. Installed lists what the user can place.
    FHomeformCatalog Catalog;
    FHomeformPackStore Packs;
    TArray<FHomeformCatalogEntry> Installed;
    int32 CatalogRevision = 0;
    FString SourcePath, SavePath;
    // Set before Initialize to keep installed packs somewhere other than Saved/model-packs.
    FString PackRootOverride;
    // Diagnostic: load every model from its pack file even when a prepared asset exists.
    bool bPreferPackFiles = false;

    bool Initialize(bool bPreferUserSave, FString& Error);
    bool LoadProject(const FString& Filename);
    bool Save();
    void Sync();
    void SyncItem(const FString& Id);
    void ApplyLights();
    void SetCeilingsVisible(bool bVisible);

    // Model packs.
    void RefreshPacks();
    TArray<FHomeformPack> BundledPacks() const;
    const FHomeformCatalogEntry* FindModel(const FString& Id) const;
    const FHomeformCatalogEntry* ResolveModel(const TSharedPtr<FJsonObject>& Item) const;
    int32 CountUsing(const FString& PackId) const;
    UStaticMesh* RuntimeMesh(const FHomeformCatalogEntry& Entry);

    // New items, not yet in the document.
    TSharedPtr<FJsonObject> NewModelItem(const FHomeformCatalogEntry& Entry) const;
    TSharedPtr<FJsonObject> NewBuiltinItem(const FString& Kind, const FString& Name) const;
    FString AddItem(const TSharedPtr<FJsonObject>& Item);
    FString Place(const FHomeformCatalogEntry& Entry, const FVector& Location);
    void BuildVisual(AHomeDesignItem* Actor, const TSharedPtr<FJsonObject>& Item);

    // The light working surface around the plan, shown in the design views only.
    void SetWorkspace(bool bVisible, float Glow);
    // The person whose eyes the camera is using is not drawn.
    void SetWalker(const FString& PersonId);
    bool FloorBounds(FBox2D& Out) const;
    double RoomHeight() const;

    AHomeDesignItem* FindActor(const FString& Id) const;
    FString IdOf(const AActor* Actor) const;
    bool Corners(const FString& Id, TArray<FVector>& Out) const;
    bool MasterLights() const { return FHomeformDocument::Boolean(Document.Root, TEXT("RoomLightsEnabled"), true); }
    int32 BakedTotal() const { return Baked.Num(); }
    int32 BakedBound() const;
    int32 BakedActive() const;
    int32 RuntimeStructures() const;
    int32 RuntimeActors() const { return Actors.Num(); }

    static bool IsBoxy(const TSharedPtr<FJsonObject>& Item);
    static void BoxesOf(const TSharedPtr<FJsonObject>& Item, double RoomHeight, TArray<FHomeformBox>& Out);

private:
    struct FBaked
    {
        FString SourceId, Material, MeshName;
        FVector Position = FVector::ZeroVector, Size = FVector::ZeroVector;
        double Yaw = 0;
        TWeakObjectPtr<AActor> Actor;
        bool bActive = true;
    };
    TArray<FBaked> Baked;
    UPROPERTY() TMap<FString, TObjectPtr<AHomeDesignItem>> Actors;
    UPROPERTY() TMap<FString, TObjectPtr<UStaticMesh>> RuntimeMeshes;
    UPROPERTY() TObjectPtr<AActor> Workspace;
    UPROPERTY() TArray<TObjectPtr<UMaterialInstanceDynamic>> WorkspaceMaterials;
    TMap<FString, FString> Signatures;
    FString WalkerId;
    bool bCeilings = true;

    void LoadBaked(const FString& Filename);
    void SetBakedActive(FBaked& Entry, bool bActive);
    void SetBakedActive(const FString& Id, bool bActive);
    bool MatchesBaked(const TSharedPtr<FJsonObject>& Item, const TArray<FHomeformBox>& Boxes) const;
    void SyncObject(const TSharedPtr<FJsonObject>& Item);
    void Forget(const FString& Id);
    void BuildWorkspace();
    mutable TArray<FHomeformPack> Bundled;
    mutable bool bBundledRead = false;
    TSharedPtr<FJsonObject> Room() const;
};
