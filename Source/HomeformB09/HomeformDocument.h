#pragma once

#include "CoreMinimal.h"
#include "Dom/JsonObject.h"

// Keep the original JSON objects, including unknown fields and asset references.
// Rendering, input and UI must mutate through this document to enforce locks.
class FHomeformDocument
{
public:
    TSharedPtr<FJsonObject> Root;
    FString Status;
    FString SelectedId;
    TArray<FString> ExtraSelection; // transient, never serialized
    void RefreshHanging();
    bool HasHangers(const FString& RailId, bool bLockedOnly = false) const;
    bool RotateGroup(const TArray<FString>& Ids, double Radians);
    bool DuplicateGroup(const TArray<FString>& Ids);
    bool RemoveGroup(const TArray<FString>& Ids, bool bRemoveChildren);
    bool HasUnselectedHangers(const TArray<FString>& Ids) const;
    bool Load(const FString& Filename);
    bool LoadJson(const FString& Json);
    bool Save(const FString& Filename);
    FString Serialize() const;
    const TArray<TSharedPtr<FJsonValue>>& Items() const;
    TSharedPtr<FJsonObject> Find(const FString& Id) const;
    static bool IsStructure(const TSharedPtr<FJsonObject>& Item);
    bool IsLocked(const TSharedPtr<FJsonObject>& Item) const;
    bool StructuresLocked() const;
    bool SetStructuresLocked(bool bLocked);
    bool SetItemLocked(const FString& Id, bool bLocked);
    bool SetNumber(const FString& Id, const FString& Field, double Value);
    bool SetString(const FString& Id, const FString& Field, const FString& Value);
    bool SetBoolean(const FString& Id, const FString& Field, bool Value);
    // Opens an item towards a direction, or closes it, as one undo step. Allowed on a locked item.
    bool SetOpen(const FString& Id, bool bOpen, const FString& Direction = FString());
    bool SetRootBoolean(const FString& Field, bool Value);
    // One undo step around any change to an item (locks apply) or, with an empty Id, to the project itself.
    bool Edit(const FString& Id, TFunctionRef<void(const TSharedPtr<FJsonObject>&)> Change);
    // The object stored under Name in Parent; made when missing if bCreate.
    static TSharedPtr<FJsonObject> Child(const TSharedPtr<FJsonObject>& Parent, const FString& Name, bool bCreate = false);
    bool SetRootString(const FString& Field, const FString& Value);
    TSharedPtr<FJsonObject> Room() const;
    bool SetRoomNumber(const FString& Field, double Value);
    bool SetRoomString(const FString& Field, const FString& Value);
    // A beam keeps its top flush with the room ceiling.
    void AnchorBeam(const TSharedPtr<FJsonObject>& Item) const;
    bool SetRoomHeight(double Metres);
    bool SetPosition(const FString& Id, const FVector& WorldPosition);
    FString Add(const TSharedPtr<FJsonObject>& Item);
    bool Remove(const FString& Id);
    FString Duplicate(const FString& Id);
    void BeginChange();
    bool CommitChange();
    // Every edit between the two is one undo step, as when an arrow is held down.
    void BeginHold();
    bool EndHold();
    bool Undo();
    bool Redo();
    bool IsDirty() const;
    bool CanUndo() const { return !UndoStates.IsEmpty(); }
    bool CanRedo() const { return !RedoStates.IsEmpty(); }
    static double Number(const TSharedPtr<FJsonObject>& Object, const FString& Field, double Default = 0);
    static FString String(const TSharedPtr<FJsonObject>& Object, const FString& Field, const FString& Default = TEXT(""));
    static bool Boolean(const TSharedPtr<FJsonObject>& Object, const FString& Field, bool Default = false);
    static TSharedPtr<FJsonObject> Clone(const TSharedPtr<FJsonObject>& Object);
    static FString ToString(const TSharedPtr<FJsonObject>& Object);
private:
    TArray<FString> UndoStates;
    TArray<FString> RedoStates;
    FString PendingChange;
    FString HeldState;
    bool bHeld = false;
    FString SavedState;
    bool Validate(const TSharedPtr<FJsonObject>& Object);
    bool Restore(const FString& Json);
    bool CollectEditable(const TArray<FString>& Ids, TArray<TSharedPtr<FJsonObject>>& Out);
    bool Editable(const FString& Id, TSharedPtr<FJsonObject>& Out);
};

// A textured finish from a material pack, laid out in real distances.
struct FHomeformSurface
{
    FString Key, Name, Color, Normal, Roughness;
    FString PackName, Category, Tone, Keywords;
    float DefaultSize = 1, DefaultHeight = 1, NormalDepth = .3f, RoughnessScale = 1;
    bool bMirror = false;
    FLinearColor Region = FLinearColor(0, 0, 1, 1);
};

struct FHomeformCatalogEntry
{
    // MeshPath is a prepared asset; GlbPath is the installed pack file used when there is none.
    FString Id, Name, MeshPath, GlbPath, Filename, Pack, Version, SHA1;
    mutable TOptional<TArray<FString>> OriginalMaterials;
    FVector Size = FVector(100);
    // Size the mesh was built at when it differs from the catalogue size.
    FVector MeshSize = FVector::ZeroVector;
    FVector NativeSize() const { return MeshSize.IsZero() ? Size : MeshSize; }
    TSharedPtr<FJsonObject> Properties;
};

class FHomeformCatalog
{
public:
    TArray<FHomeformCatalogEntry> Entries;
    // bAppend adds to (and replaces within) what is already listed.
    bool Load(const FString& Filename, FString& Error, bool bAppend = false);
    const FHomeformCatalogEntry* Find(const FString& Id) const;
    const FHomeformCatalogEntry* Resolve(const TSharedPtr<FJsonObject>& Item, const FString& AssetDirectory) const;
};
