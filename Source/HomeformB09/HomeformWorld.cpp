#include "HomeformWorld.h"
#include "HomeDesignItem.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "HAL/FileManager.h"
#include "HAL/IConsoleManager.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Misc/CommandLine.h"
#include "Misc/FileHelper.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"

namespace
{
FRotator ItemRotation(const TSharedPtr<FJsonObject>& Item)
{ return FRotator(0, -FMath::RadiansToDegrees(FHomeformDocument::Number(Item, TEXT("Rotation"))), 0); }

void ShowPrimitive(UPrimitiveComponent* Component, bool bVisible)
{
    // Hidden ceilings must keep bouncing the cove light in the cut-away view.
    Component->bAffectIndirectLightingWhileHidden = true;
    Component->bCastHiddenShadow = true;
    Component->SetHiddenInGame(!bVisible);
    Component->SetCollisionEnabled(bVisible ? ECollisionEnabled::QueryAndPhysics : ECollisionEnabled::NoCollision);
    Component->MarkRenderStateDirty();
}
}

bool AHomeformWorld::IsBoxy(const TSharedPtr<FJsonObject>& Item)
{ return FHomeformDocument::IsStructure(Item) || FHomeformDocument::String(Item, TEXT("Kind")) == TEXT("cabinet"); }

// Mirrors Scripts/build_scene.py so unchanged items line up with the saved meshes.
void AHomeformWorld::BoxesOf(const TSharedPtr<FJsonObject>& Item, double RoomHeight, TArray<FHomeformBox>& Out)
{
    using D = FHomeformDocument;
    const FString Kind = D::String(Item, TEXT("Kind"));
    const double W = D::Number(Item, TEXT("Width"), 1) * 100, Depth = D::Number(Item, TEXT("Depth"), 1) * 100, H = D::Number(Item, TEXT("Height"), 1) * 100;
    const double Base = D::Number(Item, TEXT("Y")) * 100;
    auto Add = [&Out](double Offset, double Bottom, double Width, double Height, double Thickness, const TCHAR* Material)
    {
        if (FMath::Min3(Width, Thickness, Height) <= .1) return;
        FHomeformBox Box;
        Box.Local = FVector(Offset, 0, Bottom + Height / 2);
        Box.Size = FVector(Width, Thickness, Height);
        Box.Material = Material;
        Out.Add(Box);
    };
    if (Kind == TEXT("floorzone"))
    {
        const bool bOutdoor = D::Boolean(Item, TEXT("IsOutdoor"));
        FHomeformBox Floor;
        Floor.Local = FVector(0, 0, -6); Floor.Size = FVector(W, Depth, 12); Floor.Material = bOutdoor ? TEXT("Outdoor") : TEXT("Floor");
        Out.Add(Floor);
        if (!bOutdoor)
        {
            FHomeformBox Ceiling;
            Ceiling.Local = FVector(0, 0, RoomHeight * 100 + 10 - Base); Ceiling.Size = FVector(W + 4, Depth + 4, 20); Ceiling.Material = TEXT("Ceiling");
            Out.Add(Ceiling);
        }
    }
    else if (Kind == TEXT("wall") || Kind == TEXT("column")) Add(0, 0, W, H, Depth, TEXT("Wall"));
    else if (Kind == TEXT("cabinet")) Add(0, 0, W, H, Depth, TEXT("Cabinet"));
    else if (Kind == TEXT("ceilingpanel")) Add(0, 0, W, H, Depth, TEXT("Ceiling"));
    else if (Kind == TEXT("doorway") || Kind == TEXT("windowwall") || Kind == TEXT("slidingdoor"))
    {
        const double Opening = FMath::Min(W, D::Number(Item, TEXT("OpeningWidth"), .9) * 100);
        const double Sill = Kind == TEXT("windowwall") ? D::Number(Item, TEXT("SillHeight")) * 100 : 0;
        const double Top = FMath::Min(H, Sill + D::Number(Item, TEXT("OpeningHeight"), 2.3) * 100);
        const double Side = (W - Opening) / 2;
        Add(-(W + Opening) / 4, 0, Side, H, Depth, TEXT("Wall"));
        Add((W + Opening) / 4, 0, Side, H, Depth, TEXT("Wall"));
        Add(0, 0, Opening, Sill, Depth, TEXT("Wall"));
        Add(0, Top, Opening, H - Top, Depth, TEXT("Wall"));
        if (Kind != TEXT("doorway"))
        {
            const double Frame = 2.5;
            Add(0, Sill, Opening, Frame, 4.5, TEXT("Frame"));
            Add(0, Top - Frame, Opening, Frame, 4.5, TEXT("Frame"));
            for (const double Sign : { -1.0, 1.0 }) Add(Sign * (Opening - Frame) / 2, Sill, Frame, Top - Sill, 4.5, TEXT("Frame"));
        }
    }
}

TSharedPtr<FJsonObject> AHomeformWorld::Room() const
{
    const TSharedPtr<FJsonObject>* Found;
    return Document.Root && Document.Root->TryGetObjectField(TEXT("Room"), Found) ? *Found : nullptr;
}
double AHomeformWorld::RoomHeight() const { return FHomeformDocument::Number(Room(), TEXT("Height"), 3.3); }

void AHomeformWorld::LoadBaked(const FString& Filename)
{
    Baked.Reset();
    FString Json;
    TSharedPtr<FJsonObject> Object;
    const TArray<TSharedPtr<FJsonValue>>* Boxes = nullptr;
    if (!FFileHelper::LoadFileToString(Json, *Filename) || !FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Json), Object)
        || !Object || !Object->TryGetArrayField(TEXT("boxes"), Boxes)) return;
    auto Vector = [](const TSharedPtr<FJsonObject>& Box, const TCHAR* Field)
    {
        const TArray<TSharedPtr<FJsonValue>>* Values;
        return Box->TryGetArrayField(Field, Values) && Values->Num() == 3
            ? FVector((*Values)[0]->AsNumber(), (*Values)[1]->AsNumber(), (*Values)[2]->AsNumber()) : FVector::ZeroVector;
    };
    for (const auto& Value : *Boxes)
    {
        if (!Value || Value->Type != EJson::Object) continue;
        const auto Box = Value->AsObject();
        FBaked Entry;
        Entry.SourceId = FHomeformDocument::String(Box, TEXT("source_id"));
        Entry.Material = FHomeformDocument::String(Box, TEXT("material"));
        Entry.MeshName = FPaths::GetBaseFilename(FHomeformDocument::String(Box, TEXT("mesh")));
        Entry.Position = Vector(Box, TEXT("position")); Entry.Size = Vector(Box, TEXT("size"));
        Entry.Yaw = FHomeformDocument::Number(Box, TEXT("yaw"));
        Baked.Add(Entry);
    }
    TArray<AStaticMeshActor*> Candidates;
    // Matched by mesh and position: maps generated before the architecture tag existed carry no tag.
    for (TActorIterator<AStaticMeshActor> It(GetWorld()); It; ++It) Candidates.Add(*It);
    for (FBaked& Entry : Baked)
        for (AStaticMeshActor* Actor : Candidates)
        {
            const UStaticMesh* Mesh = Actor->GetStaticMeshComponent() ? Actor->GetStaticMeshComponent()->GetStaticMesh().Get() : nullptr;
            if (Mesh && Mesh->GetName() == Entry.MeshName && Actor->GetActorLocation().Equals(Entry.Position, .5)) { Entry.Actor = Actor; break; }
        }
}

bool AHomeformWorld::Initialize(bool bPreferUserSave, FString& Error)
{
    const FString DataDirectory = FPaths::ProjectContentDir() / TEXT("Homeform/Data");
    if (!Catalog.Load(DataDirectory / TEXT("catalog.json"), Error)) return false;
    LoadBaked(DataDirectory / TEXT("architecture.json"));
    // Installed packs live with the user's data. -HomeformPackRoot= points automated runs at a scratch folder.
    FString PackRoot = PackRootOverride;
    if (PackRoot.IsEmpty() && !FParse::Value(FCommandLine::Get(), TEXT("HomeformPackRoot="), PackRoot)) PackRoot = FPaths::ProjectSavedDir() / TEXT("model-packs");
    Packs.Root = FPaths::ConvertRelativePathToFull(PackRoot);
    bPreferPackFiles = FParse::Param(FCommandLine::Get(), TEXT("HomeformRuntimeModels"));
    RefreshPacks();
    BuildWorkspace();
    FString Project;
    if (!FParse::Value(FCommandLine::Get(), TEXT("HomeformProject="), Project))
    {
        Project = DataDirectory / TEXT("B9.homeform.json");
        const FString UserSave = FPaths::ProjectSavedDir() / TEXT("Projects/B9.homeform.json");
        if (bPreferUserSave && FPaths::FileExists(UserSave)) Project = UserSave;
    }
    if (!LoadProject(Project)) { Error = Document.Status; return false; }
    return true;
}

bool AHomeformWorld::LoadProject(const FString& Filename)
{
    if (!Document.Load(Filename)) return false;
    SourcePath = FPaths::ConvertRelativePathToFull(Filename);
    // Never write back to the file that was opened unless it already is our own save.
    SavePath = FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / TEXT("Projects") / FPaths::GetCleanFilename(Filename));
    const FString AssetDirectory = FPaths::GetPath(SourcePath);
    for (const auto& Value : Document.Items())
    {
        const auto Item = Value->AsObject();
        if (FHomeformDocument::String(Item, TEXT("Kind")) != TEXT("model") || Item->HasField(TEXT("ModelId"))) continue;
        // The copy in Saved/Projects has no asset folder beside it, so remember what the file resolved to.
        if (const auto* Entry = Catalog.Resolve(Item, AssetDirectory)) Item->SetStringField(TEXT("ModelId"), Entry->Id);
    }
    TArray<FString> Ids;
    Actors.GetKeys(Ids);
    for (const FString& Id : Ids) Forget(Id);
    Sync();
    return true;
}

bool AHomeformWorld::Save() { return Document.Save(SavePath); }

void AHomeformWorld::SetBakedActive(FBaked& Entry, bool bActive)
{
    Entry.bActive = bActive;
    AActor* Actor = Entry.Actor.Get();
    if (!Actor) return;
    const bool bShown = bActive && (bCeilings || Entry.Material != TEXT("Ceiling"));
    if (bActive)
    {
        Actor->SetActorHiddenInGame(false);
        Actor->SetActorEnableCollision(true);
        if (auto* Component = Cast<AStaticMeshActor>(Actor)->GetStaticMeshComponent()) ShowPrimitive(Component, bShown);
    }
    else
    {
        // A replaced block leaves the scene entirely, including its lighting.
        if (auto* Component = Cast<AStaticMeshActor>(Actor)->GetStaticMeshComponent())
        { Component->bAffectIndirectLightingWhileHidden = false; Component->bCastHiddenShadow = false; Component->MarkRenderStateDirty(); }
        Actor->SetActorHiddenInGame(true);
        Actor->SetActorEnableCollision(false);
    }
}

void AHomeformWorld::SetBakedActive(const FString& Id, bool bActive)
{ for (FBaked& Entry : Baked) if (Entry.SourceId == Id && Entry.bActive != bActive) SetBakedActive(Entry, bActive); }

bool AHomeformWorld::MatchesBaked(const TSharedPtr<FJsonObject>& Item, const TArray<FHomeformBox>& Boxes) const
{
    const FString Id = FHomeformDocument::String(Item, TEXT("Id"));
    int32 Count = 0;
    for (const FBaked& Entry : Baked) if (Entry.SourceId == Id) ++Count;
    if (Count == 0 || Count != Boxes.Num()) return false;
    const FVector Origin = AHomeDesignItem::PositionOf(Item);
    const FRotator Rotation = ItemRotation(Item);
    for (const FHomeformBox& Box : Boxes)
    {
        const FVector Position = Origin + Rotation.RotateVector(Box.Local);
        if (!Baked.ContainsByPredicate([&](const FBaked& Entry)
            {
                return Entry.SourceId == Id && Entry.Actor.IsValid() && Entry.Material == Box.Material && Entry.Position.Equals(Position, .3)
                    && Entry.Size.Equals(Box.Size, .3) && FMath::Abs(FRotator::NormalizeAxis(Entry.Yaw - Rotation.Yaw)) < .1;
            })) return false;
    }
    return true;
}

void AHomeformWorld::Forget(const FString& Id)
{
    if (auto* Actor = Actors.FindRef(Id).Get()) Actor->Destroy();
    Actors.Remove(Id); Signatures.Remove(Id);
}

void AHomeformWorld::SyncObject(const TSharedPtr<FJsonObject>& Item)
{
    const FString Id = FHomeformDocument::String(Item, TEXT("Id"));
    if (IsBoxy(Item))
    {
        TArray<FHomeformBox> Boxes;
        BoxesOf(Item, RoomHeight(), Boxes);
        if (MatchesBaked(Item, Boxes)) { SetBakedActive(Id, true); Forget(Id); return; }
        SetBakedActive(Id, false);
    }
    // A model's look also depends on which packs are installed.
    const FString Signature = FHomeformDocument::ToString(Item) + FString::FromInt(CatalogRevision);
    AHomeDesignItem* Actor = Actors.FindRef(Id).Get();
    if (Actor && Signatures.FindRef(Id) == Signature) { Actor->Data = Item; return; }
    if (!Actor) { Actor = GetWorld()->SpawnActor<AHomeDesignItem>(); Actors.Add(Id, Actor); }
    Signatures.Add(Id, Signature);
    BuildVisual(Actor, Item);
    Actor->SetCeilingsVisible(bCeilings);
    Actor->SetShown(Id != WalkerId);
}

void AHomeformWorld::BuildVisual(AHomeDesignItem* Actor, const TSharedPtr<FJsonObject>& Item)
{
    const FString Kind = FHomeformDocument::String(Item, TEXT("Kind"));
    if (Kind == TEXT("model"))
    {
        const auto* Entry = ResolveModel(Item);
        Actor->BuildModel(Item, Entry, Entry && Entry->MeshPath.IsEmpty() ? RuntimeMesh(*Entry) : nullptr);
        return;
    }
    const FVector Size = AHomeDesignItem::SizeOf(Item);
    const FLinearColor Color = AHomeDesignItem::ColorOf(Item);
    TArray<FHomeformPart> Parts;
    auto Shape = [&Parts](const TCHAR* Mesh, const FVector& Centre, const FVector& Extent, const FLinearColor& Tint)
    {
        FHomeformPart Part;
        Part.MeshPath = Mesh; Part.bTint = true; Part.Tint = Tint;
        Part.LocalTransform = FTransform(FRotator::ZeroRotator, Centre, Extent / 100);
        Parts.Add(Part);
    };
    const TCHAR* Cube = TEXT("/Engine/BasicShapes/Cube.Cube");
    auto Block = [&](double X, double Y, double Bottom, double W, double D, double H, float Shade = 1.f)
    { Shape(Cube, FVector(X, Y, Bottom + H / 2), FVector(W, D, H), FLinearColor(Color.R * Shade, Color.G * Shade, Color.B * Shade)); };
    const double W = Size.X, D = Size.Y, H = Size.Z;
    if (IsBoxy(Item) || Kind == TEXT("light") || Kind == TEXT("lightstrip"))
    {
        TArray<FHomeformBox> Boxes;
        BoxesOf(Item, RoomHeight(), Boxes);
        if (Kind == TEXT("light") || Kind == TEXT("lightstrip"))
        {
            // A plain fixture body; the light source itself comes from the item's lighting fields.
            FHomeformBox Body;
            Body.Material = TEXT("LED");
            if (Kind == TEXT("light")) { Body.Size = FVector(W, D, 4); Body.Local = FVector(0, 0, H - 2); }
            else { Body.Size = FVector(W, D, FMath::Max(1.0, H)); Body.Local = FVector(0, 0, Body.Size.Z / 2); }
            Boxes.Add(Body);
        }
        for (const FHomeformBox& Box : Boxes)
        {
            FHomeformPart Part;
            Part.MeshPath = Cube;
            Part.MaterialPath = FString::Printf(TEXT("/Game/B09/Materials/M_%s.M_%s"), *Box.Material, *Box.Material);
            Part.LocalTransform = FTransform(FRotator::ZeroRotator, Box.Local, Box.Size / 100);
            Part.bCeiling = Box.Material == TEXT("Ceiling");
            Parts.Add(Part);
        }
    }
    else if (Kind == TEXT("person"))
    {
        // Head, shoulders and legs are enough to read scale and facing in the plan.
        const double Head = FMath::Min(W, H * .13);
        Shape(TEXT("/Engine/BasicShapes/Cylinder.Cylinder"), FVector(0, 0, H * .425), FVector(W, D, H * .85), Color);
        Shape(TEXT("/Engine/BasicShapes/Sphere.Sphere"), FVector(0, 0, H - Head / 2), FVector(Head), FLinearColor(.78f, .62f, .5f));
        Shape(Cube, FVector(0, D * .5, H * .93), FVector(Head * .25, Head * .5, Head * .2), FLinearColor(.78f, .62f, .5f));
    }
    else if (Kind == TEXT("sofa"))
    {
        Block(0, D * .08, 0, W, D * .84, H * .52);
        Block(0, -D * .42, 0, W, D * .16, H, .85f);
        for (const double Side : { -1.0, 1.0 }) Block(Side * W * .46, D * .08, 0, W * .08, D * .84, H * .74, .85f);
    }
    else if (Kind == TEXT("chair"))
    {
        Block(0, 0, H * .46, W, D, H * .07);
        Block(0, -D * .45, H * .53, W, D * .1, H * .47, .85f);
        for (const double X : { -1.0, 1.0 }) for (const double Y : { -1.0, 1.0 }) Block(X * W * .44, Y * D * .44, 0, W * .1, D * .1, H * .46, .7f);
    }
    else if (Kind == TEXT("bed"))
    {
        Block(0, D * .02, 0, W, D * .96, H * .62);
        Block(0, -D * .48, 0, W, D * .04, H, .8f);
        Shape(Cube, FVector(0, -D * .36, H * .68), FVector(W * .84, D * .16, H * .12), FLinearColor(.86f, .85f, .82f));
    }
    else if (Kind == TEXT("table"))
    {
        const double Top = FMath::Max(3.0, H * .1);
        Block(0, 0, H - Top, W, D, Top);
        for (const double X : { -1.0, 1.0 }) for (const double Y : { -1.0, 1.0 }) Block(X * (W / 2 - 5), Y * (D / 2 - 5), 0, 6, 6, H - Top, .75f);
    }
    else if (Kind == TEXT("sink") || Kind == TEXT("cooktop"))
    {
        Block(0, 0, 0, W, D, H - 3);
        Block(0, 0, H - 3, W, D, 3, .8f);
        const bool bSink = Kind == TEXT("sink");
        Shape(Cube, FVector(0, 0, H + .3), FVector(W * .62, D * .62, .6), bSink ? FLinearColor(.72f, .75f, .78f) : FLinearColor(.03f, .03f, .035f));
    }
    else Block(0, 0, 0, W, D, H);
    Actor->BuildParts(Item, Parts, Size);
}

void AHomeformWorld::SyncItem(const FString& Id)
{
    if (const auto Item = Document.Find(Id)) SyncObject(Item);
    if (auto* Actor = FindActor(Id)) Actor->ApplyLightState(MasterLights());
}

void AHomeformWorld::Sync()
{
    TSet<FString> Ids;
    for (const auto& Value : Document.Items())
    {
        const auto Item = Value->AsObject();
        Ids.Add(FHomeformDocument::String(Item, TEXT("Id")));
        SyncObject(Item);
    }
    TArray<FString> Existing;
    Actors.GetKeys(Existing);
    for (const FString& Id : Existing) if (!Ids.Contains(Id)) Forget(Id);
    for (FBaked& Entry : Baked) if (Entry.bActive && !Ids.Contains(Entry.SourceId)) SetBakedActive(Entry, false);
    ApplyLights();
}

void AHomeformWorld::ApplyLights()
{
    const bool bMaster = MasterLights();
    for (const auto& Pair : Actors) if (Pair.Value) Pair.Value->ApplyLightState(bMaster);
}

void AHomeformWorld::SetCeilingsVisible(bool bVisible)
{
    bCeilings = bVisible;
    for (FBaked& Entry : Baked) if (Entry.bActive && Entry.Material == TEXT("Ceiling")) SetBakedActive(Entry, true);
    for (const auto& Pair : Actors) if (Pair.Value) Pair.Value->SetCeilingsVisible(bVisible);
}

// ---- Model packs ----

void AHomeformWorld::RefreshPacks()
{
    Installed.Reset();
    for (const FHomeformPack& Pack : Packs.Latest())
        for (const FHomeformPackModel& Model : Pack.Models)
        {
            FHomeformCatalogEntry Entry;
            Entry.Id = Pack.Id + TEXT("/") + Model.Id;
            Entry.Name = Model.Name; Entry.Size = Model.Size; Entry.Properties = Model.Properties;
            Entry.Pack = Pack.Id; Entry.Version = Pack.Version;
            Entry.GlbPath = Pack.Directory / Model.File; Entry.Filename = FPaths::GetCleanFilename(Model.File);
            // A model that was prepared ahead of time keeps its distance fields and full materials.
            if (const auto* Prepared = bPreferPackFiles ? nullptr : Catalog.Find(Entry.Id)) { Entry.MeshPath = Prepared->MeshPath; Entry.MeshSize = Prepared->Size; Entry.SHA1 = Prepared->SHA1; }
            Installed.Add(Entry);
        }
    Installed.Sort([](const FHomeformCatalogEntry& A, const FHomeformCatalogEntry& B) { return A.Name < B.Name; });
    ++CatalogRevision;
}

TArray<FHomeformPack> AHomeformWorld::BundledPacks() const
{
    // Checking a pack reads every model in it, so the answer is kept.
    if (bBundledRead) return Bundled;
    TArray<FHomeformPack>& Result = Bundled;
    bBundledRead = true;
    const FString Folder = FPaths::ConvertRelativePathToFull(FPaths::ProjectDir() / TEXT("SourceAssets/model-packs"));
    TArray<FString> Names;
    IFileManager::Get().FindFiles(Names, *(Folder / TEXT("*")), false, true);
    Names.Sort();
    for (const FString& Name : Names)
    {
        FHomeformPack Pack; FString Error;
        if (Packs.Install(Folder / Name, Pack, Error, true)) { Pack.Directory = Folder / Name; Result.Add(Pack); }
    }
    return Result;
}

const FHomeformCatalogEntry* AHomeformWorld::FindModel(const FString& Id) const
{ return Installed.FindByPredicate([&Id](const FHomeformCatalogEntry& Entry) { return Entry.Id == Id; }); }

const FHomeformCatalogEntry* AHomeformWorld::ResolveModel(const TSharedPtr<FJsonObject>& Item) const
{
    if (const auto* Found = FindModel(FHomeformDocument::String(Item, TEXT("ModelId")))) return Found;
    // Furniture already in a project keeps its prepared model even when its pack is not installed.
    return Catalog.Resolve(Item, FPaths::GetPath(SourcePath));
}

int32 AHomeformWorld::CountUsing(const FString& PackId) const
{
    int32 Count = 0;
    for (const auto& Value : Document.Items())
        if (FHomeformDocument::String(Value->AsObject(), TEXT("ModelId")).StartsWith(PackId + TEXT("/"))) ++Count;
    return Count;
}

UStaticMesh* AHomeformWorld::RuntimeMesh(const FHomeformCatalogEntry& Entry)
{
    if (const auto* Found = RuntimeMeshes.Find(Entry.GlbPath)) return Found->Get();
    FString Error;
    auto* Parent = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Homeform/Materials/M_PackModel.M_PackModel"));
    UStaticMesh* Mesh = FHomeformGlb::Load(Entry.GlbPath, this, Parent, Entry.Size, Error);
    if (!Mesh) { UE_LOG(LogTemp, Warning, TEXT("HOMEFORM_PACK_MODEL_FAILED %s: %s"), *Entry.Id, *Error); }
    // A failure is remembered too, so a broken file is not parsed again on every edit.
    RuntimeMeshes.Add(Entry.GlbPath, Mesh);
    return Mesh;
}

// ---- New items ----

TSharedPtr<FJsonObject> AHomeformWorld::NewModelItem(const FHomeformCatalogEntry& Entry) const
{
    auto Item = MakeShared<FJsonObject>();
    Item->SetStringField(TEXT("Kind"), TEXT("model"));
    Item->SetStringField(TEXT("ModelId"), Entry.Id);
    Item->SetStringField(TEXT("Name"), Entry.Name);
    Item->SetStringField(TEXT("AssetPath"), Entry.GlbPath);
    Item->SetStringField(TEXT("Color"), TEXT("#9fac9f"));
    Item->SetNumberField(TEXT("X"), 0); Item->SetNumberField(TEXT("Z"), 0); Item->SetNumberField(TEXT("Y"), 0);
    Item->SetNumberField(TEXT("Rotation"), 0);
    Item->SetNumberField(TEXT("Width"), Entry.Size.X / 100); Item->SetNumberField(TEXT("Depth"), Entry.Size.Y / 100); Item->SetNumberField(TEXT("Height"), Entry.Size.Z / 100);
    Item->SetBoolField(TEXT("CastShadows"), true);
    Item->SetBoolField(TEXT("LightEnabled"), true);
    Item->SetObjectField(TEXT("Properties"), FHomeformDocument::Clone(Entry.Properties));
    const TSharedPtr<FJsonObject>* Light = nullptr;
    const bool bLight = Entry.Properties && Entry.Properties->TryGetObjectField(TEXT("light"), Light) && FHomeformDocument::Boolean(*Light, TEXT("enabled"), true);
    Item->SetBoolField(TEXT("EmitsLight"), bLight);
    if (bLight)
    {
        Item->SetNumberField(TEXT("Brightness"), FHomeformDocument::Number(*Light, TEXT("lumens"), 800) / 800);
        Item->SetNumberField(TEXT("LightRange"), FHomeformDocument::Number(*Light, TEXT("range_m"), 5));
        Item->SetNumberField(TEXT("ColorTemperatureKelvin"), FHomeformDocument::Number(*Light, TEXT("color_temperature_kelvin"), 3000));
    }
    return Item;
}

// Sizes and defaults follow the original application's built-in pieces.
TSharedPtr<FJsonObject> AHomeformWorld::NewBuiltinItem(const FString& Kind, const FString& Name) const
{
    const double Ceiling = RoomHeight();
    FVector Size(1, .35, 1.8);
    if (Kind == TEXT("floorzone")) Size = FVector(2.4, 2.4, .04);
    else if (Kind == TEXT("ceilingpanel")) Size = FVector(2.4, 2.4, .06);
    else if (Kind == TEXT("sofa")) Size = FVector(2, .9, .78);
    else if (Kind == TEXT("table")) Size = FVector(1.2, .7, .42);
    else if (Kind == TEXT("chair")) Size = FVector(.55, .55, .85);
    else if (Kind == TEXT("bed")) Size = FVector(1.6, 2, .65);
    else if (Kind == TEXT("cabinet")) Size = FVector(1.8, .6, .9);
    else if (Kind == TEXT("sink") || Kind == TEXT("cooktop")) Size = FVector(.9, .6, .9);
    else if (Kind == TEXT("fridge")) Size = FVector(.7, .7, 1.9);
    else if (Kind == TEXT("wall") || Kind == TEXT("doorway") || Kind == TEXT("windowwall")) Size = FVector(2.4, .12, Ceiling);
    else if (Kind == TEXT("light")) Size = FVector(.24, .24, Ceiling);
    else if (Kind == TEXT("lightstrip")) Size = FVector(2, .035, .03);
    else if (Kind == TEXT("person")) Size = FVector(.56, .32, 1.7);
    auto Item = MakeShared<FJsonObject>();
    Item->SetStringField(TEXT("Kind"), Kind);
    Item->SetStringField(TEXT("Name"), Name);
    Item->SetStringField(TEXT("AssetPath"), TEXT(""));
    Item->SetNumberField(TEXT("X"), 0); Item->SetNumberField(TEXT("Z"), 0);
    Item->SetNumberField(TEXT("Y"), Kind == TEXT("ceilingpanel") ? Ceiling : Kind == TEXT("lightstrip") ? FMath::Max(0.0, Ceiling - .05) : 0);
    Item->SetNumberField(TEXT("Rotation"), 0);
    Item->SetNumberField(TEXT("Width"), Size.X); Item->SetNumberField(TEXT("Depth"), Size.Y); Item->SetNumberField(TEXT("Height"), Size.Z);
    FString Color = Kind == TEXT("person") ? TEXT("#161c24") : TEXT("#9fac9f");
    if (Kind == TEXT("wall") || Kind == TEXT("doorway") || Kind == TEXT("windowwall")) Color = FHomeformDocument::String(Room(), TEXT("WallColor"), Color);
    else if (Kind == TEXT("floorzone")) Color = FHomeformDocument::String(Room(), TEXT("FloorColor"), Color);
    else if (Kind == TEXT("ceilingpanel")) Color = FHomeformDocument::String(Room(), TEXT("CeilingColor"), Color);
    Item->SetStringField(TEXT("Color"), Color);
    Item->SetBoolField(TEXT("CastShadows"), true);
    Item->SetBoolField(TEXT("LightEnabled"), true);
    if (Kind == TEXT("light") || Kind == TEXT("lightstrip"))
    {
        Item->SetNumberField(TEXT("ColorTemperatureKelvin"), 3000);
        Item->SetNumberField(TEXT("Brightness"), 2);
        Item->SetNumberField(TEXT("LightRange"), 5);
    }
    if (Kind == TEXT("windowwall")) { Item->SetNumberField(TEXT("OpeningWidth"), 1.2); Item->SetNumberField(TEXT("OpeningHeight"), 1.1); Item->SetNumberField(TEXT("SillHeight"), .85); }
    if (Kind == TEXT("doorway")) { Item->SetNumberField(TEXT("OpeningWidth"), .9); Item->SetNumberField(TEXT("OpeningHeight"), 2.1); }
    return Item;
}

FString AHomeformWorld::AddItem(const TSharedPtr<FJsonObject>& Item)
{
    const FString Id = Document.Add(Item);
    if (!Id.IsEmpty()) SyncItem(Id);
    return Id;
}

FString AHomeformWorld::Place(const FHomeformCatalogEntry& Entry, const FVector& Location)
{
    const auto Item = NewModelItem(Entry);
    Item->SetNumberField(TEXT("X"), Location.X / 100); Item->SetNumberField(TEXT("Z"), Location.Y / 100); Item->SetNumberField(TEXT("Y"), Location.Z / 100);
    return AddItem(Item);
}

// ---- Workspace: ground, metre grid and backdrop ----

void AHomeformWorld::BuildWorkspace()
{
    if (Workspace) return;
    auto* Flat = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Homeform/Materials/M_Flat.M_Flat"));
    auto* Cube = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
    auto* Sphere = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Sphere.Sphere"));
    Workspace = GetWorld()->SpawnActor<AActor>();
    auto* Root = NewObject<USceneComponent>(Workspace);
    Root->SetMobility(EComponentMobility::Movable);
    Workspace->SetRootComponent(Root);
    Root->RegisterComponent();
    auto Prepare = [this, Root, Flat](UStaticMeshComponent* Component, UStaticMesh* Mesh, const TCHAR* Hex)
    {
        Component->SetupAttachment(Root);
        Component->SetMobility(EComponentMobility::Movable);
        Component->SetStaticMesh(Mesh);
        // Drawn only: it must not catch the cursor, cast shadows or light the rooms.
        Component->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Component->SetCastShadow(false);
        Component->bAffectDynamicIndirectLighting = false;
        Component->bAffectDistanceFieldLighting = false;
        if (Flat)
        {
            auto* Material = UMaterialInstanceDynamic::Create(Flat, Component);
            Material->SetVectorParameterValue(TEXT("Tint"), FLinearColor(FColor::FromHex(Hex)));
            Component->SetMaterial(0, Material);
            WorkspaceMaterials.Add(Material);
        }
        Component->RegisterComponent();
        Workspace->AddInstanceComponent(Component);
    };
    // Floors are 12 cm slabs with their top at zero; the ground sits just under that top.
    auto* Ground = NewObject<UStaticMeshComponent>(Workspace);
    Ground->SetRelativeTransform(FTransform(FRotator::ZeroRotator, FVector(0, 0, -6.5), FVector(600, 600, .1)));
    Prepare(Ground, Cube, TEXT("#e8e5df"));
    // One line per metre over the same 40 m square the original lays out.
    for (int32 Index = -20; Index <= 20; ++Index)
    {
        const double Width = Index % 5 == 0 ? 6 : 3;
        for (const bool bAlongY : { true, false })
        {
            auto* Line = NewObject<UStaticMeshComponent>(Workspace);
            Line->SetRelativeTransform(FTransform(FRotator::ZeroRotator, bAlongY ? FVector(Index * 100, 0, -1.2) : FVector(0, Index * 100, -1.2),
                bAlongY ? FVector(Width / 100, 40, .004) : FVector(40, Width / 100, .004)));
            Prepare(Line, Cube, Index % 5 == 0 ? TEXT("#6f6d66") : TEXT("#96938b"));
        }
    }
    auto* Backdrop = NewObject<UStaticMeshComponent>(Workspace);
    Backdrop->SetRelativeScale3D(FVector(6000));
    Prepare(Backdrop, Sphere, TEXT("#e9e6df"));
    Workspace->SetActorHiddenInGame(true);
}

void AHomeformWorld::SetWorkspace(bool bVisible, float Glow)
{
    if (!Workspace) return;
    Workspace->SetActorHiddenInGame(!bVisible);
    // Seen from far above, the engine's occlusion test can drop the ground for a while;
    // the drawing views show one flat at a time, so they do without it.
    if (auto* Occlusion = IConsoleManager::Get().FindConsoleVariable(TEXT("r.AllowOcclusionQueries"))) Occlusion->Set(bVisible ? 0 : 1, ECVF_SetByCode);
    for (UMaterialInstanceDynamic* Material : WorkspaceMaterials) if (Material) Material->SetScalarParameterValue(TEXT("Glow"), Glow);
}

void AHomeformWorld::SetWalker(const FString& PersonId)
{
    if (auto* Previous = FindActor(WalkerId)) Previous->SetShown(true);
    WalkerId = PersonId;
    if (auto* Current = FindActor(WalkerId)) Current->SetShown(false);
}

bool AHomeformWorld::FloorBounds(FBox2D& Out) const
{
    FBox2D Floors(ForceInit), Everything(ForceInit);
    TArray<FVector> Points;
    for (const auto& Value : Document.Items())
    {
        const auto Item = Value->AsObject();
        if (!Corners(FHomeformDocument::String(Item, TEXT("Id")), Points)) continue;
        const bool bFloor = FHomeformDocument::String(Item, TEXT("Kind")) == TEXT("floorzone");
        for (int32 Index = 0; Index < 4; ++Index)
        {
            Everything += FVector2D(Points[Index]);
            if (bFloor) Floors += FVector2D(Points[Index]);
        }
    }
    Out = Floors.bIsValid ? Floors : Everything;
    return Out.bIsValid;
}

AHomeDesignItem* AHomeformWorld::FindActor(const FString& Id) const { return Actors.FindRef(Id).Get(); }

FString AHomeformWorld::IdOf(const AActor* Actor) const
{
    if (!Actor) return TEXT("");
    if (const auto* Item = Cast<AHomeDesignItem>(Actor)) return Actors.FindRef(Item->Id()).Get() == Item ? Item->Id() : TEXT("");
    for (const FBaked& Entry : Baked) if (Entry.Actor.Get() == Actor) return Entry.SourceId;
    return TEXT("");
}

bool AHomeformWorld::Corners(const FString& Id, TArray<FVector>& Out) const
{
    const auto Item = Document.Find(Id);
    if (!Item) return false;
    const FVector Origin = AHomeDesignItem::PositionOf(Item), Size = AHomeDesignItem::SizeOf(Item);
    const FRotator Rotation = ItemRotation(Item);
    Out.Reset();
    for (const double Z : { 0.0, Size.Z })
        for (const FVector2D& Corner : { FVector2D(-1, -1), FVector2D(1, -1), FVector2D(1, 1), FVector2D(-1, 1) })
            Out.Add(Origin + Rotation.RotateVector(FVector(Corner.X * Size.X / 2, Corner.Y * Size.Y / 2, Z)));
    return true;
}

int32 AHomeformWorld::BakedBound() const { return Baked.FilterByPredicate([](const FBaked& Entry) { return Entry.Actor.IsValid(); }).Num(); }
int32 AHomeformWorld::BakedActive() const { return Baked.FilterByPredicate([](const FBaked& Entry) { return Entry.bActive && Entry.Actor.IsValid(); }).Num(); }
int32 AHomeformWorld::RuntimeStructures() const
{
    int32 Count = 0;
    for (const auto& Pair : Actors) if (Pair.Value && IsBoxy(Pair.Value->Data)) ++Count;
    return Count;
}
