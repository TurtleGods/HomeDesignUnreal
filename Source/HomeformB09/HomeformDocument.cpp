#include "HomeformDocument.h"
#include "HomeformHanging.h"
#include "HAL/FileManager.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Misc/SecureHash.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "Serialization/JsonWriter.h"

namespace
{
FString WriteObject(const TSharedPtr<FJsonObject>& Object)
{
    FString Result;
    if (Object) FJsonSerializer::Serialize(Object.ToSharedRef(), TJsonWriterFactory<>::Create(&Result));
    return Result;
}
TSharedPtr<FJsonObject> ReadObject(const FString& Json)
{
    TSharedPtr<FJsonObject> Result;
    FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Json), Result);
    return Result;
}
}

double FHomeformDocument::Number(const TSharedPtr<FJsonObject>& Object, const FString& Field, double Default)
{
    double Value;
    return Object && Object->TryGetNumberField(Field, Value) ? Value : Default;
}
FString FHomeformDocument::String(const TSharedPtr<FJsonObject>& Object, const FString& Field, const FString& Default)
{
    FString Value;
    return Object && Object->TryGetStringField(Field, Value) ? Value : Default;
}
bool FHomeformDocument::Boolean(const TSharedPtr<FJsonObject>& Object, const FString& Field, bool Default)
{
    bool Value;
    return Object && Object->TryGetBoolField(Field, Value) ? Value : Default;
}
TSharedPtr<FJsonObject> FHomeformDocument::Clone(const TSharedPtr<FJsonObject>& Object) { return ReadObject(WriteObject(Object)); }
FString FHomeformDocument::Serialize() const { return WriteObject(Root); }
FString FHomeformDocument::ToString(const TSharedPtr<FJsonObject>& Object) { return WriteObject(Object); }
const TArray<TSharedPtr<FJsonValue>>& FHomeformDocument::Items() const
{
    static const TArray<TSharedPtr<FJsonValue>> Empty;
    const TArray<TSharedPtr<FJsonValue>>* Values;
    return Root && Root->TryGetArrayField(TEXT("Items"), Values) ? *Values : Empty;
}
TSharedPtr<FJsonObject> FHomeformDocument::Find(const FString& Id) const
{
    for (const auto& Value : Items())
        if (Value && Value->Type == EJson::Object && String(Value->AsObject(), TEXT("Id")) == Id) return Value->AsObject();
    return nullptr;
}
bool FHomeformDocument::Validate(const TSharedPtr<FJsonObject>& Object)
{
    const TArray<TSharedPtr<FJsonValue>>* Values;
    const TSharedPtr<FJsonObject>* Room;
    if (!Object || !Object->TryGetArrayField(TEXT("Items"), Values) || !Object->TryGetObjectField(TEXT("Room"), Room) || Values->Num() > 10000)
    { Status = TEXT("專案格式無效：缺少 Room／Items，或物件數量過多。"); return false; }
    if (Number(Object, TEXT("Version"), 1) > 1)
    { Status = TEXT("此存檔版本較新，為避免遺失資料，尚未載入。"); return false; }
    TSet<FString> Ids;
    for (const auto& Value : *Values)
    {
        if (!Value || Value->Type != EJson::Object) { Status = TEXT("物件資料無效。"); return false; }
        const auto Item = Value->AsObject();
        const FString Id = String(Item, TEXT("Id"));
        if (Id.IsEmpty() || Ids.Contains(Id)) { Status = TEXT("物件 ID 缺失或重複。"); return false; }
        Ids.Add(Id);
        for (const TCHAR* Field : { TEXT("Width"), TEXT("Depth"), TEXT("Height") })
        {
            const double Size = Number(Item, Field, 1);
            if (!FMath::IsFinite(Size) || Size <= 0 || Size > 100) { Status = TEXT("物件尺寸必須介於 0 與 100 公尺之間。"); return false; }
        }
        for (const TCHAR* Field : { TEXT("X"), TEXT("Y"), TEXT("Z"), TEXT("Rotation") })
        {
            const double Position = Number(Item, Field);
            if (!FMath::IsFinite(Position) || FMath::Abs(Position) > 10000) { Status = TEXT("物件座標無效。"); return false; }
        }
    }
    return true;
}
bool FHomeformDocument::Load(const FString& Filename)
{
    FString Json;
    if (!FFileHelper::LoadFileToString(Json, *Filename)) { Status = TEXT("無法開啟專案：") + Filename; return false; }
    return LoadJson(Json);
}
bool FHomeformDocument::LoadJson(const FString& Json)
{
    auto Parsed = ReadObject(Json);
    if (!Validate(Parsed)) return false;
    Root = Parsed;
    // Early environment packs saved the versioned folder and JPEG filename.
    FString Folder, File, PackId, PackVersion;
    if (String(Root, TEXT("Panorama")).Split(TEXT("/"), &Folder, &File)
        && Folder.Split(TEXT("@"), &PackId, &PackVersion) && File.EndsWith(TEXT(".jpg")))
        Root->SetStringField(TEXT("Panorama"), PackId / File.LeftChop(4));
    Root->RemoveField(TEXT("PanoramaHorizon"));
    for (const auto& Value : Items()) AnchorBeam(Value->AsObject());
    if (!Root->HasField(TEXT("StructuresLocked"))) Root->SetBoolField(TEXT("StructuresLocked"), true);
    UndoStates.Reset(); RedoStates.Reset(); PendingChange.Reset(); SelectedId.Reset();
    ExtraSelection.Reset();
    RefreshHanging();
    SavedState = Serialize(); Status = TEXT("已載入專案。");
    return true;
}
bool FHomeformDocument::Save(const FString& Filename)
{
    if (!Root) return false;
    const FString Directory = FPaths::GetPath(Filename);
    if (!Directory.IsEmpty()) IFileManager::Get().MakeDirectory(*Directory, true);
    const FString Temporary = Filename + TEXT(".") + FGuid::NewGuid().ToString(EGuidFormats::Digits) + TEXT(".tmp");
    const FString Json = Serialize();
    if (!FFileHelper::SaveStringToFile(Json, *Temporary, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM))
    { Status = TEXT("無法寫入專案。"); return false; }
    if (IFileManager::Get().FileExists(*Filename) && IFileManager::Get().Copy(*(Filename + TEXT(".bak")), *Filename) != COPY_OK)
    { IFileManager::Get().Delete(*Temporary); Status = TEXT("無法備份原存檔，未覆寫。"); return false; }
    if (!IFileManager::Get().Move(*Filename, *Temporary, true, false, false, true))
    { IFileManager::Get().Delete(*Temporary); Status = TEXT("無法完成存檔，原檔保留。"); return false; }
    SavedState = Json; Status = TEXT("已儲存：") + Filename;
    return true;
}
bool FHomeformDocument::IsStructure(const TSharedPtr<FJsonObject>& Item)
{
    const FString Kind = String(Item, TEXT("Kind"));
    return Kind == TEXT("wall") || Kind == TEXT("column") || Kind == TEXT("beam") || Kind == TEXT("floorzone") || Kind == TEXT("ceilingpanel")
        || Kind == TEXT("doorway") || Kind == TEXT("windowwall") || Kind == TEXT("slidingdoor");
}
bool FHomeformDocument::StructuresLocked() const { return Boolean(Root, TEXT("StructuresLocked"), true); }
bool FHomeformDocument::IsLocked(const TSharedPtr<FJsonObject>& Item) const
{ return Boolean(Item, TEXT("Locked")) || (StructuresLocked() && IsStructure(Item)); }
void FHomeformDocument::BeginChange() { if (PendingChange.IsEmpty()) PendingChange = Serialize(); }
bool FHomeformDocument::CommitChange()
{
    if (PendingChange.IsEmpty()) return false;
    RefreshHanging();
    const FString Now = Serialize();
    // While held, the state from before the hold stays pending; report only whether this edit moved anything.
    if (bHeld) { const bool bMoved = Now != HeldState; HeldState = Now; return bMoved; }
    const bool bChanged = PendingChange != Now;
    if (bChanged)
    {
        UndoStates.Add(PendingChange);
        if (UndoStates.Num() > 100) UndoStates.RemoveAt(0);
        RedoStates.Reset();
    }
    PendingChange.Reset();
    return bChanged;
}
void FHomeformDocument::BeginHold() { BeginChange(); HeldState = PendingChange; bHeld = true; }
bool FHomeformDocument::EndHold() { bHeld = false; HeldState.Reset(); return CommitChange(); }
bool FHomeformDocument::SetStructuresLocked(bool bLocked)
{
    if (!Root || bLocked == StructuresLocked()) return false;
    BeginChange(); Root->SetBoolField(TEXT("StructuresLocked"), bLocked); CommitChange();
    Status = bLocked ? TEXT("結構已凍結，可安心佈置家具。") : TEXT("已解除結構凍結，個別鎖定仍保留。"); return true;
}
bool FHomeformDocument::SetItemLocked(const FString& Id, bool bLocked)
{
    const auto Item = Find(Id); if (!Item) return false;
    BeginChange(); Item->SetBoolField(TEXT("Locked"), bLocked); return CommitChange();
}
bool FHomeformDocument::Editable(const FString& Id, TSharedPtr<FJsonObject>& Out)
{
    Out = Find(Id);
    if (!Out) { Status = TEXT("請先選取物件。"); return false; }
    if (HomeHanging::IsRail(Out) && HasHangers(Id,true)) { Status = TEXT("請先解除掛載衣物的鎖定。"); return false; }
    if (IsLocked(Out)) { Status = TEXT("此物件已凍結，請先解除鎖定。"); return false; }
    return true;
}
bool FHomeformDocument::SetNumber(const FString& Id, const FString& Field, double Value)
{
    TSharedPtr<FJsonObject> Item;
    if (!FMath::IsFinite(Value) || FMath::Abs(Value) > 10000 || !Editable(Id, Item)) return false;
    if ((Field == TEXT("Width") || Field == TEXT("Depth") || Field == TEXT("Height")) && (Value < .005 || Value > 100))
    { Status = TEXT("尺寸必須介於 0.005 與 100 公尺。"); return false; }
    return Edit(Id, [&](const TSharedPtr<FJsonObject>& Target){ Target->SetNumberField(Field, Value); });
}
bool FHomeformDocument::SetString(const FString& Id, const FString& Field, const FString& Value)
{
    TSharedPtr<FJsonObject> Item; if (!Editable(Id, Item) || Value.Len() > 1024) return false;
    BeginChange(); Item->SetStringField(Field, Value); return CommitChange();
}
bool FHomeformDocument::SetBoolean(const FString& Id, const FString& Field, bool Value)
{
    const auto Item = Find(Id); if (!Item) return false;
    // Switching a fixed light is allowed even when its geometry is locked.
    if (Field != TEXT("LightEnabled") && IsLocked(Item)) { Status = TEXT("此物件已凍結。"); return false; }
    BeginChange(); Item->SetBoolField(Field, Value); return CommitChange();
}
bool FHomeformDocument::SetOpen(const FString& Id, bool bOpen, const FString& Direction)
{
    const auto Item = Find(Id); if (!Item) return false;
    BeginChange();
    Item->SetBoolField(TEXT("Open"), bOpen);
    // Closed, it remembers which way it was opened last.
    if (bOpen && !Direction.IsEmpty()) Item->SetStringField(TEXT("OpenDirection"), Direction);
    else if (bOpen) Item->RemoveField(TEXT("OpenDirection"));
    return CommitChange();
}
bool FHomeformDocument::SetRootBoolean(const FString& Field, bool Value)
{
    if (!Root || Boolean(Root, Field, !Value) == Value) return false;
    BeginChange(); Root->SetBoolField(Field, Value); return CommitChange();
}
bool FHomeformDocument::Edit(const FString& Id, TFunctionRef<void(const TSharedPtr<FJsonObject>&)> Change)
{
    TSharedPtr<FJsonObject> Target = Root;
    if (!Root || (!Id.IsEmpty() && !Editable(Id, Target))) return false;
    const bool bAttached = Target->HasField(TEXT("HangParent"));
    const double Before = Number(Target, TEXT("Rotation"));
    const FVector OldLocation(Number(Target,TEXT("X")), Number(Target,TEXT("Z")), Number(Target,TEXT("Y")));
    BeginChange(); Change(Target);
    if (bAttached && Target->HasField(TEXT("HangParent")))
    {
        if (OldLocation != FVector(Number(Target,TEXT("X")), Number(Target,TEXT("Z")), Number(Target,TEXT("Y"))))
            HomeHanging::Detach(Target);
        else if (Number(Target,TEXT("Rotation")) != Before)
            Target->SetNumberField(TEXT("HangRotation"), FMath::UnwindRadians(Number(Target,TEXT("HangRotation")) + Number(Target,TEXT("Rotation")) - Before));
    }
    if (!Id.IsEmpty()) AnchorBeam(Target);
    return CommitChange();
}
TSharedPtr<FJsonObject> FHomeformDocument::Child(const TSharedPtr<FJsonObject>& Parent, const FString& Name, bool bCreate)
{
    const TSharedPtr<FJsonObject>* Found;
    if (!Parent) return nullptr;
    if (Parent->TryGetObjectField(Name, Found)) return *Found;
    if (!bCreate) return nullptr;
    const auto Made = MakeShared<FJsonObject>();
    Parent->SetObjectField(Name, Made);
    return Made;
}
bool FHomeformDocument::SetRootString(const FString& Field, const FString& Value)
{
    if (!Root || String(Root, Field) == Value) return false;
    BeginChange(); Root->SetStringField(Field, Value); return CommitChange();
}
TSharedPtr<FJsonObject> FHomeformDocument::Room() const
{
    const TSharedPtr<FJsonObject>* Found;
    return Root && Root->TryGetObjectField(TEXT("Room"), Found) ? *Found : nullptr;
}
bool FHomeformDocument::SetRoomNumber(const FString& Field, double Value)
{
    const auto Target = Room();
    if (!Target || !FMath::IsFinite(Value) || FMath::IsNearlyEqual(Number(Target, Field, -1e9), Value, 1e-5)) return false;
    BeginChange(); Target->SetNumberField(Field, Value); return CommitChange();
}
bool FHomeformDocument::SetRoomString(const FString& Field, const FString& Value)
{
    const auto Target = Room();
    if (!Target || String(Target, Field) == Value) return false;
    BeginChange(); Target->SetStringField(Field, Value); return CommitChange();
}
void FHomeformDocument::AnchorBeam(const TSharedPtr<FJsonObject>& Item) const
{
    if (String(Item, TEXT("Kind")) != TEXT("beam")) return;
    const double Ceiling = FMath::Max(.005, Number(Room(), TEXT("Height"), 3.3));
    const double Drop = FMath::Clamp(Number(Item, TEXT("Height"), .4), .005, Ceiling);
    Item->SetNumberField(TEXT("Height"), Drop);
    Item->SetNumberField(TEXT("Y"), Ceiling - Drop);
}

bool FHomeformDocument::SetRoomHeight(double Metres)
{
    const auto Target = Room();
    if (!Target || !FMath::IsFinite(Metres) || Metres < 1.8 || Metres > 8) return false;
    const double Old = Number(Target, TEXT("Height"), 2.8);
    if (FMath::IsNearlyEqual(Old, Metres, 1e-5)) return false;
    BeginChange();
    Target->SetNumberField(TEXT("Height"), Metres);
    for (const auto& Value : Items())
    {
        const auto Item = Value->AsObject();
        const FString Kind = String(Item, TEXT("Kind"));
        AnchorBeam(Item);
        const bool bWall = Kind == TEXT("wall") || Kind == TEXT("column") || Kind == TEXT("doorway") || Kind == TEXT("windowwall") || Kind == TEXT("slidingdoor");
        if (bWall && FMath::Abs(Number(Item, TEXT("Height")) - Old) < .005 && FMath::Abs(Number(Item, TEXT("Y"))) < .005) Item->SetNumberField(TEXT("Height"), Metres);
    }
    return CommitChange();
}
bool FHomeformDocument::SetPosition(const FString& Id, const FVector& Position)
{
    TSharedPtr<FJsonObject> Item; if (!Editable(Id, Item) || Position.ContainsNaN() || Position.GetAbsMax() > 1000000) return false;
    // Caller wraps a drag in BeginChange/CommitChange, producing one undo step.
    Item->SetNumberField(TEXT("X"), Position.X / 100);
    Item->SetNumberField(TEXT("Z"), Position.Y / 100);
    if (String(Item, TEXT("Kind")) != TEXT("beam")) Item->SetNumberField(TEXT("Y"), Position.Z / 100);
    return true;
}
FString FHomeformDocument::Add(const TSharedPtr<FJsonObject>& Source)
{
    if (!Root || !Source) return TEXT("");
    const auto Item = Clone(Source);
    AnchorBeam(Item);
    const FString Id = FGuid::NewGuid().ToString(EGuidFormats::Digits);
    Item->SetStringField(TEXT("Id"), Id);
    BeginChange();
    auto Values = Items(); Values.Add(MakeShared<FJsonValueObject>(Item)); Root->SetArrayField(TEXT("Items"), Values);
    CommitChange(); ExtraSelection.Reset(); SelectedId = Id; return Id;
}
bool FHomeformDocument::Remove(const FString& Id)
{
    return RemoveGroup({Id}, false);
}
FString FHomeformDocument::Duplicate(const FString& Id)
{
    return DuplicateGroup({Id}) ? SelectedId : FString();
}

// Validate the whole selection before starting a single undo transaction.
bool FHomeformDocument::CollectEditable(const TArray<FString>& Ids, TArray<TSharedPtr<FJsonObject>>& Out)
{
    TSet<FString> Seen;
    for (const FString& Id : Ids)
    {
        if (Seen.Contains(Id)) continue;
        TSharedPtr<FJsonObject> Item;
        if (!Editable(Id,Item)) return false;
        Seen.Add(Id);
        Out.Add(Item);
    }
    return !Out.IsEmpty();
}

bool FHomeformDocument::RotateGroup(const TArray<FString>& Ids, double Radians)
{
    TArray<TSharedPtr<FJsonObject>> Members;
    if (!FMath::IsFinite(Radians) || !CollectEditable(Ids,Members)) return false;
    FVector Pivot = FVector::ZeroVector;
    TArray<FVector> Positions;
    for (const auto& Item : Members)
    {
        const FVector P(Number(Item,TEXT("X")),Number(Item,TEXT("Z")),0);
        Positions.Add(P);
        Pivot += P;
    }
    Pivot /= Members.Num();
    for (auto& P : Positions)
    {
        P = Pivot + (P-Pivot).RotateAngleAxisRad(-Radians,FVector::UpVector);
        if (P.ContainsNaN() || P.GetAbsMax()>10000) { Status = TEXT("旋轉後的位置超出範圍。"); return false; }
    }
    BeginChange();
    for (int32 Index=0; Index<Members.Num(); ++Index)
    {
        const auto& Item = Members[Index];
        // Selected rails drive their children once at commit.
        if (Ids.Contains(String(Item,TEXT("HangParent")))) continue;
        if (Item->HasField(TEXT("HangParent"))) HomeHanging::Detach(Item);
        Item->SetNumberField(TEXT("X"),Positions[Index].X);
        Item->SetNumberField(TEXT("Z"),Positions[Index].Y);
        Item->SetNumberField(TEXT("Rotation"),FMath::UnwindRadians(Number(Item,TEXT("Rotation"))+Radians));
    }
    return CommitChange();
}

bool FHomeformDocument::DuplicateGroup(const TArray<FString>& Ids)
{
    TArray<TSharedPtr<FJsonObject>> Members;
    if (!CollectEditable(Ids,Members)) return false;
    if (Items().Num()+Members.Num()>10000) { Status = TEXT("複製後將超過物件數量上限。"); return false; }
    TMap<FString,FString> NewIds;
    TArray<FString> Copies;
    for (const auto& Item : Members)
    {
        const FString Id = FGuid::NewGuid().ToString(EGuidFormats::Digits);
        NewIds.Add(String(Item,TEXT("Id")),Id);
        Copies.Add(Id);
    }
    auto Values = Items();
    for (const auto& Item : Members)
    {
        const auto Copy = Clone(Item);
        if (!Copy) { Status = TEXT("無法複製選取物件。"); return false; }
        Copy->SetStringField(TEXT("Id"),NewIds.FindChecked(String(Item,TEXT("Id"))));
        Copy->SetStringField(TEXT("Name"),String(Item,TEXT("Name")) + TEXT(" 副本"));
        const FString Parent = String(Item,TEXT("HangParent"));
        if (const auto* NewParent = NewIds.Find(Parent))
            Copy->SetStringField(TEXT("HangParent"),*NewParent);
        else if (!Parent.IsEmpty() && Members.Num()==1)
        {
            const double Offset = Number(Item,TEXT("HangOffset"));
            Copy->SetNumberField(TEXT("HangOffset"),Offset + (Offset > .38 ? -.1 : .1));
        }
        else
        {
            if (!Parent.IsEmpty()) HomeHanging::Detach(Copy);
            for (const TCHAR* Axis : {TEXT("X"),TEXT("Z")})
            {
                const double Position = Number(Item,Axis)+.25;
                if (Position>10000) { Status = TEXT("副本位置超出範圍。"); return false; }
                Copy->SetNumberField(Axis,Position);
            }
        }
        AnchorBeam(Copy);
        Values.Add(MakeShared<FJsonValueObject>(Copy));
    }
    BeginChange();
    Root->SetArrayField(TEXT("Items"),Values);
    SelectedId = Copies[0];
    Copies.RemoveAt(0);
    ExtraSelection = MoveTemp(Copies);
    return CommitChange();
}
bool FHomeformDocument::Restore(const FString& Json)
{
    auto Parsed = ReadObject(Json); if (!Validate(Parsed)) return false;
    Root = Parsed; PendingChange.Reset(); ExtraSelection.Reset(); RefreshHanging(); if (!Find(SelectedId)) SelectedId.Reset(); return true;
}
bool FHomeformDocument::Undo()
{
    bHeld = false; CommitChange(); if (UndoStates.IsEmpty()) return false;
    const FString Previous = UndoStates.Pop(); RedoStates.Add(Serialize());
    const bool Result = Restore(Previous); Status = TEXT("已復原。"); return Result;
}
bool FHomeformDocument::Redo()
{
    if (RedoStates.IsEmpty()) return false;
    const FString Next = RedoStates.Pop(); UndoStates.Add(Serialize());
    const bool Result = Restore(Next); Status = TEXT("已重做。"); return Result;
}
bool FHomeformDocument::IsDirty() const { return Serialize() != SavedState; }

bool FHomeformCatalog::Load(const FString& Filename, FString& Error, bool bAppend)
{
    FString Json; if (!FFileHelper::LoadFileToString(Json, *Filename)) { Error = TEXT("無法讀取模型目錄。"); return false; }
    const auto Object = ReadObject(Json);
    const TArray<TSharedPtr<FJsonValue>>* Models;
    if (!Object || !Object->TryGetArrayField(TEXT("models"), Models)) { Error = TEXT("模型目錄格式無效。"); return false; }
    TArray<FHomeformCatalogEntry> Parsed;
    for (const auto& Value : *Models)
    {
        if (!Value || Value->Type != EJson::Object) continue;
        const auto Data = Value->AsObject();
        FHomeformCatalogEntry Entry;
        Entry.Id = FHomeformDocument::String(Data, TEXT("id")); Entry.Name = FHomeformDocument::String(Data, TEXT("name"));
        Entry.MeshPath = FHomeformDocument::String(Data, TEXT("mesh")); Entry.Filename = FPaths::GetCleanFilename(FHomeformDocument::String(Data, TEXT("source")));
        Entry.Pack = FHomeformDocument::String(Data, TEXT("pack")); Entry.Version = FHomeformDocument::String(Data, TEXT("version"));
        Entry.SHA1 = FHomeformDocument::String(Data, TEXT("sha1"));
        const TSharedPtr<FJsonObject>* Properties;
        Entry.Properties = Data->TryGetObjectField(TEXT("properties"), Properties) ? *Properties : MakeShared<FJsonObject>();
        const TArray<TSharedPtr<FJsonValue>>* Dimensions;
        if (Data->TryGetArrayField(TEXT("dimensions_m"), Dimensions) && Dimensions->Num() == 3)
            Entry.Size = FVector((*Dimensions)[0]->AsNumber(), (*Dimensions)[2]->AsNumber(), (*Dimensions)[1]->AsNumber()) * 100;
        if (!Entry.Id.IsEmpty() && Entry.Size.GetMin() > 0) Parsed.Add(Entry);
    }
    if (!bAppend) { Entries = MoveTemp(Parsed); return true; }
    for (const FHomeformCatalogEntry& Entry : Parsed)
    {
        Entries.RemoveAll([&Entry](const FHomeformCatalogEntry& Other) { return Other.Id == Entry.Id; });
        Entries.Add(Entry);
    }
    return true;
}
const FHomeformCatalogEntry* FHomeformCatalog::Find(const FString& Id) const
{ return Entries.FindByPredicate([&Id](const auto& Entry) { return Entry.Id == Id; }); }
const FHomeformCatalogEntry* FHomeformCatalog::Resolve(const TSharedPtr<FJsonObject>& Item, const FString& AssetDirectory) const
{
    if (const auto* Found = Find(FHomeformDocument::String(Item, TEXT("ModelId")))) return Found;
    const FString Reference = FHomeformDocument::String(Item, TEXT("AssetPath"));
    const FString Filename = FPaths::GetCleanFilename(Reference);
    if (!Filename.IsEmpty())
        if (const auto* Found = Entries.FindByPredicate([&Filename](const auto& Entry) { return Entry.Filename.Equals(Filename, ESearchCase::IgnoreCase); })) return Found;
    const FString FullPath = FPaths::IsRelative(Reference) ? FPaths::Combine(AssetDirectory, Reference) : Reference;
    TArray<uint8> Bytes;
    if (!Reference.IsEmpty() && FFileHelper::LoadFileToArray(Bytes, *FullPath))
    {
        uint8 Digest[20]; FSHA1::HashBuffer(Bytes.GetData(), Bytes.Num(), Digest);
        const FString Hash = BytesToHex(Digest, 20).ToLower();
        return Entries.FindByPredicate([&Hash](const auto& Entry) { return !Entry.SHA1.IsEmpty() && Entry.SHA1 == Hash; });
    }
    return nullptr;
}
