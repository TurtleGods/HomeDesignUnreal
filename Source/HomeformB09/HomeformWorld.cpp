#include "HomeformWorld.h"
#include "Engine/GameViewportClient.h"
#include "HomeformUpdates.h"
#include "Misc/CoreDelegates.h"
#include "HomeDesignItem.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "HAL/FileManager.h"
#include "HAL/IConsoleManager.h"
#include "Misc/ConfigCacheIni.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Engine/StaticMesh.h"
#include "Engine/Texture.h"
#include "Engine/Texture2D.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/World.h"
#include "Engine/DirectionalLight.h"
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
    else if (Kind == TEXT("wall") || Kind == TEXT("column") || Kind == TEXT("beam")) Add(0, 0, W, H, Depth, TEXT("Wall"));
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

void AHomeformWorld::ExtrasOf(const TSharedPtr<FJsonObject>& Item, TArray<FHomeformBox>& Out)
{
    using D = FHomeformDocument;
    const FString Kind = D::String(Item, TEXT("Kind"));
    const double W = D::Number(Item, TEXT("Width"), 1) * 100, Depth = D::Number(Item, TEXT("Depth"), 1) * 100, H = D::Number(Item, TEXT("Height"), 1) * 100;
    const double Opening = FMath::Min(W, D::Number(Item, TEXT("OpeningWidth"), .9) * 100);
    auto Add = [&Out](double X, double Y, double Z, double SizeX, double SizeY, double SizeZ, const TCHAR* Material)
    {
        if (FMath::Min3(SizeX, SizeY, SizeZ) <= .1) return;
        FHomeformBox Box;
        Box.Local = FVector(X, Y, Z); Box.Size = FVector(SizeX, SizeY, SizeZ); Box.Material = Material;
        Out.Add(Box);
    };
    if (Kind == TEXT("windowwall"))
    {
        const double Sill = D::Number(Item, TEXT("SillHeight")) * 100, Top = FMath::Min(H, Sill + D::Number(Item, TEXT("OpeningHeight"), 2.3) * 100);
        const double Fixed = D::Number(Item, TEXT("FixedGlassHeight")) * 100;
        // The bar between the fixed lower pane and the sash above it.
        if (Fixed > 0 && Top - Sill > 10) Add(0, 0, Sill + FMath::Clamp(Fixed, 5.0, Top - Sill - 5), Opening, 4.5, 3.5, TEXT("Frame"));
    }
    else if (Kind == TEXT("slidingdoor"))
    {
        const double Height = FMath::Min(H, D::Number(Item, TEXT("OpeningHeight"), 2.3) * 100), Half = Opening / 2;
        const double Slide = FMath::Clamp(D::Number(Item, TEXT("SlideAmount")), -1.0, 1.0), Tall = Height - 4, Middle = Height / 2, Panel = Half + 1.5;
        for (int32 Index = 0; Index < 2; ++Index)
        {
            // Closed, the two panels fill the opening; each slides behind the other.
            const double X = Index == 0 ? -Opening / 4 + Half * FMath::Max(0.0, Slide) : Opening / 4 - Half * FMath::Max(0.0, -Slide);
            const double Y = Index == 0 ? -2.8 : 2.8;
            Add(X, Y, Middle, Panel - 6, 1.2, Tall - 6, TEXT("Glass"));
            for (const double Side : { -1.0, 1.0 })
            {
                Add(X + Side * Panel / 2, Y, Middle, 3, 2.5, Tall, TEXT("Frame"));
                Add(X, Y, Middle + Side * Tall / 2, Panel, 2.5, 2.5, TEXT("Frame"));
            }
            Add(X + (Index == 0 ? 1 : -1) * (Panel / 2 - 7), Y, FMath::Min(105.0, Height * .5), 1.8, 4.5, 22, TEXT("Frame"));
        }
        Add(0, 0, .9, Opening, Depth, 1.8, TEXT("Frame"));
        Add(0, 0, Height - 1.25, Opening, Depth, 2.5, TEXT("Frame"));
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
        Entry.Color = FHomeformDocument::String(Box, TEXT("color"));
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
#if WITH_EDITOR
    // The editor has every pack's converted models in Content. The packaged application has none of them:
    // each installed pack brings its own in prepared.pak, and lists them in prepared.json.
    if (!Catalog.Load(DataDirectory / TEXT("catalog.json"), Error)) return false;
#endif
    LoadBaked(DataDirectory / TEXT("architecture.json"));
    // Installed packs live with the user's data. -HomeformPackRoot= points automated runs at a scratch folder.
    FString PackRoot = PackRootOverride;
    if (PackRoot.IsEmpty() && !FParse::Value(FCommandLine::Get(), TEXT("HomeformPackRoot="), PackRoot)) PackRoot = FHomeformUpdates::UserRoot() / TEXT("model-packs");
    Packs.Root = FPaths::ConvertRelativePathToFull(PackRoot);
    bPreferPackFiles = FParse::Param(FCommandLine::Get(), TEXT("HomeformRuntimeModels"));
    RefreshPacks();
    BuildWorkspace();
    FString Project;
    // A project named on the command line that is not there (an updater passes on whatever was open, saved or not)
    // must not stop the application from starting: carry on as if none was named.
    if (!FParse::Value(FCommandLine::Get(), TEXT("HomeformProject="), Project) || !FPaths::FileExists(Project))
    {
        Project = DataDirectory / TEXT("B9.homeform.json");
        const FString UserSave = FHomeformUpdates::UserRoot() / TEXT("Projects/B9.homeform.json");
        if (bPreferUserSave && FPaths::FileExists(UserSave)) Project = UserSave;
        // Carry on with whatever was open last time.
        FString Last;
        if (bPreferUserSave && GConfig->GetString(TEXT("Homeform"), TEXT("LastProject"), Last, GGameUserSettingsIni) && FPaths::FileExists(Last)) Project = Last;
    }
    if (!LoadProject(Project)) { Error = Document.Status; return false; }
    return true;
}

void AHomeformWorld::LoadSurfaces(const FString& Filename, const FString& PackKey)
{
    FString Json;
    TSharedPtr<FJsonObject> Object;
    const TArray<TSharedPtr<FJsonValue>>* Values = nullptr;
    if (!FFileHelper::LoadFileToString(Json, *Filename) || !FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Json), Object)
        || !Object || !Object->TryGetArrayField(PackKey.IsEmpty() ? TEXT("materials") : TEXT("Materials"), Values)) return;
    using D = FHomeformDocument;
    for (const auto& Value : *Values)
    {
        const auto Entry = Value ? Value->AsObject() : nullptr;
        if (!Entry) continue;
        FHomeformSurface Surface;
        Surface.Key = D::String(Entry, TEXT("Key")); Surface.Name = D::String(Entry, TEXT("Name"));
        Surface.PackName = PackKey.IsEmpty() ? D::String(Entry,TEXT("Pack")) : D::String(Object,TEXT("Name"));
        Surface.Category = D::String(Entry,TEXT("Category"));
        Surface.Tone = D::String(Entry,TEXT("Tone"));
        Surface.Keywords = D::String(Entry,TEXT("Keywords"));
        const TArray<TSharedPtr<FJsonValue>>* SurfaceTags;
        if (Entry->TryGetArrayField(TEXT("Tags"), SurfaceTags))
            for (const auto& Tag : *SurfaceTags)
                if (Tag && Tag->Type == EJson::String) Surface.Keywords += TEXT(" ") + Tag->AsString();
        Surface.Color = D::String(Entry, TEXT("Color")); Surface.Normal = D::String(Entry, TEXT("Normal")); Surface.Roughness = D::String(Entry, TEXT("Roughness"));
        if (!PackKey.IsEmpty())
        {
            const FString Dir = FPaths::GetPath(Filename);
            auto Safe = [](const FString& File) { return !File.IsEmpty() && File == FPaths::GetCleanFilename(File) && !File.Contains(TEXT(":")) && !File.Contains(TEXT("\\")); };
            if (!Safe(Surface.Color) || !Safe(Surface.Normal) || !Safe(Surface.Roughness)) continue;
            Surface.Key = PackKey / D::String(Entry, TEXT("Id"));
            Surface.Color = Dir / Surface.Color;
            Surface.Normal = Dir / Surface.Normal;
            Surface.Roughness = Dir / Surface.Roughness;
        }
        Surface.DefaultSize = FMath::Clamp(D::Number(Entry, TEXT("DefaultSize"), 1), .05, 20.0);
        Surface.DefaultHeight = FMath::Clamp(D::Number(Entry, TEXT("DefaultHeight"), Surface.DefaultSize), .05, 20.0);
        Surface.NormalDepth = FMath::Clamp(D::Number(Entry, TEXT("NormalDepth"), .3), 0.0, 2.0);
        Surface.RoughnessScale = FMath::Clamp(D::Number(Entry, TEXT("RoughnessScale"), 1), .05, 2.0);
        Surface.bMirror = D::Boolean(Entry, TEXT("MirrorRepeat"));
        const TArray<TSharedPtr<FJsonValue>>* Region;
        if (Entry->TryGetArrayField(TEXT("SampleRegion"), Region) && Region->Num() == 4)
            Surface.Region = FLinearColor((*Region)[0]->AsNumber(), (*Region)[1]->AsNumber(), (*Region)[2]->AsNumber(), (*Region)[3]->AsNumber());
        if (!Surface.Key.IsEmpty() && !Surface.Name.IsEmpty() && !FindSurface(Surface.Key)) Surfaces.Add(Surface);
    }
}

bool AHomeformWorld::HasSurface(const TSharedPtr<FJsonObject>& Item)
{
    const FString Kind = FHomeformDocument::String(Item, TEXT("Kind"));
    return Kind == TEXT("floorzone") || Kind == TEXT("wall") || Kind == TEXT("column") || Kind == TEXT("beam") || Kind == TEXT("ceilingpanel")
        || Kind == TEXT("doorway") || Kind == TEXT("windowwall") || Kind == TEXT("slidingdoor");
}

// Style is a saved Surface record: Material key, Width and Height of one repeat in metres, RotationDegrees.
// A finish whose pack is missing keeps the plain colour and the saved choice.
void AHomeformWorld::Dress(FHomeformPart& Part, const TSharedPtr<FJsonObject>& Style) const
{
    Part.bSurface = true;
    if (!Style) return;
    Part.Surface = FindSurface(FHomeformDocument::String(Style, TEXT("Material")));
    auto Repeat = [&Style](const TCHAR* Field) { const double Value = FHomeformDocument::Number(Style, Field, 1); return (FMath::IsFinite(Value) ? FMath::Clamp(Value, .05, 20.0) : 1.0) * 100; };
    Part.Repeat = FVector2D(Repeat(TEXT("Width")), Repeat(TEXT("Height")));
    const double Rotation = FHomeformDocument::Number(Style, TEXT("RotationDegrees"));
    Part.SurfaceRotation = FMath::IsFinite(Rotation) ? FMath::Fmod(Rotation, 360.0) : 0;
}

bool AHomeformWorld::NewProject(const FString& Kind)
{
    const FString DataDirectory = FPaths::ProjectContentDir() / TEXT("Homeform/Data");
    if (Kind == TEXT("b9")) return LoadProject(DataDirectory / TEXT("B9.homeform.json"));
    if (Kind == TEXT("b03f07")) return LoadProject(DataDirectory / TEXT("B03F07.homeform.json"));
    // The same starting room as the original application: 5.8 x 4.4 m, 2.8 m high.
    const TCHAR* Empty = TEXT("{\"StructuresLocked\":false,\"Notes\":[],\"Version\":1,\"LightsOnly\":false,\"RoomLightsEnabled\":true,\"Name\":\"我的家\",")
        TEXT("\"Room\":{\"FloorSurface\":{\"Material\":\"\",\"Width\":1,\"Height\":1,\"RotationDegrees\":0},\"WallSurface\":{\"Material\":\"\",\"Width\":1,\"Height\":1,\"RotationDegrees\":0},")
        TEXT("\"CenterX\":0,\"CenterZ\":0,\"UseDefaultShell\":true,\"Width\":5.8,\"Depth\":4.4,\"Height\":2.8,\"FloorColor\":\"#aa9f92\",\"WallColor\":\"#d7d1c8\",\"CeilingColor\":\"#eeeae4\",\"ShowCeiling\":false,\"Openings\":[]},")
        TEXT("\"Items\":[]}");
    if (!Document.LoadJson(Empty)) return false;
    // A new room has no file yet: the first save asks where to put it.
    SourcePath.Reset(); SavePath.Reset();
    Opened();
    return true;
}

FString AHomeformWorld::SuggestedSave() const
{
    const FString Shipped = FPaths::ConvertRelativePathToFull(FPaths::ProjectContentDir() / TEXT("Homeform/Data"));
    if (!SavePath.IsEmpty() && !SavePath.Contains(TEXT("/Projects/Cloud/"))) return SavePath;
    const FString Name = SourcePath.StartsWith(Shipped) ? FPaths::GetCleanFilename(SourcePath) : FPaths::MakeValidFileName(ProjectName()) + TEXT(".homeform.json");
    return FPaths::ConvertRelativePathToFull(FHomeformUpdates::UserRoot() / TEXT("Projects") / Name);
}

bool AHomeformWorld::SaveAs(const FString& Filename)
{
    if (!Document.Save(Filename)) return false;
    SourcePath = SavePath = FPaths::ConvertRelativePathToFull(Filename);
    return true;
}

bool AHomeformWorld::LoadProject(const FString& Filename)
{
    if (!Document.Load(Filename)) return false;
    SourcePath = FPaths::ConvertRelativePathToFull(Filename);
    // The examples shipped with the program are never written over, and have no file of the user's yet:
    // the first save asks for a name, as it does for a new room.
    const FString Shipped = FPaths::ConvertRelativePathToFull(FPaths::ProjectContentDir() / TEXT("Homeform/Data"));
    SavePath = SourcePath.StartsWith(Shipped) ? FString() : SourcePath;
    const FString AssetDirectory = FPaths::GetPath(SourcePath);
    for (const auto& Value : Document.Items())
    {
        const auto Item = Value->AsObject();
        if (FHomeformDocument::String(Item, TEXT("Kind")) != TEXT("model") || Item->HasField(TEXT("ModelId"))) continue;
        // The copy in Saved/Projects has no asset folder beside it, so remember what the file resolved to.
        if (const auto* Entry = Catalog.Resolve(Item, AssetDirectory)) Item->SetStringField(TEXT("ModelId"), Entry->Id);
    }
    Opened();
    return true;
}

void AHomeformWorld::Opened()
{
    TArray<FString> Ids;
    Actors.GetKeys(Ids);
    for (const FString& Id : Ids) Forget(Id);
    WalkerId.Reset();
    Sync();
}

bool AHomeformWorld::Save() { return !SavePath.IsEmpty() && Document.Save(SavePath); }

bool AHomeformWorld::HasShell() const { const auto R = Room(); return R && FHomeformDocument::Boolean(R, TEXT("UseDefaultShell"), true); }

// The floor, the back and left walls with their openings, and a ceiling seen only when walking.
void AHomeformWorld::SyncShell()
{
    using D = FHomeformDocument;
    const auto R = Room();
    if (!HasShell()) { Forget(ShellId()); return; }
    FString Signature = D::ToString(R);
    const FVector CentreOffset(D::Number(R, TEXT("CenterX")) * 100, D::Number(R, TEXT("CenterZ")) * 100, 0);
    const double HalfW = D::Number(R, TEXT("Width"), 5.8) * 50, HalfD = D::Number(R, TEXT("Depth"), 4.4) * 50;
    TArray<FBox> Cutters;
    for (const auto& Pair : Walls)
    {
        const auto& State = Pair.Value;
        if (State.Kind != TEXT("column") && State.Kind != TEXT("beam")) continue;
        if (FMath::Abs(FMath::Sin(2 * State.Angle)) > .00001) continue;
        const FBox Local = State.Bounds.ShiftBy(-CentreOffset);
        if (Local.Min.X >= -HalfW + 4 && Local.Min.Y >= -HalfD + 4) continue;
        if (Local.Max.X <= -HalfW - 4 || Local.Max.Y <= -HalfD - 4 || Local.Min.X >= HalfW || Local.Min.Y >= HalfD) continue;
        Cutters.Add(Local);
        Signature += FString::Printf(TEXT("|%.6f,%.6f,%.6f,%.6f,%.6f,%.6f"), Local.Min.X, Local.Min.Y, Local.Min.Z, Local.Max.X, Local.Max.Y, Local.Max.Z);
    }
    AHomeDesignItem* Actor = Actors.FindRef(ShellId()).Get();
    if (Actor && Signatures.FindRef(ShellId()) == Signature) return;
    if (!Actor) { Actor = GetWorld()->SpawnActor<AHomeDesignItem>(); Actors.Add(ShellId(), Actor); }
    Signatures.Add(ShellId(), Signature);
    const double W = D::Number(R, TEXT("Width"), 5.8) * 100, Depth = D::Number(R, TEXT("Depth"), 4.4) * 100, H = D::Number(R, TEXT("Height"), 2.8) * 100;
    auto Colour = [&R](const TCHAR* Field, const TCHAR* Default) { return FLinearColor(FColor::FromHex(D::String(R, Field, Default))); };
    const FLinearColor Floor = Colour(TEXT("FloorColor"), TEXT("#aa9f92")), Wall = Colour(TEXT("WallColor"), TEXT("#d7d1c8")), Ceiling = Colour(TEXT("CeilingColor"), TEXT("#eeeae4"));
    TArray<FHomeformPart> Parts;
    const auto FloorStyle = D::Child(R, TEXT("FloorSurface")), WallStyle = D::Child(R, TEXT("WallSurface"));
    auto Box = [&](const FVector& Centre, const FVector& Size, const FLinearColor& Tint, bool bCeiling = false, const TSharedPtr<FJsonObject>& Style = nullptr, float Roughness = .9f)
    {
        FHomeformPart Part;
        Part.MeshPath = TEXT("/Engine/BasicShapes/Cube.Cube"); Part.Tint = Tint; Part.bCeiling = bCeiling; Part.Roughness = Roughness;
        Part.LocalTransform = FTransform(FRotator::ZeroRotator, Centre, Size / 100);
        Dress(Part, Style);
        Parts.Add(Part);
    };
    auto WallBox = [&](const FVector& Centre, const FVector& Size)
    {
        TArray<FHomeformBox> Pieces = { FHomeformBox{Centre, Size, TEXT("Wall")} };
        for (const FBox& Cutter : Cutters) CutWall(Pieces, Cutter);
        for (const auto& Piece : Pieces) Box(Piece.Local, Piece.Size, Wall, false, WallStyle, .84f);
    };
    Box(FVector(0, 0, -4), FVector(W, Depth, 8), Floor, false, FloorStyle, .52f);
    Box(FVector(0, 0, H + 3), FVector(W, Depth, 6), Ceiling, true);
    const TArray<TSharedPtr<FJsonValue>>* Openings = nullptr;
    R->TryGetArrayField(TEXT("Openings"), Openings);
    for (const bool bBack : { true, false })
    {
        const double Length = bBack ? W : Depth;
        struct FHole { double Left, Right, Bottom, Top; bool bWindow; };
        TArray<FHole> Holes;
        TArray<double> Across = { -Length / 2, Length / 2 }, Up = { 0, H };
        if (Openings) for (const auto& Value : *Openings)
        {
            const auto Opening = Value ? Value->AsObject() : nullptr;
            if (!Opening || (D::String(Opening, TEXT("Wall"), TEXT("Back")) == TEXT("Back")) != bBack) continue;
            const bool bWindow = D::Boolean(Opening, TEXT("IsWindow"));
            const double Width = FMath::Clamp(D::Number(Opening, TEXT("Width"), .9) * 100, 30.0, Length);
            const double Centre = FMath::Clamp(D::Number(Opening, TEXT("Center")) * 100, -Length / 2 + Width / 2, Length / 2 - Width / 2);
            const double Bottom = bWindow ? FMath::Clamp(D::Number(Opening, TEXT("SillHeight"), .85) * 100, 10.0, H - 40) : 0;
            const double Top = FMath::Min(H, Bottom + FMath::Clamp(D::Number(Opening, TEXT("Height"), 2.1) * 100, 30.0, H - Bottom));
            Holes.Add({ Centre - Width / 2, Centre + Width / 2, Bottom, Top, bWindow });
            Across.Add(Centre - Width / 2); Across.Add(Centre + Width / 2); Up.Add(Bottom); Up.Add(Top);
        }
        Across.Sort(); Up.Sort();
        for (int32 X = 0; X + 1 < Across.Num(); ++X) for (int32 Z = 0; Z + 1 < Up.Num(); ++Z)
        {
            const double Start = Across[X], End = Across[X + 1], Bottom = Up[Z], Top = Up[Z + 1];
            if (End - Start < .1 || Top - Bottom < .1) continue;
            const double MidX = (Start + End) / 2, MidZ = (Bottom + Top) / 2;
            if (Holes.ContainsByPredicate([&](const FHole& Hole) { return MidX > Hole.Left && MidX < Hole.Right && MidZ > Hole.Bottom && MidZ < Hole.Top; })) continue;
            if (bBack) WallBox(FVector(MidX, -Depth / 2, MidZ), FVector(End - Start, 8, Top - Bottom));
            else WallBox(FVector(-W / 2, MidX, MidZ), FVector(8, End - Start, Top - Bottom));
        }
        // Window frames mark the glazed openings.
        for (const FHole& Hole : Holes) if (Hole.bWindow)
            for (const double Edge : { Hole.Bottom, Hole.Top - 2.5 })
            {
                if (bBack) Box(FVector((Hole.Left + Hole.Right) / 2, -Depth / 2, Edge + 1.25), FVector(Hole.Right - Hole.Left, 4.5, 2.5), FLinearColor(.02f, .02f, .025f));
                else Box(FVector(-W / 2, (Hole.Left + Hole.Right) / 2, Edge + 1.25), FVector(4.5, Hole.Right - Hole.Left, 2.5), FLinearColor(.02f, .02f, .025f));
            }
    }
    const auto Item = MakeShared<FJsonObject>();
    Item->SetStringField(TEXT("Id"), ShellId()); Item->SetStringField(TEXT("Kind"), TEXT("room"));
    Item->SetNumberField(TEXT("X"), D::Number(R, TEXT("CenterX"))); Item->SetNumberField(TEXT("Z"), D::Number(R, TEXT("CenterZ")));
    Item->SetNumberField(TEXT("Y"), 0); Item->SetNumberField(TEXT("Rotation"), 0);
    Item->SetNumberField(TEXT("Width"), W / 100); Item->SetNumberField(TEXT("Depth"), Depth / 100); Item->SetNumberField(TEXT("Height"), H / 100);
    Actor->BuildParts(Item, Parts, AHomeDesignItem::SizeOf(Item));
    Actor->SetCeilingsVisible(bCeilings);
}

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
    // The pre-built blocks carry the original colours only; a recoloured or textured piece is drawn afresh.
    if (!FHomeformDocument::String(FHomeformDocument::Child(Item, TEXT("Surface")), TEXT("Material")).IsEmpty()) return false;
    const FString Colour = FHomeformDocument::String(Item, TEXT("Color"));
    if (Baked.ContainsByPredicate([&](const FBaked& Entry) { return Entry.SourceId == Id && !Entry.Color.IsEmpty() && !Entry.Color.Equals(Colour, ESearchCase::IgnoreCase); })) return false;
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
    if (!Document.Find(Id)) BakedOnly.Remove(Id);
}

void AHomeformWorld::SyncObject(const TSharedPtr<FJsonObject>& Item, bool bInteractive)
{
    const FString Id = FHomeformDocument::String(Item, TEXT("Id"));
    const FWallState* Wall = bInteractive ? nullptr : Walls.Find(Id);
    const bool bJoined = Wall && Wall->Revision;
    bool bBaked = false;
    if (IsBoxy(Item))
    {
        TArray<FHomeformBox> Boxes, Extras;
        BoxesOf(Item, RoomHeight(), Boxes);
        bBaked = !bJoined && MatchesBaked(Item, Boxes);
        SetBakedActive(Id, bBaked);
        if (bBaked) BakedOnly.Add(Id); else BakedOnly.Remove(Id);
        if (bBaked)
        {
            // The pre-built blocks are the walls; only a door's panels or a window's bar still need an actor.
            ExtrasOf(Item, Extras);
            if (Extras.IsEmpty()) { Forget(Id); return; }
        }
    }
    // A model's look also depends on which packs are installed.
    FString Signature = FHomeformDocument::ToString(Item) + FString::FromInt(CatalogRevision) + (bBaked ? TEXT("B") : TEXT(""));
    if (bJoined) Signature += TEXT("J") + LexToString(Wall->Revision);
    // A seated person is posed to fit their seat.
    if (const auto Seat = SeatOf(Item)) Signature += FHomeformDocument::ToString(Seat);
    AHomeDesignItem* Actor = Actors.FindRef(Id).Get();
    if (Actor && Signatures.FindRef(Id) == Signature) { Actor->Data = Item; return; }
    if (!Actor) { Actor = GetWorld()->SpawnActor<AHomeDesignItem>(); Actors.Add(Id, Actor); }
    Signatures.Add(Id, Signature);
    BuildVisual(Actor, Item, bBaked, bJoined ? &Wall->Parts : nullptr);
    Actor->ApplyFurnitureFinishes(*this);
    Actor->SetCeilingsVisible(bCeilings);
    Actor->SetShown(Id != WalkerId);
}

void AHomeformWorld::BuildVisual(AHomeDesignItem* Actor, const TSharedPtr<FJsonObject>& Item, bool bExtrasOnly, const TArray<FHomeformBox>* Joined)
{
    const FString Kind = FHomeformDocument::String(Item, TEXT("Kind"));
    if (Kind == TEXT("model"))
    {
        const auto* Entry = ResolveModel(Item);
        // Aquarium geometry is assembled by the actor so its glass and fish can move independently.
        const bool bAquarium = Entry && FHomeformDocument::String(Entry->Properties, TEXT("type")) == TEXT("aquarium");
        // An opened fridge or a drawn-back curtain is the same item wearing its other shape.
        const auto* Shape = Entry && !bAquarium && FHomeformDocument::Boolean(Item, TEXT("Open")) ? OpenShape(Item) : nullptr;
        const auto* Source = Shape ? Shape : Entry;
        Actor->BuildModel(Item, Entry, Source && !bAquarium && Source->MeshPath.IsEmpty() ? RuntimeMesh(*Source) : nullptr, Shape);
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
        if (Joined) Boxes = *Joined;
        else if (!bExtrasOnly) BoxesOf(Item, RoomHeight(), Boxes);
        ExtrasOf(Item, Boxes);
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
            Part.LocalTransform = FTransform(FRotator::ZeroRotator, Box.Local, Box.Size / 100);
            Part.bCeiling = Box.Material == TEXT("Ceiling");
            // The piece's own colour and finish; frames, lamp bodies and a floor's ceiling keep their prepared material.
            const bool bOwn = Box.Material == TEXT("Wall") || Box.Material == TEXT("Floor") || Box.Material == TEXT("Outdoor") || Box.Material == TEXT("Cabinet")
                || (Box.Material == TEXT("Ceiling") && Kind == TEXT("ceilingpanel"));
            if (bOwn)
            {
                Part.Tint = Color;
                Part.Roughness = Box.Material == TEXT("Floor") ? .52f : Box.Material == TEXT("Cabinet") ? .58f : Box.Material == TEXT("Wall") ? .84f : .9f;
                Dress(Part, HasSurface(Item) ? FHomeformDocument::Child(Item, TEXT("Surface")) : nullptr);
            }
            else if (Box.Material == TEXT("Glass")) { Part.MaterialPath = TEXT("/Game/Homeform/Materials/M_Glass.M_Glass"); Part.bGlass = true; }
            else Part.MaterialPath = FString::Printf(TEXT("/Game/B09/Materials/M_%s.M_%s"), *Box.Material, *Box.Material);
            Parts.Add(Part);
        }
    }
    else if (Kind == TEXT("person"))
    {
        // The prepared figures are 57.83 x 32.42 x 170 cm standing, centred on their bounds; the standing one's own origin is 4.1 cm behind that centre.
        FHomeformPart Part;
        if (SeatedPose(Item, Part.LocalTransform)) Part.MeshPath = TEXT("/Game/Homeform/People/Seated/SM_Suit170_Seated.SM_Suit170_Seated");
        else
        {
            Part.MeshPath = TEXT("/Game/Homeform/People/Standing/SM_Suit170_Standing.SM_Suit170_Standing");
            Part.LocalTransform = FTransform(FRotator::ZeroRotator, FVector(0, 4.1 * D / 32.42, 0), FVector(W / 57.83, D / 32.42, H / 170));
        }
        Parts.Add(Part);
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
    if (const auto Item = Document.Find(Id)) SyncObject(Item, true);
    if (auto* Actor = FindActor(Id))
    {
        if (Actor->HasCurtainGlow() || Actor->HasLight()) ApplyLights();
        else Actor->ApplyLightState(!bDrawing && MasterLights());
    }
}

void AHomeformWorld::Sync()
{
    ApplyPanorama();
    TSet<FString> Ids;
    SyncSeated();
    SyncWallJoints();
    for (const auto& Value : Document.Items())
    {
        const auto Item = Value->AsObject();
        Ids.Add(FHomeformDocument::String(Item, TEXT("Id")));
        SyncObject(Item);
    }
    SyncShell();
    if (HasShell()) Ids.Add(ShellId());
    TArray<FString> Existing;
    Actors.GetKeys(Existing);
    for (const FString& Id : Existing) if (!Ids.Contains(Id)) Forget(Id);
    for (FBaked& Entry : Baked) if (Entry.bActive && !Ids.Contains(Entry.SourceId)) SetBakedActive(Entry, false);
    ApplyLights();
}

bool AHomeformWorld::SetPhotoEmitters(bool bEnabled)
{
    int32 Remaining = 256;
    if (bEnabled)
        for (const auto& Pair : Actors)
            if (Pair.Value && (Remaining -= Pair.Value->PhotoEmitterCount()) < 0) return false;
    for (const auto& Pair : Actors)
        if (Pair.Value) Pair.Value->SetPhotoEmitters(bEnabled);
    ApplyLights();
    return true;
}

void AHomeformWorld::ApplyLights()
{
    const bool bMaster = !bDrawing && MasterLights();
    // Match in curtain-local centimetres. Never edit the saved channel brightness.
    TMap<AHomeDesignItem*, float> Wash;
    for (const auto& Pair : Actors)
    {
        auto* Cloth = Pair.Value.Get();
        if (!Cloth || !Cloth->HasCurtainGlow()) continue;
        const FVector Size = AHomeDesignItem::SizeOf(Cloth->Data);
        AHomeDesignItem* Nearest = nullptr;
        double Best = TNumericLimits<double>::Max();
        for (const auto& Candidate : Actors)
        {
            auto* Lamp = Candidate.Value.Get();
            if (!Lamp || !Lamp->HasLight() || FHomeformDocument::String(Lamp->Data, TEXT("ModelId")) != TEXT("homeform-lounge/light-channel-down-corner-100")) continue;
            if (FMath::Abs(Cloth->Facing().Dot(Lamp->Facing())) < .96) continue;
            const FVector P = Cloth->GetActorTransform().InverseTransformPosition(Lamp->GetActorLocation());
            if (FMath::Abs(P.X) > Size.X * .5 || P.Y < 0 || P.Y > Size.Y * .5 + 25.
                || P.Z < Size.Z - FMath::Min(45., Size.Z * .25) || P.Z > Size.Z + 15.) continue;
            const double Score = FVector::DistSquared(P, FVector(0, Size.Y * .5, Size.Z));
            if (Score < Best) { Best = Score; Nearest = Lamp; }
        }
        Cloth->ApplyCurtainLights(bMaster, Nearest != nullptr);
        if (Nearest)
        {
            float& Scale = Wash.FindOrAdd(Nearest, 1.f);
            Scale = FMath::Min(Scale, Cloth->WashFraction());
        }
    }
    for (const auto& Pair : Actors)
        if (auto* Actor = Pair.Value.Get())
            if (Actor->HasLight()) Actor->ApplyLightState(!bDrawing && LightSwitchOn(Actor->Data), Wash.FindRef(Actor, 1.f), bUplightBounce ? RoomHeight() * 100 : 0);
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
    Panoramas.Reset();
    TArray<FString> Environments;
    IFileManager::Get().FindFiles(Environments, *(Packs.EnvironmentRoot() / TEXT("*")), false, true);
    // Each version replaces the whole catalogue, including entries removed by the author.
    Environments.Sort();
    TMap<FString, FString> LatestEnvironment;
    for (const FString& Folder : Environments)
    {
        FString PackId, Version;
        if (!Folder.Split(TEXT("@"), &PackId, &Version)) continue;
        FString& LatestVersion = LatestEnvironment.FindOrAdd(PackId);
        if (!LatestVersion.IsEmpty() && FHomeformPackStore::CompareVersions(Version, LatestVersion) <= 0) continue;
        const FString Dir = Packs.EnvironmentRoot() / Folder;
        FString Json;
        TSharedPtr<FJsonObject> Manifest;
        const TArray<TSharedPtr<FJsonValue>>* Entries = nullptr;
        if (!FFileHelper::LoadFileToString(Json, *(Dir / TEXT("catalog.json")))
            || !FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Json), Manifest)
            || !Manifest || !Manifest->TryGetArrayField(TEXT("environments"), Entries)) continue;
        if (!LatestVersion.IsEmpty())
            Panoramas.RemoveAll([&](const FPanorama& P){ return P.Id.StartsWith(PackId + TEXT("/"), ESearchCase::CaseSensitive); });
        LatestVersion = Version;
        for (const auto& Entry : *Entries)
        {
            const auto Item = Entry->AsObject();
            if (!Item) continue;
            const FString File = FHomeformDocument::String(Item, TEXT("file"));
            if (FPaths::GetCleanFilename(File) != File || File.Contains(TEXT(":")) || !File.EndsWith(TEXT(".jpg"))) continue;
            const FString Id = PackId / FPaths::GetBaseFilename(File);
            FPanorama Photo{Id, FHomeformDocument::String(Item, TEXT("name")), Dir / File, Version,
                float(FHomeformDocument::Number(Item, TEXT("sunAzimuth"))),
                float(FHomeformDocument::Number(Item, TEXT("sunElevation"), -1))};
            Panoramas.Add(MoveTemp(Photo));
        }
    }
    ApplyPanorama(true);
    Surfaces.Reset();
    MaterialVersions.Reset();
    LoadSurfaces(FPaths::ProjectContentDir() / TEXT("Homeform/Data/materials.json"));
    TArray<FString> Folders;
    IFileManager::Get().FindFiles(Folders, *(Packs.SurfaceRoot() / TEXT("*")), false, true);
    Folders.Sort();
    for (const FString& Folder : Folders)
    {
        FString Id, Version;
        if (!Folder.Split(TEXT("@"), &Id, &Version)) continue;
        LoadSurfaces(Packs.SurfaceRoot() / Folder / TEXT("catalog.json"), Folder);
        FString& Latest = MaterialVersions.FindOrAdd(TEXT("materials:") + Id);
        if (Latest.IsEmpty() || FHomeformPackStore::CompareVersions(Version, Latest) > 0) Latest = Version;
    }
    Signatures.Remove(ShellId());
    Installed.Reset();
    for (const FHomeformPack& Pack : Packs.Latest())
    {
#if !WITH_EDITOR
        // A pack may bring its models already prepared, as a pak beside its catalogue.
        const FString Pak = Pack.Directory / TEXT("prepared.pak"), List = Pack.Directory / TEXT("prepared.json");
        if (!MountedPaks.Contains(Pak) && FPaths::FileExists(Pak) && FPaths::FileExists(List) && FCoreDelegates::MountPak.IsBound() && FCoreDelegates::MountPak.Execute(Pak, 100))
        {
            FString Ignored;
            MountedPaks.Add(Pak);
            Catalog.Load(List, Ignored, true);
        }
#endif
        for (const FHomeformPackModel& Model : Pack.Models)
        {
            FHomeformCatalogEntry Entry;
            Entry.Id = Pack.Id + TEXT("/") + Model.Id;
            Entry.Name = Model.Name; Entry.Size = Model.Size; Entry.Properties = Model.Properties;
            Entry.Pack = Pack.Id; Entry.Version = Pack.Version;
            Entry.GlbPath = Pack.Directory / Model.File; Entry.Filename = FPaths::GetCleanFilename(Model.File);
            // Reuse a prepared mesh only for the exact GLB it was built from.
            // A newer pack can keep the same model ID while changing its geometry
            // or textures; in that case load the installed GLB at run time.
            if (const auto* Prepared = bPreferPackFiles ? nullptr : Catalog.Find(Entry.Id))
                if (!Prepared->SHA1.IsEmpty() && Prepared->SHA1 == FHomeformPackStore::Sha1(Entry.GlbPath))
                { Entry.MeshPath = Prepared->MeshPath; Entry.MeshSize = Prepared->Size; Entry.SHA1 = Prepared->SHA1; }
            Installed.Add(Entry);
        }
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
#if WITH_EDITOR
    const FString Folder = FPaths::ConvertRelativePathToFull(FPaths::ProjectDir() / TEXT("SourceAssets/model-packs"));
#else
    // Packaging copies the published packs here.
    const FString Folder = FPaths::ConvertRelativePathToFull(FPaths::ProjectContentDir() / TEXT("Homeform/Packs"));
#endif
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

bool AHomeformWorld::IsVariant(const FHomeformCatalogEntry& Entry)
{ return Entry.Properties && Entry.Properties->HasTypedField<EJson::String>(TEXT("variant_of")); }

TArray<const FHomeformCatalogEntry*> AHomeformWorld::OpenShapes(const FHomeformCatalogEntry* Model) const
{
    TArray<const FHomeformCatalogEntry*> Shapes;
    FString Pack, Name;
    if (!Model || IsVariant(*Model) || !Model->Id.Split(TEXT("/"), &Pack, &Name, ESearchCase::CaseSensitive, ESearchDir::FromEnd)) return Shapes;
    auto Opens = [&](const FHomeformCatalogEntry& Entry)
    { return Entry.Id.StartsWith(Pack + TEXT("/")) && FHomeformDocument::String(Entry.Properties, TEXT("variant_of")) == Name; };
    auto Direction = [](const FHomeformCatalogEntry* Entry) { return FHomeformDocument::String(Entry->Properties, TEXT("open_direction")); };
    auto Collect = [&](const TArray<FHomeformCatalogEntry>& Entries)
    {
        for (const auto& Entry : Entries)
            if (Opens(Entry) && !Shapes.ContainsByPredicate([&](const auto* Other) { return Direction(Other) == Direction(&Entry); })) Shapes.Add(&Entry);
    };
    // An installed pack first, then the models prepared with the application.
    Collect(Installed);
    if (Shapes.IsEmpty()) Collect(Catalog.Entries);
    // Left comes before right, whatever order the pack lists them in.
    Shapes.StableSort([&](const FHomeformCatalogEntry& A, const FHomeformCatalogEntry& B) { return Direction(&A) == TEXT("left") && Direction(&B) != TEXT("left"); });
    return Shapes;
}

const FHomeformCatalogEntry* AHomeformWorld::OpenShape(const FHomeformCatalogEntry* Model, const FString& Direction) const
{
    const auto Shapes = OpenShapes(Model);
    if (Shapes.IsEmpty()) return nullptr;
    const auto* Found = Shapes.FindByPredicate([&](const auto* Entry) { return FHomeformDocument::String(Entry->Properties, TEXT("open_direction")) == Direction; });
    return Found ? *Found : Shapes[0];
}

const FHomeformCatalogEntry* AHomeformWorld::OpenShape(const TSharedPtr<FJsonObject>& Item) const
{ return OpenShape(ResolveModel(Item), FHomeformDocument::String(Item, TEXT("OpenDirection"))); }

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
    else if (Kind == TEXT("wall") || Kind == TEXT("doorway") || Kind == TEXT("windowwall") || Kind == TEXT("slidingdoor")) Size = FVector(2.4, .12, Ceiling);
    else if (Kind == TEXT("beam")) Size = FVector(2.4, .3, .4);
    else if (Kind == TEXT("column")) Size = FVector(.5, .5, Ceiling);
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
    Document.AnchorBeam(Item);
    if (Kind == TEXT("beam") || Kind == TEXT("wall") || Kind == TEXT("doorway") || Kind == TEXT("windowwall") || Kind == TEXT("slidingdoor")) Color = FHomeformDocument::String(Room(), TEXT("WallColor"), Color);
    else if (Kind == TEXT("column")) Color = TEXT("#8d9186");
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
    if (Kind == TEXT("slidingdoor")) { Item->SetNumberField(TEXT("OpeningWidth"), 1.8); Item->SetNumberField(TEXT("OpeningHeight"), FMath::Min(2.2, Ceiling - .1)); Item->SetNumberField(TEXT("SlideAmount"), 0); }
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
    WorkspaceGround = NewObject<UStaticMeshComponent>(Workspace);
    WorkspaceGround->SetRelativeTransform(FTransform(FRotator::ZeroRotator, FVector(0, 0, -6.5), FVector(600, 600, .1)));
    Prepare(WorkspaceGround, Cube, TEXT("#e8e5df"));
    // One line per metre over the same 40 m square the original lays out.
    for (int32 Index = -20; Index <= 20; ++Index)
    {
        const double Width = Index % 5 == 0 ? 6 : 3;
        for (const bool bAlongY : { true, false })
        {
            auto* Line = NewObject<UStaticMeshComponent>(Workspace);
            Line->SetRelativeTransform(FTransform(FRotator::ZeroRotator, bAlongY ? FVector(Index * 100, 0, -1.2) : FVector(0, Index * 100, -1.2),
                bAlongY ? FVector(Width / 100, 40, .004) : FVector(40, Width / 100, .004)));
            GridLines.Add(Line);
            Prepare(Line, Cube, Index % 5 == 0 ? TEXT("#6f6d66") : TEXT("#96938b"));
        }
    }
    for (TActorIterator<ADirectionalLight> It(GetWorld()); It; ++It)
    {
        if (!It->ActorHasTag(TEXT("Day"))) continue;
        DayLight = *It;
        DefaultSunRotation = It->GetActorRotation();
        break;
    }
    Backdrop = NewObject<UStaticMeshComponent>(Workspace);
    Backdrop->SetRelativeScale3D(FVector(6000));
    Prepare(Backdrop, Sphere, TEXT("#e9e6df"));
    PanoramaSphere = NewObject<UStaticMeshComponent>(this);
    AddInstanceComponent(PanoramaSphere);
    PanoramaSphere->SetStaticMesh(Sphere);
    PanoramaSphere->SetWorldScale3D(FVector(6000));
    PanoramaSphere->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    PanoramaSphere->SetCastShadow(false);
    PanoramaSphere->bAffectDynamicIndirectLighting = false;
    PanoramaSphere->bAffectDistanceFieldLighting = false;
    PanoramaSphere->SetVisibility(false);
    PanoramaSphere->RegisterComponent();
    Workspace->SetActorHiddenInGame(true);
}

void AHomeformWorld::SetWorkspace(bool bVisible, float Glow, bool bFromAbove, bool bPlan, bool bDay)
{
    if (!Workspace) return;
    bWorkspaceVisible = bVisible;
    if (bDrawing != bPlan)
    {
        bDrawing = bPlan;
        ApplyLights();
    }
    bOrbit = bFromAbove && !bPlan;
    bDaytime = bDay;
    for (UStaticMeshComponent* Line : GridLines) Line->SetVisibility(bFromAbove);
    PanoramaGlow = Glow;
    ApplyPanorama();
    // Seen from far above, the engine's occlusion test can drop the ground for a while;
    // the drawing views show one flat at a time, so they do without it.
    if (auto* Occlusion = IConsoleManager::Get().FindConsoleVariable(TEXT("r.AllowOcclusionQueries"))) Occlusion->Set(bVisible && bFromAbove ? 0 : 1, ECVF_SetByCode);
    for (UMaterialInstanceDynamic* Material : WorkspaceMaterials) if (Material) Material->SetScalarParameterValue(TEXT("Glow"), (!bFromAbove && !bDay) ? Glow * .04f : Glow);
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
    if (HasShell())
    {
        const auto R = Room();
        const FVector2D Centre(FHomeformDocument::Number(R, TEXT("CenterX")) * 100, FHomeformDocument::Number(R, TEXT("CenterZ")) * 100);
        const FVector2D Half(FHomeformDocument::Number(R, TEXT("Width"), 5.8) * 50, FHomeformDocument::Number(R, TEXT("Depth"), 4.4) * 50);
        Floors += Centre - Half; Floors += Centre + Half;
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
    for (const auto& Pair : Actors) if (Pair.Value && IsBoxy(Pair.Value->Data) && !BakedOnly.Contains(Pair.Key)) ++Count;
    return Count;
}

UTexture2D* AHomeformWorld::PanoramaPreview() const
{
    return PanoramaMaterial ? Cast<UTexture2D>(PanoramaMaterial->K2_GetTextureParameterValue(TEXT("Panorama"))) : nullptr;
}

void AHomeformWorld::SetPhotoSky(bool bShow)
{
    // The photo supplies the entire sky. Skip the procedural atmosphere and
    // its editor coverage overlay only in this game viewport.
    if (auto* Viewport = GetWorld() ? GetWorld()->GetGameViewport() : nullptr)
    {
        auto& Flags = Viewport->EngineShowFlags;
        if (bShow && Flags.Atmosphere)
        {
            bRestoreAtmosphere = true;
            Flags.SetAtmosphere(false);
        }
        else if (!bShow && bRestoreAtmosphere)
        {
            Flags.SetAtmosphere(true);
            bRestoreAtmosphere = false;
        }
    }
}

void AHomeformWorld::EndPlay(const EEndPlayReason::Type Reason)
{
    SetPhotoSky(false);
    Super::EndPlay(Reason);
}

void AHomeformWorld::ApplyPanorama(bool bRetry)
{
    if (!PanoramaSphere || !Workspace) return;
    using D = FHomeformDocument;
    const auto RootData = Document.Root;
    const FString Key = D::String(RootData, TEXT("Panorama"));
    const auto* Selected = Panoramas.FindByPredicate([&](const FPanorama& P){ return P.Id == Key; });
    const bool bShowDay = Selected && bWorkspaceVisible && !bDrawing && bDaytime;
    const FString File = Selected ? Selected->File : FString();
    if (File != ActivePanorama || (bRetry && !PanoramaMaterial))
    {
        if (PanoramaMaterial) PanoramaSphere->SetMaterial(0, nullptr);
        PanoramaMaterial = nullptr;
        ActivePanorama.Reset();
    }
    if (Selected && ActivePanorama.IsEmpty())
    {
        ActivePanorama = File; // Cache failed attempts too, until reselection or pack refresh.
        auto* Base = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Homeform/Materials/M_Panorama.M_Panorama"));
        if (UTexture* Photo = Base ? FHomeformPackStore::SurfaceMap(Selected->File, true) : nullptr)
        {
            PanoramaMaterial = UMaterialInstanceDynamic::Create(Base, this);
            PanoramaMaterial->SetTextureParameterValue(TEXT("Panorama"), Photo);
            PanoramaSphere->SetMaterial(0, PanoramaMaterial);
        }
        else UE_LOG(LogTemp, Warning, TEXT("Cannot load panorama %s"), *File);
    }
    const double Yaw = D::Number(RootData, TEXT("PanoramaYaw"));
    const bool Show = bShowDay && PanoramaMaterial;
    if (Show)
    {
        PanoramaMaterial->SetScalarParameterValue(TEXT("Yaw"), Yaw);
        PanoramaMaterial->SetScalarParameterValue(TEXT("SkyOnly"), bOrbit ? 1.f : 0.f);
        PanoramaMaterial->SetScalarParameterValue(TEXT("Brightness"), PanoramaGlow * D::Number(RootData, TEXT("PanoramaBrightness"), 1));
    }
    if (DayLight.IsValid())
    {
        const bool Follow = Show && Selected->SunElevation >= 0 && Selected->SunElevation <= 90
            && D::Boolean(RootData, TEXT("PanoramaFollowSun"), true);
        // UV adds yaw. Light rays travel opposite the direction towards the sun.
        DayLight->SetActorRotation(Follow ? FRotator(-Selected->SunElevation, Selected->SunAzimuth - Yaw + 180, 0) : DefaultSunRotation);
    }
    // The 600 m drafting plane masks everything below eye level when viewed through a window.
    // In a walk, keep the support directly under the building and reveal the distant landscape.
    FVector Centre(0, 0, -6.5), Scale(600, 600, .1);
    FBox2D Bounds(ForceInit);
    if (Selected && !bOrbit && !bDrawing && FloorBounds(Bounds))
    {
        Centre = FVector(Bounds.GetCenter(), -6.5);
        Scale = FVector(Bounds.GetSize() / 100., .1);
    }
    WorkspaceGround->SetRelativeTransform(FTransform(FRotator::ZeroRotator, Centre, Scale));
    Workspace->SetActorHiddenInGame(!bWorkspaceVisible);
    PanoramaSphere->SetVisibility(Show);
    SetPhotoSky(Show);
    Backdrop->SetVisibility(!Show);
    if (auto* Mat = Cast<UMaterialInstanceDynamic>(Backdrop->GetMaterial(0)))
    {
        const bool Night = Selected && !bDrawing && !bDaytime;
        Mat->SetVectorParameterValue(TEXT("Tint"), Night ? FLinearColor(.008f,.014f,.035f) : FLinearColor(FColor::FromHex(TEXT("#e9e6df"))));
    }
}
