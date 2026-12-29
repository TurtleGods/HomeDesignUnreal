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
struct FHomeformPart;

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
    // Where a design without a file of its own is offered to be saved: the user's folder, under its own name.
    FString SuggestedSave() const;
    // Set before Initialize to keep installed packs somewhere other than Saved/model-packs.
    FString PackRootOverride;
    // Diagnostic: load every model from its pack file even when a prepared asset exists.
    bool bPreferPackFiles = false;

    bool Initialize(bool bPreferUserSave, FString& Error);
    bool LoadProject(const FString& Filename);
    // Kind is empty (a plain rectangular room), b9 or b03f07.
    bool NewProject(const FString& Kind);
    // A plain room with the built-in pieces a design assistant described; unsaved until the user keeps it.
    bool NewRoom(const FString& Spec);
    bool Save();
    bool SaveAs(const FString& Filename);
    FString ProjectName() const { return FHomeformDocument::String(Document.Root, TEXT("Name"), TEXT("我的家")); }
    // A plain room draws its own floor, back and left walls and ceiling from the Room record.
    bool HasShell() const;
    // Finishes that can be laid on floors and walls, by key "pack@version/material".
    void Dress(FHomeformPart& Part, const TSharedPtr<FJsonObject>& Style) const;
    TArray<FHomeformSurface> Surfaces;
    TMap<FString, FString> MaterialVersions;
    const FHomeformSurface* FindSurface(const FString& Key) const { return Surfaces.FindByPredicate([&Key](const FHomeformSurface& S) { return S.Key == Key; }); }
    static bool HasSurface(const TSharedPtr<FJsonObject>& Item);
    static const TCHAR* ShellId() { return TEXT("__room"); }
    void Sync();
    void SyncItem(const FString& Id);
    bool SetPhotoEmitters(bool bEnabled);
    void ApplyLights();
    void SetUplightBounce(bool bEnabled) { if (bUplightBounce != bEnabled) { bUplightBounce = bEnabled; ApplyLights(); } }
    void SetCeilingsVisible(bool bVisible);

    // Model packs.
    struct FPanorama { FString Id, Name, File, Version; float SunAzimuth, SunElevation; };
    TArray<FPanorama> Panoramas;
    friend class FHomeformLandscapeTest;
    void ApplyPanorama(bool bRetry = false);
    class UTexture2D* PanoramaPreview() const;
    void RefreshPacks();
    TArray<FHomeformPack> BundledPacks() const;
    const FHomeformCatalogEntry* FindModel(const FString& Id) const;
    const FHomeformCatalogEntry* ResolveModel(const TSharedPtr<FJsonObject>& Item) const;
    // A model that can be opened has a second shape in its pack, listed as a model whose variant_of names it.
    // One that opens to either side has a shape for each, told apart by open_direction ("left" or "right").
    static bool IsVariant(const FHomeformCatalogEntry& Entry);
    TArray<const FHomeformCatalogEntry*> OpenShapes(const FHomeformCatalogEntry* Model) const;
    // The shape for a direction, or the first when the model has none for it.
    const FHomeformCatalogEntry* OpenShape(const FHomeformCatalogEntry* Model, const FString& Direction = FString()) const;
    // The shape an item wears when open: that of its own OpenDirection.
    const FHomeformCatalogEntry* OpenShape(const TSharedPtr<FJsonObject>& Item) const;
    // A piece's furniture properties: its own once edited, otherwise its catalogue model's.
    TSharedPtr<FJsonObject> PropertiesOf(const TSharedPtr<FJsonObject>& Item) const;
    bool CanSitOn(const TSharedPtr<FJsonObject>& Item) const;
    // The seat a person is sitting on, and where the seated figure goes in the person's own frame.
    TSharedPtr<FJsonObject> SeatOf(const TSharedPtr<FJsonObject>& Person) const;
    bool SeatedPose(const TSharedPtr<FJsonObject>& Person, FTransform& Out) const;
    int32 CountUsing(const FString& PackId) const;
    UStaticMesh* RuntimeMesh(const FHomeformCatalogEntry& Entry);

    // New items, not yet in the document.
    TSharedPtr<FJsonObject> NewModelItem(const FHomeformCatalogEntry& Entry) const;
    TSharedPtr<FJsonObject> NewBuiltinItem(const FString& Kind, const FString& Name) const;
    FString AddItem(const TSharedPtr<FJsonObject>& Item);
    FString Place(const FHomeformCatalogEntry& Entry, const FVector& Location);
    void BuildVisual(AHomeDesignItem* Actor, const TSharedPtr<FJsonObject>& Item, bool bExtrasOnly = false, const TArray<FHomeformBox>* Joined = nullptr);

    // The light working surface around the plan, shown in the design views only.
    void SetWorkspace(bool bVisible, float Glow, bool bFromAbove, bool bPlan, bool bDay);
    // The person whose eyes the camera is using is not drawn.
    void SetWalker(const FString& PersonId);
    bool FloorBounds(FBox2D& Out) const;
    double RoomHeight() const;

    AHomeDesignItem* FindActor(const FString& Id) const;
    FString IdOf(const AActor* Actor) const;
    bool Corners(const FString& Id, TArray<FVector>& Out) const;
    bool LightsOnly() const { return FHomeformDocument::Boolean(Document.Root, TEXT("LightsOnly"), false); }
    bool MasterLights() const { return FHomeformDocument::Boolean(Document.Root, TEXT("RoomLightsEnabled"), true); }
    // Older saves kept individual switches on behind a disabled master.
    bool LightSwitchOn(const TSharedPtr<FJsonObject>& Item) const
    {
        return (MasterLights() || FHomeformDocument::Boolean(Item, TEXT("ManualLightOn")))
            && FHomeformDocument::Boolean(Item, TEXT("LightEnabled"), true);
    }
    int32 BakedTotal() const { return Baked.Num(); }
    int32 BakedBound() const;
    int32 BakedActive() const;
    int32 RuntimeStructures() const;
    int32 RuntimeActors() const { return Actors.Num(); }

    static bool IsBoxy(const TSharedPtr<FJsonObject>& Item);
    static void BoxesOf(const TSharedPtr<FJsonObject>& Item, double RoomHeight, TArray<FHomeformBox>& Out);
    // Parts that are never pre-built: a window's fixed-glass bar and a sliding door's two panels.
    static void ExtrasOf(const TSharedPtr<FJsonObject>& Item, TArray<FHomeformBox>& Out);
    // True while the pre-built blocks stand in for this piece's walls.
    bool UsesBaked(const FString& Id) const { return BakedOnly.Contains(Id); }

private:
    virtual void EndPlay(const EEndPlayReason::Type Reason) override;
    void SetPhotoSky(bool bShow);
    bool bRestoreAtmosphere = false;
    struct FBaked
    {
        FString SourceId, Material, MeshName, Color;
        FVector Position = FVector::ZeroVector, Size = FVector::ZeroVector;
        double Yaw = 0;
        TWeakObjectPtr<AActor> Actor;
        bool bActive = true;
    };
    TArray<FBaked> Baked;
    UPROPERTY() TMap<FString, TObjectPtr<AHomeDesignItem>> Actors;
    UPROPERTY() TMap<FString, TObjectPtr<UStaticMesh>> RuntimeMeshes;
    UPROPERTY() TObjectPtr<AActor> Workspace;
    UPROPERTY() TObjectPtr<class UStaticMeshComponent> PanoramaSphere;
    UPROPERTY() TObjectPtr<UMaterialInstanceDynamic> PanoramaMaterial;
    UPROPERTY() TObjectPtr<UStaticMeshComponent> WorkspaceGround;
    UPROPERTY() TObjectPtr<UStaticMeshComponent> Backdrop;
    UPROPERTY() TArray<TObjectPtr<UStaticMeshComponent>> GridLines;
    TWeakObjectPtr<class ADirectionalLight> DayLight;
    FRotator DefaultSunRotation = FRotator::ZeroRotator;
    FString ActivePanorama;
    bool bOrbit = false, bDaytime = true;
    float PanoramaGlow = 1;
    bool bUplightBounce = false;
    bool bWorkspaceVisible=false, bDrawing=true;
    UPROPERTY() TArray<TObjectPtr<UMaterialInstanceDynamic>> WorkspaceMaterials;
    TMap<FString, FString> Signatures;
    FString WalkerId;
    bool bCeilings = true;

    void LoadBaked(const FString& Filename);
    void SetBakedActive(FBaked& Entry, bool bActive);
    void SetBakedActive(const FString& Id, bool bActive);
    bool MatchesBaked(const TSharedPtr<FJsonObject>& Item, const TArray<FHomeformBox>& Boxes) const;
    struct FWallState
    {
        FString Kind;
        FVector Pos, Size, Opening;
        double Angle = 0;
        FTransform Frame;
        FBox Local, Bounds;
        TArray<FHomeformBox> Parts;
        uint64 Revision = 0;
    };
    TMap<FString, FWallState> Walls;
    uint64 JointRevision = 0;
    static bool CutWall(TArray<FHomeformBox>& Parts, const FBox& Cutter);
    void SyncWallJoints();
    void SyncObject(const TSharedPtr<FJsonObject>& Item, bool bInteractive = false);
    void SyncShell();
    void SyncSeated();
    TSet<FString> MountedPaks;
    TMap<FString, TPair<FString, FVector2D>> SeatStamp;
    TSet<FString> BakedOnly;
    void LoadSurfaces(const FString& Filename, const FString& PackKey = FString());
    void Opened();
    void Forget(const FString& Id);
    void BuildWorkspace();
    mutable TArray<FHomeformPack> Bundled;
    mutable bool bBundledRead = false;
    TSharedPtr<FJsonObject> Room() const;
};
