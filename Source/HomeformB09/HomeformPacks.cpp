#include "HomeformPacks.h"
#include "HomeformDocument.h"
#include "HomeformUpdates.h"
#include "Async/ParallelFor.h"
#include "Engine/StaticMesh.h"
#include "Engine/Texture2D.h"
#include "HAL/FileManager.h"
#include "HAL/PlatformFileManager.h"
#include "IImageWrapper.h"
#include "IImageWrapperModule.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "MeshDescription.h"
#include "Misc/Base64.h"
#include "Misc/Compression.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Misc/SecureHash.h"
#include "Modules/ModuleManager.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "StaticMeshAttributes.h"

namespace
{
const int64 MaxPackBytes = 512ll * 1024 * 1024;

TSharedPtr<FJsonObject> ParseUtf8(const uint8* Data, int64 Length)
{
    if (Length >= 3 && Data[0] == 0xEF && Data[1] == 0xBB && Data[2] == 0xBF) { Data += 3; Length -= 3; }
    const FUTF8ToTCHAR Text(reinterpret_cast<const ANSICHAR*>(Data), static_cast<int32>(Length));
    TSharedPtr<FJsonObject> Result;
    FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(FString(Text.Length(), Text.Get())), Result);
    return Result;
}

bool IsIdentifier(const FString& Value)
{
    if (Value.IsEmpty() || Value.Len() > 80 || !(FChar::IsLower(Value[0]) || FChar::IsDigit(Value[0]))) return false;
    for (const TCHAR Character : Value)
        if (!(Character >= 'a' && Character <= 'z') && !FChar::IsDigit(Character) && Character != '.' && Character != '_' && Character != '-') return false;
    return true;
}

bool IsVersion(const FString& Value)
{
    FString Core = Value, Suffix;
    Value.Split(TEXT("-"), &Core, &Suffix);
    TArray<FString> Numbers;
    Core.ParseIntoArray(Numbers, TEXT("."), false);
    if (Numbers.Num() != 3) return false;
    for (const FString& Number : Numbers) if (Number.IsEmpty() || !Number.IsNumeric() || Number.Contains(TEXT("-"))) return false;
    return true;
}

// Rejects absolute paths, drive letters and any way of leaving the pack folder.
bool IsSafePath(const FString& Value)
{
    if (Value.IsEmpty() || Value.Contains(TEXT("\\")) || Value.Contains(TEXT(":")) || Value.StartsWith(TEXT("/"))) return false;
    TArray<FString> Segments;
    Value.ParseIntoArray(Segments, TEXT("/"), false);
    for (const FString& Segment : Segments)
    {
        if (Segment.IsEmpty() || Segment == TEXT(".") || Segment == TEXT("..") || Segment.EndsWith(TEXT(".")) || Segment.EndsWith(TEXT(" "))) return false;
        for (const TCHAR Character : Segment) if (Character < 32 || FString(TEXT("<>\"|?*")).Contains(FString::Chr(Character))) return false;
    }
    return true;
}

bool IsAllowedFile(const FString& Name)
{
    const FString Extension = FPaths::GetExtension(Name).ToLower();
    for (const TCHAR* Allowed : { TEXT("json"), TEXT("glb"), TEXT("png"), TEXT("jpg"), TEXT("jpeg"), TEXT("webp"), TEXT("txt"), TEXT("md"), TEXT("pak") })
        if (Extension == Allowed) return true;
    return false;
}

bool ReadManifest(const TSharedPtr<FJsonObject>& Object, FHomeformPack& Pack, FString& Error)
{
    using D = FHomeformDocument;
    const TArray<TSharedPtr<FJsonValue>>* Models = nullptr;
    Pack.Id = D::String(Object, TEXT("id")); Pack.Version = D::String(Object, TEXT("version")); Pack.Name = D::String(Object, TEXT("name"));
    if (!Object || D::String(Object, TEXT("format")) != TEXT("homeform-model-pack-v1") || !IsIdentifier(Pack.Id) || !IsVersion(Pack.Version)
        || Pack.Name.TrimStartAndEnd().IsEmpty() || Pack.Name.Len() > 200 || !Object->TryGetArrayField(TEXT("models"), Models)
        || Models->Num() == 0 || Models->Num() > 2000)
    { Error = TEXT("不是支援的 Homeform 模型套件，或缺少名稱、ID、版本與物件清單。"); return false; }
    TSet<FString> Ids;
    Pack.Models.Reset();
    for (const auto& Value : *Models)
    {
        const auto Data = Value && Value->Type == EJson::Object ? Value->AsObject() : nullptr;
        FHomeformPackModel Model;
        Model.Id = D::String(Data, TEXT("id")); Model.Name = D::String(Data, TEXT("name")); Model.File = D::String(Data, TEXT("file"));
        const TArray<TSharedPtr<FJsonValue>>* Dimensions = nullptr;
        bool bValid = Data && IsIdentifier(Model.Id) && !Ids.Contains(Model.Id) && !Model.Name.TrimStartAndEnd().IsEmpty() && Model.Name.Len() <= 200
            && IsSafePath(Model.File) && Model.File.EndsWith(TEXT(".glb"), ESearchCase::IgnoreCase)
            && Data->TryGetArrayField(TEXT("dimensions_m"), Dimensions) && Dimensions->Num() == 3;
        if (bValid)
        {
            const double Width = (*Dimensions)[0]->AsNumber(), Height = (*Dimensions)[1]->AsNumber(), Depth = (*Dimensions)[2]->AsNumber();
            for (const double Side : { Width, Height, Depth }) bValid &= FMath::IsFinite(Side) && Side >= .001 && Side <= 30;
            bValid &= Height <= 8;
            Model.Size = FVector(Width, Depth, Height) * 100;
        }
        if (!bValid) { Error = TEXT("套件的物件 ID、檔案或尺寸資料無效。"); return false; }
        const TSharedPtr<FJsonObject>* Properties = nullptr;
        Model.Properties = Data->TryGetObjectField(TEXT("properties"), Properties) ? *Properties : MakeShared<FJsonObject>();
        Ids.Add(Model.Id);
        Pack.Models.Add(Model);
    }
    return true;
}

bool IsGlb(const TArray<uint8>& Bytes)
{
    if (Bytes.Num() < 20) return false;
    uint32 Header[5];
    FMemory::Memcpy(Header, Bytes.GetData(), sizeof(Header));
    return Header[0] == 0x46546C67 && Header[1] == 2 && Header[2] == static_cast<uint32>(Bytes.Num()) && Header[4] == 0x4E4F534A && Header[3] <= static_cast<uint32>(Bytes.Num() - 20);
}

// ---- Minimal ZIP reader: stored and deflated entries, no ZIP64, no encryption ----
struct FZipEntry { FString Name; uint16 Method = 0; uint32 Packed = 0, Size = 0, Offset = 0; };

template <typename T> T ReadLE(const TArray<uint8>& Bytes, int64 Offset)
{ T Value = 0; FMemory::Memcpy(&Value, Bytes.GetData() + Offset, sizeof(T)); return Value; }

bool ReadZipDirectory(const TArray<uint8>& Zip, TArray<FZipEntry>& Entries, FString& Error)
{
    int64 End = -1;
    for (int64 Offset = static_cast<int64>(Zip.Num()) - 22; Offset >= 0 && Offset >= static_cast<int64>(Zip.Num()) - 22 - 65535; --Offset)
        if (ReadLE<uint32>(Zip, Offset) == 0x06054B50) { End = Offset; break; }
    if (End < 0) { Error = TEXT("不是有效的 ZIP 檔案。"); return false; }
    const int32 Count = ReadLE<uint16>(Zip, End + 10);
    int64 Offset = ReadLE<uint32>(Zip, End + 16);
    if (Count > 5000) { Error = TEXT("套件的檔案數量過多。"); return false; }
    for (int32 Index = 0; Index < Count; ++Index)
    {
        if (Offset + 46 > Zip.Num() || ReadLE<uint32>(Zip, Offset) != 0x02014B50) { Error = TEXT("ZIP 目錄損毀。"); return false; }
        FZipEntry Entry;
        const uint16 Flags = ReadLE<uint16>(Zip, Offset + 8);
        Entry.Method = ReadLE<uint16>(Zip, Offset + 10);
        Entry.Packed = ReadLE<uint32>(Zip, Offset + 20); Entry.Size = ReadLE<uint32>(Zip, Offset + 24);
        const int32 NameLength = ReadLE<uint16>(Zip, Offset + 28), ExtraLength = ReadLE<uint16>(Zip, Offset + 30), CommentLength = ReadLE<uint16>(Zip, Offset + 32);
        const uint32 Attributes = ReadLE<uint32>(Zip, Offset + 38);
        Entry.Offset = ReadLE<uint32>(Zip, Offset + 42);
        if (Offset + 46 + NameLength > Zip.Num()) { Error = TEXT("ZIP 目錄損毀。"); return false; }
        const FUTF8ToTCHAR Name(reinterpret_cast<const ANSICHAR*>(Zip.GetData() + Offset + 46), NameLength);
        Entry.Name = FString(Name.Length(), Name.Get());
        if ((Flags & 1) || Entry.Packed == 0xFFFFFFFF || Entry.Size == 0xFFFFFFFF || Entry.Offset == 0xFFFFFFFF) { Error = TEXT("不支援加密或 ZIP64 套件。"); return false; }
        if (((Attributes >> 16) & 0xF000) == 0xA000) { Error = TEXT("套件不能包含符號連結。"); return false; }
        Entries.Add(Entry);
        Offset += 46 + NameLength + ExtraLength + CommentLength;
    }
    return true;
}

bool ReadZipEntry(const TArray<uint8>& Zip, const FZipEntry& Entry, TArray<uint8>& Out)
{
    if (static_cast<int64>(Entry.Offset) + 30 > Zip.Num() || ReadLE<uint32>(Zip, Entry.Offset) != 0x04034B50) return false;
    const int64 Data = static_cast<int64>(Entry.Offset) + 30 + ReadLE<uint16>(Zip, Entry.Offset + 26) + ReadLE<uint16>(Zip, Entry.Offset + 28);
    if (Data + Entry.Packed > Zip.Num()) return false;
    Out.SetNumUninitialized(Entry.Size);
    if (Entry.Method == 0) { if (Entry.Packed != Entry.Size) return false; FMemory::Memcpy(Out.GetData(), Zip.GetData() + Data, Entry.Size); return true; }
    // Negative window bits select a raw deflate stream, which is what ZIP stores.
    return Entry.Method == 8 && (Entry.Size == 0 || FCompression::UncompressMemory(NAME_Zlib, Out.GetData(), Entry.Size, Zip.GetData() + Data, Entry.Packed, COMPRESS_NoFlags, static_cast<uintptr_t>(-15)));
}

bool WriteFile(const FString& Filename, const TArray<uint8>& Bytes)
{
    IFileManager::Get().MakeDirectory(*FPaths::GetPath(Filename), true);
    return FFileHelper::SaveArrayToFile(Bytes, *Filename);
}
}

FString FHomeformPackStore::Sha1(const FString& Filename)
{
    static TMap<FString, FString> Cache;
    const FString Key = FPaths::ConvertRelativePathToFull(Filename) + TEXT("|") + FString::Printf(TEXT("%lld|%lld"), IFileManager::Get().FileSize(*Filename), IFileManager::Get().GetTimeStamp(*Filename).GetTicks());
    if (const FString* Found = Cache.Find(Key)) return *Found;
    TArray<uint8> Bytes;
    if (!FFileHelper::LoadFileToArray(Bytes, *Filename)) return TEXT("");
    uint8 Digest[20];
    FSHA1::HashBuffer(Bytes.GetData(), Bytes.Num(), Digest);
    return Cache.Add(Key, BytesToHex(Digest, 20).ToLower());
}

int32 FHomeformPackStore::CompareVersions(const FString& Left, const FString& Right)
{
    auto Split = [](const FString& Value, TArray<int64>& Numbers, FString& Suffix)
    {
        FString Core = Value;
        Value.Split(TEXT("-"), &Core, &Suffix);
        TArray<FString> Parts;
        Core.ParseIntoArray(Parts, TEXT("."), false);
        for (const FString& Part : Parts) Numbers.Add(FCString::Atoi64(*Part));
        while (Numbers.Num() < 3) Numbers.Add(0);
    };
    TArray<int64> A, B; FString SuffixA, SuffixB;
    Split(Left, A, SuffixA); Split(Right, B, SuffixB);
    for (int32 Index = 0; Index < 3; ++Index) if (A[Index] != B[Index]) return A[Index] < B[Index] ? -1 : 1;
    // A release outranks its own pre-releases.
    if (SuffixA.IsEmpty() != SuffixB.IsEmpty()) return SuffixA.IsEmpty() ? 1 : -1;
    return SuffixA.Compare(SuffixB, ESearchCase::CaseSensitive);
}

TArray<FHomeformPack> FHomeformPackStore::List() const
{
    TArray<FHomeformPack> Result;
    TArray<FString> Folders;
    IFileManager::Get().FindFiles(Folders, *(Root / TEXT("*")), false, true);
    Folders.Sort();
    for (const FString& Folder : Folders)
    {
        if (Folder.StartsWith(TEXT("."))) continue;
        TArray<FString> Versions;
        IFileManager::Get().FindFiles(Versions, *(Root / Folder / TEXT("*")), false, true);
        Versions.Sort();
        for (const FString& Version : Versions)
        {
            TArray<uint8> Bytes;
            FHomeformPack Pack; FString Error;
            const FString Directory = Root / Folder / Version;
            if (FFileHelper::LoadFileToArray(Bytes, *(Directory / TEXT("catalog.json"))) && ReadManifest(ParseUtf8(Bytes.GetData(), Bytes.Num()), Pack, Error))
            { Pack.Directory = Directory; Result.Add(Pack); }
        }
    }
    return Result;
}

TArray<FHomeformPack> FHomeformPackStore::Latest() const
{
    TArray<FHomeformPack> Result;
    for (const FHomeformPack& Pack : List())
    {
        FHomeformPack* Existing = Result.FindByPredicate([&Pack](const FHomeformPack& Other) { return Other.Id == Pack.Id; });
        if (!Existing) Result.Add(Pack);
        else if (CompareVersions(Pack.Version, Existing->Version) > 0) *Existing = Pack;
    }
    Result.Sort([](const FHomeformPack& A, const FHomeformPack& B) { return A.Name < B.Name; });
    return Result;
}

FString FHomeformPack::Summary() const
{
    if (EnvironmentCount) return FString::Printf(TEXT("%s %s · %d 款環景"), *Name, *Version, EnvironmentCount);
    return FString::Printf(TEXT("%s %s · %d %s"), *Name, *Version, MaterialCount ? MaterialCount : Models.Num(),
        MaterialCount ? TEXT("款材質") : TEXT("個物件"));
}

static bool ReadSurfacePack(const TSharedPtr<FJsonObject>& Manifest, TMap<FString, TArray<uint8>>& Files, FHomeformPack& Pack, bool bInspectOnly)
{
    using D = FHomeformDocument;
    Pack.Id = D::String(Manifest, TEXT("Id"));
    Pack.Version = D::String(Manifest, TEXT("Version"));
    Pack.Name = D::String(Manifest, TEXT("Name"));
    const TArray<TSharedPtr<FJsonValue>>* Entries = nullptr;
    if (!IsIdentifier(Pack.Id) || !IsVersion(Pack.Version) || !IsIdentifier(Pack.Version) || Pack.Name.IsEmpty()
        || !Manifest->TryGetArrayField(TEXT("Materials"), Entries) || Entries->IsEmpty() || Entries->Num() > 100) return false;
    TSet<FString> Ids, Used;
    TMap<FString, TArray<uint8>> Thumbnails;
    auto& Module = FModuleManager::LoadModuleChecked<IImageWrapperModule>(TEXT("ImageWrapper"));
    for (const auto& Value : *Entries)
    {
        if (Value->Type != EJson::Object) return false;
        const auto Item = Value->AsObject();
        const FString Id = D::String(Item, TEXT("Id"));
        if (!IsIdentifier(Id) || Ids.Contains(Id) || D::String(Item, TEXT("Name")).IsEmpty()) return false;
        Ids.Add(Id);
        const auto Hashes = D::Child(Item, TEXT("Sha256"));
        if (!Hashes) return false;
        for (const TCHAR* Kind : { TEXT("Color"), TEXT("Normal"), TEXT("Roughness") })
        {
            const FString File = D::String(Item, Kind);
            const auto* Bytes = Files.Find(File);
            if (!Bytes || Bytes->IsEmpty() || File.Contains(TEXT("/")) || !IsSafePath(File)
                || !(File.EndsWith(TEXT(".jpg")) || File.EndsWith(TEXT(".jpeg")) || File.EndsWith(TEXT(".png")))) return false;
            if (FHomeformUpdates::Sha256(Bytes->GetData(), Bytes->Num()) != D::String(Hashes, *File).ToLower()) return false;
            if (Used.Contains(File)) continue;
            Used.Add(File);
            const EImageFormat Format = Module.DetectImageFormat(Bytes->GetData(), Bytes->Num());
            if (Format != EImageFormat::JPEG && Format != EImageFormat::PNG) return false;
            auto Image = Module.CreateImageWrapper(Format);
            TArray64<uint8> Raw;
            if (!Image || !Image->SetCompressed(Bytes->GetData(), Bytes->Num()) || Image->GetWidth() > 4096 || Image->GetHeight() > 4096
                || Image->GetWidth() < 1 || Image->GetHeight() < 1) return false;
            if (bInspectOnly) continue;
            if (!Image->GetRaw(ERGBFormat::BGRA, 8, Raw)) return false;
            if (FCString::Strcmp(Kind, TEXT("Color")) == 0)
            {
                // Cache a small BGRA swatch without keeping the source texture resident.
                auto& Thumb = Thumbnails.Add(File + TEXT(".thumb"));
                Thumb.SetNumUninitialized(64 * 64 * 4);
                const int32 W = Image->GetWidth(), H = Image->GetHeight();
                for (int32 Y = 0; Y < 64; ++Y)
                    for (int32 X = 0; X < 64; ++X)
                    {
                        const int32 Pixel = ((2 * Y + 1) * H / 128) * W + (2 * X + 1) * W / 128;
                        FMemory::Memcpy(Thumb.GetData() + (Y * 64 + X) * 4, Raw.GetData() + Pixel * 4, 4);
                    }
            }
        }
    }
    for (const auto& Pair : Files)
        if (Pair.Key != TEXT("catalog.json") && Pair.Key != TEXT("LICENSE.txt") && Pair.Key != TEXT("README.md") && !Used.Contains(Pair.Key)) return false;
    Files.Append(MoveTemp(Thumbnails));
    Pack.MaterialCount = Ids.Num();
    return true;
}

static bool ReadEnvironmentPack(const TSharedPtr<FJsonObject>& Manifest, const TMap<FString,TArray<uint8>>& Files, FHomeformPack& Pack)
{
    using D = FHomeformDocument;
    Pack.Id = D::String(Manifest, TEXT("id"));
    Pack.Name = D::String(Manifest, TEXT("name"));
    Pack.Version = D::String(Manifest, TEXT("version"));
    const TArray<TSharedPtr<FJsonValue>>* Entries = nullptr;
    if (!IsIdentifier(Pack.Id) || Pack.Name.IsEmpty() || !IsIdentifier(Pack.Version) || !IsVersion(Pack.Version)
        || !Manifest->TryGetArrayField(TEXT("environments"), Entries) || Entries->IsEmpty() || Entries->Num()>32
        || Files.Num()!=Entries->Num()+1) return false;
    auto& Images = FModuleManager::LoadModuleChecked<IImageWrapperModule>(TEXT("ImageWrapper"));
    TSet<FString> Used;
    for (const auto& Value : *Entries)
    {
        if (Value->Type!=EJson::Object) return false;
        auto Item=Value->AsObject();
        const FString Id=D::String(Item,TEXT("id")), File=D::String(Item,TEXT("file"));
        const auto* Bytes=Files.Find(File);
        if (!IsIdentifier(Id) || Used.Contains(Id) || D::String(Item,TEXT("name")).IsEmpty()
            || File!=Id+TEXT(".jpg") || !Bytes || Bytes->IsEmpty()
            || FHomeformUpdates::Sha256(Bytes->GetData(),Bytes->Num())!=D::String(Item,TEXT("sha256"))) return false;
        auto Image=Images.CreateImageWrapper(EImageFormat::JPEG);
        TArray64<uint8> Pixels;
        if (!Image->SetCompressed(Bytes->GetData(),Bytes->Num()) || Image->GetWidth()>8192
            || Image->GetHeight()<1 || Image->GetWidth()!=2*Image->GetHeight()
            || !Image->GetRaw(ERGBFormat::BGRA,8,Pixels)) return false;
        Used.Add(Id);
    }
    Pack.EnvironmentCount=Used.Num();
    return true;
}

bool FHomeformPackStore::Install(const FString& Path, FHomeformPack& Out, FString& Error, bool bInspectOnly, const FString& Expected) const
{
    Out = FHomeformPack();
    // name inside the pack -> bytes; filled from a ZIP or from an unpacked folder.
    TMap<FString, TArray<uint8>> Files;
    if (Path.EndsWith(TEXT(".zip"), ESearchCase::IgnoreCase))
    {
        if (IFileManager::Get().FileSize(*Path) > MaxPackBytes) { Error = TEXT("套件不能超過 512 MiB。"); return false; }
        TArray<uint8> Zip;
        TArray<FZipEntry> Entries;
        if (!FFileHelper::LoadFileToArray(Zip, *Path)) { Error = TEXT("無法讀取套件檔案。"); return false; }
        if (!ReadZipDirectory(Zip, Entries, Error)) return false;
        FString Prefix; int32 Catalogs = 0; int64 Total = 0;
        for (const FZipEntry& Entry : Entries)
        {
            if (Entry.Name.EndsWith(TEXT("/"))) continue;
            if (!IsSafePath(Entry.Name)) { Error = TEXT("套件內含不安全的檔案路徑。"); return false; }
            Total += Entry.Size;
            if (!IsAllowedFile(Entry.Name) || Total > MaxPackBytes) { Error = TEXT("套件包含不支援的檔案，或解壓後超過 512 MiB。"); return false; }
            if (Entry.Name == TEXT("catalog.json") || Entry.Name.EndsWith(TEXT("/catalog.json"))) { ++Catalogs; Prefix = Entry.Name.LeftChop(12); }
        }
        if (Catalogs != 1) { Error = TEXT("套件必須包含一份 catalog.json 清單。"); return false; }
        for (const FZipEntry& Entry : Entries)
        {
            if (Entry.Name.EndsWith(TEXT("/"))) continue;
            // (StartsWith is false for an empty prefix, which is a catalogue at the top of the ZIP.)
            if (!Prefix.IsEmpty() && !Entry.Name.StartsWith(Prefix, ESearchCase::CaseSensitive)) { Error = TEXT("套件內含清單資料夾以外的檔案。"); return false; }
            TArray<uint8> Bytes;
            if (!ReadZipEntry(Zip, Entry, Bytes)) { Error = TEXT("套件檔案不完整：") + Entry.Name; return false; }
            const FString Relative = Entry.Name.RightChop(Prefix.Len());
            if (Files.Contains(Relative)) { Error = TEXT("套件有重複檔名。"); return false; }
            Files.Add(Relative, MoveTemp(Bytes));
        }
    }
    else
    {
        const FString Folder = FPaths::GetCleanFilename(Path) == TEXT("catalog.json") ? FPaths::GetPath(Path) : Path;
        TArray<uint8> Bytes;
        if (!FFileHelper::LoadFileToArray(Bytes, *(Folder / TEXT("catalog.json")))) { Error = TEXT("找不到 catalog.json。請選擇套件 ZIP 或套件資料夾內的 catalog.json。"); return false; }
        FHomeformPack Listed;
        if (!ReadManifest(ParseUtf8(Bytes.GetData(), Bytes.Num()), Listed, Error)) return false;
        Files.Add(TEXT("catalog.json"), MoveTemp(Bytes));
        for (const FHomeformPackModel& Model : Listed.Models)
        {
            TArray<uint8> Glb;
            if (!FFileHelper::LoadFileToArray(Glb, *(Folder / Model.File))) { Error = TEXT("套件缺少模型：") + Model.File; return false; }
            Files.Add(Model.File, MoveTemp(Glb));
        }
        // prepared.pak and prepared.json carry the pack's models already converted for the packaged application.
        for (const TCHAR* Note : { TEXT("README.md"), TEXT("LICENSE.txt"), TEXT("RELEASE-NOTES.md"), TEXT("prepared.pak"), TEXT("prepared.json") })
        {
            TArray<uint8> Text;
            if (FFileHelper::LoadFileToArray(Text, *(Folder / Note), FILEREAD_Silent)) Files.Add(Note, MoveTemp(Text));
        }
    }
    const TArray<uint8>* Catalog = Files.Find(TEXT("catalog.json"));
    if (!Catalog || Catalog->Num() > 1024 * 1024) { Error = TEXT("套件清單無效。"); return false; }
    const auto Manifest = ParseUtf8(Catalog->GetData(), Catalog->Num());
    const bool bMaterial = Manifest && FHomeformDocument::String(Manifest, TEXT("Format")) == TEXT("homeform-material-pack-v1");
    const bool bEnvironment = Manifest && FHomeformDocument::String(Manifest,TEXT("format"))==TEXT("homeform-environment-pack-v1");
    if (bEnvironment)
    {
        if (!ReadEnvironmentPack(Manifest,Files,Out)) { Error=TEXT("環境套件需要 2:1 JPG 環景與正確的 SHA-256。"); return false; }
    }
    else if (bMaterial)
    {
        if (!ReadSurfacePack(Manifest, Files, Out, bInspectOnly)) { Error = TEXT("材質包清單、貼圖或 SHA-256 驗證失敗。"); return false; }
    }
    else if (!ReadManifest(Manifest, Out, Error)) return false;
    const FString Identity = FString(bEnvironment ? TEXT("environments:") : bMaterial ? TEXT("materials:") : TEXT("models:")) + Out.Id + TEXT("@") + Out.Version;
    if (!Expected.IsEmpty() && Expected != Identity) { Error = TEXT("套件與所選更新不符。"); return false; }
    for (const FHomeformPackModel& Model : Out.Models)
    {
        const TArray<uint8>* Glb = Files.Find(Model.File);
        if (!Glb) { Error = TEXT("套件缺少模型：") + Model.File; return false; }
        if (!IsGlb(*Glb)) { Error = TEXT("不是有效的 GLB 模型：") + Model.Name; return false; }
    }
    Out.Directory = bEnvironment ? EnvironmentRoot() / (Out.Id + TEXT("@") + Out.Version) : bMaterial ? SurfaceRoot() / (Out.Id + TEXT("@") + Out.Version) : Root / Out.Id / Out.Version;
    // An installed version is immutable; installing it again is a no-op.
    if (bInspectOnly) return true;
    if (IFileManager::Get().DirectoryExists(*Out.Directory))
    {
        if (!bMaterial && !bEnvironment) return true;
        TArray<uint8> Existing;
        if (FFileHelper::LoadFileToArray(Existing, *(Out.Directory / TEXT("catalog.json"))) && Existing == Files.FindChecked(TEXT("catalog.json"))) return true;
        Error = TEXT("相同版本已有不同的套件內容，請使用新版本。");
        return false;
    }
    const FString Staging = Root / (TEXT(".install-") + FGuid::NewGuid().ToString(EGuidFormats::Digits));
    bool bWritten = true;
    for (const auto& File : Files) bWritten &= WriteFile(Staging / File.Key, File.Value);
    IFileManager::Get().MakeDirectory(*FPaths::GetPath(Out.Directory), true);
    if (!bWritten || !IFileManager::Get().Move(*Out.Directory, *Staging))
    {
        IFileManager::Get().DeleteDirectory(*Staging, false, true);
        Error = TEXT("無法寫入套件安裝位置：") + Root;
        return false;
    }
    return true;
}

bool FHomeformPackStore::Remove(const FString& Id, FString& Error) const
{
    if (!IsIdentifier(Id)) { Error = TEXT("套件 ID 無效。"); return false; }
    const FString Folder = Root / Id;
    if (IFileManager::Get().DirectoryExists(*Folder) && !IFileManager::Get().DeleteDirectory(*Folder, false, true)) { Error = TEXT("無法移除套件：") + Folder; return false; }
    return true;
}

// ---- GLB to static mesh ----
namespace
{
struct FGlbMatrix
{
    double M[16] = { 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1 };
    FGlbMatrix operator*(const FGlbMatrix& B) const
    {
        FGlbMatrix Out;
        for (int32 Col = 0; Col < 4; ++Col) for (int32 Row = 0; Row < 4; ++Row)
        {
            double Sum = 0;
            for (int32 K = 0; K < 4; ++K) Sum += M[K * 4 + Row] * B.M[Col * 4 + K];
            Out.M[Col * 4 + Row] = Sum;
        }
        return Out;
    }
    FVector Point(const FVector& P) const
    { return FVector(M[0] * P.X + M[4] * P.Y + M[8] * P.Z + M[12], M[1] * P.X + M[5] * P.Y + M[9] * P.Z + M[13], M[2] * P.X + M[6] * P.Y + M[10] * P.Z + M[14]); }
    double Determinant() const
    { return M[0] * (M[5] * M[10] - M[9] * M[6]) - M[4] * (M[1] * M[10] - M[9] * M[2]) + M[8] * (M[1] * M[6] - M[5] * M[2]); }
    // Inverse-transpose of the upper 3x3, so normals stay perpendicular under non-uniform scale.
    FVector Normal(const FVector& N) const
    {
        const double a = M[0], b = M[4], c = M[8], d = M[1], e = M[5], f = M[9], g = M[2], h = M[6], i = M[10];
        const double Cof[9] = { e*i - f*h, f*g - d*i, d*h - e*g, c*h - b*i, a*i - c*g, b*g - a*h, b*f - c*e, c*d - a*f, a*e - b*d };
        const double Sign = Determinant() >= 0 ? 1 : -1;
        return (FVector(Cof[0] * N.X + Cof[1] * N.Y + Cof[2] * N.Z, Cof[3] * N.X + Cof[4] * N.Y + Cof[5] * N.Z, Cof[6] * N.X + Cof[7] * N.Y + Cof[8] * N.Z) * Sign).GetSafeNormal();
    }
};

struct FGlbPart
{
    TArray<FVector> Positions, Normals;
    TArray<FVector2f> UVs;
    TArray<uint32> Indices;
    int32 Material = 0;
    bool bMirrored = false;
};

struct FGlbFile
{
    TSharedPtr<FJsonObject> Document;
    const uint8* Binary = nullptr;
    int64 BinarySize = 0;

    const TArray<TSharedPtr<FJsonValue>>& Array(const TCHAR* Field) const
    {
        static const TArray<TSharedPtr<FJsonValue>> Empty;
        const TArray<TSharedPtr<FJsonValue>>* Values = nullptr;
        return Document->TryGetArrayField(Field, Values) ? *Values : Empty;
    }
    TSharedPtr<FJsonObject> Object(const TCHAR* Field, int32 Index) const
    {
        const auto& Values = Array(Field);
        return Values.IsValidIndex(Index) && Values[Index]->Type == EJson::Object ? Values[Index]->AsObject() : nullptr;
    }
    bool View(int32 Index, const uint8*& Data, int64& Length, int32& Stride) const
    {
        const auto Info = Object(TEXT("bufferViews"), Index);
        if (!Info) return false;
        const int64 Offset = static_cast<int64>(FHomeformDocument::Number(Info, TEXT("byteOffset")));
        Length = static_cast<int64>(FHomeformDocument::Number(Info, TEXT("byteLength")));
        Stride = static_cast<int32>(FHomeformDocument::Number(Info, TEXT("byteStride")));
        if (Offset < 0 || Length < 0 || Offset + Length > BinarySize) return false;
        Data = Binary + Offset;
        return true;
    }
    // Reads any accessor as rows of doubles; integer data marked normalized becomes 0..1.
    bool Accessor(int32 Index, int32 Components, TArray<double>& Out, int32& Count) const
    {
        const auto Info = Object(TEXT("accessors"), Index);
        if (!Info || Info->HasField(TEXT("sparse"))) return false;
        const int32 Type = static_cast<int32>(FHomeformDocument::Number(Info, TEXT("componentType")));
        const FString Shape = FHomeformDocument::String(Info, TEXT("type"));
        const int32 Width = Shape == TEXT("SCALAR") ? 1 : Shape == TEXT("VEC2") ? 2 : Shape == TEXT("VEC3") ? 3 : Shape == TEXT("VEC4") ? 4 : 0;
        const int32 Bytes = Type == 5120 || Type == 5121 ? 1 : Type == 5122 || Type == 5123 ? 2 : Type == 5125 || Type == 5126 ? 4 : 0;
        Count = static_cast<int32>(FHomeformDocument::Number(Info, TEXT("count")));
        const uint8* Data = nullptr; int64 Length = 0; int32 Stride = 0;
        if (Width < Components || Bytes == 0 || Count < 0 || Count > 20000000 || !View(static_cast<int32>(FHomeformDocument::Number(Info, TEXT("bufferView"), -1)), Data, Length, Stride)) return false;
        if (Stride == 0) Stride = Width * Bytes;
        const int64 Start = static_cast<int64>(FHomeformDocument::Number(Info, TEXT("byteOffset")));
        if (Count > 0 && Start + static_cast<int64>(Stride) * (Count - 1) + Width * Bytes > Length) return false;
        const bool bNormalized = FHomeformDocument::Boolean(Info, TEXT("normalized"));
        Out.SetNumUninitialized(Count * Components);
        for (int32 Row = 0; Row < Count; ++Row)
            for (int32 Column = 0; Column < Components; ++Column)
            {
                const uint8* Source = Data + Start + static_cast<int64>(Stride) * Row + Column * Bytes;
                double Value = 0, Scale = 1;
                switch (Type)
                {
                case 5120: { int8 V; FMemory::Memcpy(&V, Source, 1); Value = V; Scale = 127; break; }
                case 5121: { uint8 V; FMemory::Memcpy(&V, Source, 1); Value = V; Scale = 255; break; }
                case 5122: { int16 V; FMemory::Memcpy(&V, Source, 2); Value = V; Scale = 32767; break; }
                case 5123: { uint16 V; FMemory::Memcpy(&V, Source, 2); Value = V; Scale = 65535; break; }
                case 5125: { uint32 V; FMemory::Memcpy(&V, Source, 4); Value = V; break; }
                default: { float V; FMemory::Memcpy(&V, Source, 4); Value = V; break; }
                }
                Out[Row * Components + Column] = bNormalized && Type != 5126 && Type != 5125 ? Value / Scale : Value;
            }
        return true;
    }
    static FGlbMatrix Local(const TSharedPtr<FJsonObject>& Node)
    {
        FGlbMatrix Out;
        auto Numbers = [&Node](const TCHAR* Field, int32 Count, const double* Defaults, double* Values)
        {
            const TArray<TSharedPtr<FJsonValue>>* Found = nullptr;
            const bool bHas = Node->TryGetArrayField(Field, Found) && Found->Num() == Count;
            for (int32 Index = 0; Index < Count; ++Index) Values[Index] = bHas ? (*Found)[Index]->AsNumber() : Defaults[Index];
            return bHas;
        };
        if (Numbers(TEXT("matrix"), 16, Out.M, Out.M)) return Out;
        const double NoRotation[4] = { 0, 0, 0, 1 }, One[3] = { 1, 1, 1 }, Zero[3] = { 0, 0, 0 };
        double R[4], S[3], T[3];
        Numbers(TEXT("rotation"), 4, NoRotation, R); Numbers(TEXT("scale"), 3, One, S); Numbers(TEXT("translation"), 3, Zero, T);
        const double x = R[0], y = R[1], z = R[2], w = R[3];
        const double Values[16] = { (1 - 2 * (y*y + z*z)) * S[0], 2 * (x*y + z*w) * S[0], 2 * (x*z - y*w) * S[0], 0,
            2 * (x*y - z*w) * S[1], (1 - 2 * (x*x + z*z)) * S[1], 2 * (y*z + x*w) * S[1], 0,
            2 * (x*z + y*w) * S[2], 2 * (y*z - x*w) * S[2], (1 - 2 * (x*x + y*y)) * S[2], 0, T[0], T[1], T[2], 1 };
        FMemory::Memcpy(Out.M, Values, sizeof(Values));
        return Out;
    }
    bool Visit(int32 Index, const FGlbMatrix& Parent, TArray<FGlbPart>& Parts, int32 Depth) const
    {
        const auto Node = Object(TEXT("nodes"), Index);
        if (!Node || Depth > 64) return false;
        const FGlbMatrix World = Parent * Local(Node);
        if (const auto Mesh = Object(TEXT("meshes"), static_cast<int32>(FHomeformDocument::Number(Node, TEXT("mesh"), -1))))
        {
            const TArray<TSharedPtr<FJsonValue>>* Primitives = nullptr;
            if (Mesh->TryGetArrayField(TEXT("primitives"), Primitives))
                for (const auto& Value : *Primitives)
                {
                    const auto Primitive = Value->AsObject();
                    const TSharedPtr<FJsonObject>* Attributes = nullptr;
                    if (static_cast<int32>(FHomeformDocument::Number(Primitive, TEXT("mode"), 4)) != 4 || !Primitive->TryGetObjectField(TEXT("attributes"), Attributes)) continue;
                    TArray<double> Raw; int32 Count = 0;
                    if (!Accessor(static_cast<int32>(FHomeformDocument::Number(*Attributes, TEXT("POSITION"), -1)), 3, Raw, Count)) return false;
                    FGlbPart Part;
                    Part.Material = static_cast<int32>(FHomeformDocument::Number(Primitive, TEXT("material"), 0));
                    Part.bMirrored = World.Determinant() < 0;
                    Part.Positions.SetNumUninitialized(Count);
                    for (int32 Vertex = 0; Vertex < Count; ++Vertex) Part.Positions[Vertex] = World.Point(FVector(Raw[Vertex * 3], Raw[Vertex * 3 + 1], Raw[Vertex * 3 + 2]));
                    Part.Normals.Init(FVector(0, 1, 0), Count);
                    int32 Other = 0;
                    if ((*Attributes)->HasField(TEXT("NORMAL")) && Accessor(static_cast<int32>(FHomeformDocument::Number(*Attributes, TEXT("NORMAL"), -1)), 3, Raw, Other) && Other == Count)
                        for (int32 Vertex = 0; Vertex < Count; ++Vertex) Part.Normals[Vertex] = World.Normal(FVector(Raw[Vertex * 3], Raw[Vertex * 3 + 1], Raw[Vertex * 3 + 2]));
                    Part.UVs.Init(FVector2f::ZeroVector, Count);
                    if ((*Attributes)->HasField(TEXT("TEXCOORD_0")) && Accessor(static_cast<int32>(FHomeformDocument::Number(*Attributes, TEXT("TEXCOORD_0"), -1)), 2, Raw, Other) && Other == Count)
                        for (int32 Vertex = 0; Vertex < Count; ++Vertex) Part.UVs[Vertex] = FVector2f(Raw[Vertex * 2], Raw[Vertex * 2 + 1]);
                    if (Primitive->HasField(TEXT("indices")))
                    {
                        if (!Accessor(static_cast<int32>(FHomeformDocument::Number(Primitive, TEXT("indices"), -1)), 1, Raw, Other)) return false;
                        Part.Indices.SetNumUninitialized(Other);
                        for (int32 Corner = 0; Corner < Other; ++Corner) Part.Indices[Corner] = static_cast<uint32>(Raw[Corner]);
                    }
                    else { Part.Indices.SetNumUninitialized(Count); for (int32 Corner = 0; Corner < Count; ++Corner) Part.Indices[Corner] = Corner; }
                    Parts.Add(MoveTemp(Part));
                }
        }
        const TArray<TSharedPtr<FJsonValue>>* Children = nullptr;
        if (Node->TryGetArrayField(TEXT("children"), Children))
            for (const auto& Child : *Children) if (!Visit(static_cast<int32>(Child->AsNumber()), World, Parts, Depth + 1)) return false;
        return true;
    }
    bool ImageBytes(int32 Index, TArray<uint8>& Out) const
    {
        const auto Image = Object(TEXT("images"), Index);
        if (!Image) return false;
        if (Image->HasField(TEXT("bufferView")))
        {
            const uint8* Data = nullptr; int64 Length = 0; int32 Stride = 0;
            if (!View(static_cast<int32>(FHomeformDocument::Number(Image, TEXT("bufferView"), -1)), Data, Length, Stride)) return false;
            Out.Append(Data, static_cast<int32>(Length));
            return true;
        }
        FString Uri = FHomeformDocument::String(Image, TEXT("uri")), Head, Payload;
        return Uri.StartsWith(TEXT("data:")) && Uri.Split(TEXT(","), &Head, &Payload) && FBase64::Decode(Payload, Out);
    }
};

enum class EMapUse { Color, Linear, Normal };

// Half-size copies down to one pixel, so that a weave seen from across the room does not sparkle.
// Colours are averaged as light; normals are made whole again.
void AddMips(UTexture2D* Texture, const TArray64<uint8>& Raw, int32 Width, int32 Height, EMapUse Use)
{
    TArray64<uint8> Above = Raw;
    while (Width > 1 || Height > 1)
    {
        const int32 W = FMath::Max(1, Width / 2), H = FMath::Max(1, Height / 2);
        TArray64<uint8> Next; Next.SetNumUninitialized(static_cast<int64>(W) * H * 4);
        const FColor* From = reinterpret_cast<const FColor*>(Above.GetData());
        FColor* To = reinterpret_cast<FColor*>(Next.GetData());
        ParallelFor(H, [&](int32 Y)
        {
            for (int32 X = 0; X < W; ++X)
            {
                FLinearColor Sum(0, 0, 0, 0);
                for (int32 Corner = 0; Corner < 4; ++Corner)
                {
                    const FColor& Pixel = From[static_cast<int64>(FMath::Min(Height - 1, Y * 2 + Corner / 2)) * Width + FMath::Min(Width - 1, X * 2 + Corner % 2)];
                    Sum += Use == EMapUse::Color ? FLinearColor(Pixel) : Pixel.ReinterpretAsLinear();
                }
                Sum *= .25f;
                if (Use == EMapUse::Normal)
                {
                    const FVector3f Way = (FVector3f(Sum.R, Sum.G, Sum.B) * 2 - FVector3f::OneVector).GetSafeNormal(UE_SMALL_NUMBER, FVector3f::UpVector) * .5f + FVector3f(.5f);
                    Sum = FLinearColor(Way.X, Way.Y, Way.Z, Sum.A);
                }
                To[static_cast<int64>(Y) * W + X] = Sum.ToFColor(Use == EMapUse::Color);
            }
        });
        auto* Mip = new FTexture2DMipMap(W, H, 1);
        Texture->GetPlatformData()->Mips.Add(Mip);
        Mip->BulkData.Lock(LOCK_READ_WRITE);
        FMemory::Memcpy(Mip->BulkData.Realloc(Next.Num()), Next.GetData(), Next.Num());
        Mip->BulkData.Unlock();
        Above = MoveTemp(Next); Width = W; Height = H;
    }
}

UTexture2D* DecodeTexture(const TArray<uint8>& Bytes, UObject* Outer, EMapUse Use, bool bMips)
{
    IImageWrapperModule& Module = FModuleManager::LoadModuleChecked<IImageWrapperModule>(TEXT("ImageWrapper"));
    const EImageFormat Format = Module.DetectImageFormat(Bytes.GetData(), Bytes.Num());
    if (Format == EImageFormat::Invalid) return nullptr;
    const TSharedPtr<IImageWrapper> Wrapper = Module.CreateImageWrapper(Format);
    TArray64<uint8> Raw;
    if (!Wrapper || !Wrapper->SetCompressed(Bytes.GetData(), Bytes.Num()) || Wrapper->GetWidth() > 8192 || Wrapper->GetHeight() > 8192 || !Wrapper->GetRaw(ERGBFormat::BGRA, 8, Raw)) return nullptr;
    const int32 Width = static_cast<int32>(Wrapper->GetWidth()), Height = static_cast<int32>(Wrapper->GetHeight());
    if (Width <= 0 || Height <= 0 || Width > 8192 || Height > 8192 || Raw.Num() != static_cast<int64>(Width) * Height * 4) return nullptr;
    UTexture2D* Texture = UTexture2D::CreateTransient(Width, Height, PF_B8G8R8A8);
    if (!Texture) return nullptr;
    Texture->Rename(nullptr, Outer);
    void* Pixels = Texture->GetPlatformData()->Mips[0].BulkData.Lock(LOCK_READ_WRITE);
    FMemory::Memcpy(Pixels, Raw.GetData(), Raw.Num());
    Texture->GetPlatformData()->Mips[0].BulkData.Unlock();
    if (bMips) AddMips(Texture, Raw, Width, Height, Use);
    Texture->SRGB = Use == EMapUse::Color;
    Texture->NeverStream = true;
    Texture->UpdateResource();
    return Texture;
}
}

static bool ReadGeometry(const FString& Filename, TArray<uint8>& Bytes, FGlbFile& File,
    TArray<FGlbPart>& Parts, FBox& Bounds, FString& Error)
{
    if (!FFileHelper::LoadFileToArray(Bytes, *Filename) || !IsGlb(Bytes)) { Error = TEXT("不是有效的 GLB 模型：") + Filename; return false; }
    for (int64 Offset = 12; Offset + 8 <= Bytes.Num();)
    {
        const uint32 Length = ReadLE<uint32>(Bytes, Offset), Kind = ReadLE<uint32>(Bytes, Offset + 4);
        if (Offset + 8 + Length > Bytes.Num()) { Error = TEXT("GLB 區塊不完整。"); return false; }
        if (Kind == 0x4E4F534A) File.Document = ParseUtf8(Bytes.GetData() + Offset + 8, Length);
        else if (Kind == 0x004E4942) { File.Binary = Bytes.GetData() + Offset + 8; File.BinarySize = Length; }
        Offset += 8 + static_cast<int64>(Length);
    }
    if (!File.Document) { Error = TEXT("GLB 沒有場景資料。"); return false; }

    TArray<int32> Roots;
    const auto Scene = File.Object(TEXT("scenes"), static_cast<int32>(FHomeformDocument::Number(File.Document, TEXT("scene"))));
    const TArray<TSharedPtr<FJsonValue>>* SceneNodes = nullptr;
    if (Scene && Scene->TryGetArrayField(TEXT("nodes"), SceneNodes)) for (const auto& Node : *SceneNodes) Roots.Add(static_cast<int32>(Node->AsNumber()));
    else
    {
        TSet<int32> Children;
        const auto& Nodes = File.Array(TEXT("nodes"));
        for (const auto& Node : Nodes)
        {
            const TArray<TSharedPtr<FJsonValue>>* Listed = nullptr;
            if (Node->AsObject()->TryGetArrayField(TEXT("children"), Listed)) for (const auto& Child : *Listed) Children.Add(static_cast<int32>(Child->AsNumber()));
        }
        for (int32 Index = 0; Index < Nodes.Num(); ++Index) if (!Children.Contains(Index)) Roots.Add(Index);
    }
    for (const int32 Root : Roots) if (!File.Visit(Root, FGlbMatrix(), Parts, 0)) { Error = TEXT("無法讀取 GLB 幾何資料。"); return false; }
    for (const FGlbPart& Part : Parts) for (const FVector& Position : Part.Positions) Bounds += Position;
    if (!Bounds.IsValid || Bounds.GetSize().GetMin() < 0) { Error = TEXT("GLB 沒有幾何。"); return false; }
    return true;
}

// Orthographic software preview. No world, GPU mesh or UObject is created on the worker.
// Only read the GLB JSON chunk. The embedded textures can be tens of MB.
TArray<FString> FHomeformGlb::MaterialNames(const FString& Filename)
{
    TArray<FString> Names;
    if (Filename.IsEmpty()) return Names;
    TUniquePtr<FArchive> File(IFileManager::Get().CreateFileReader(*Filename));
    if (!File || File->TotalSize() < 20) return Names;
    uint32 Header[5];
    File->Serialize(Header, sizeof(Header));
    if (File->IsError() || Header[0] != 0x46546C67 || Header[1] != 2 || Header[4] != 0x4E4F534A ||
        Header[3] < 2 || Header[3] > 16 * 1024 * 1024 || Header[3] > File->TotalSize() - 20) return Names;
    TArray<uint8> Bytes;
    Bytes.SetNumUninitialized(Header[3]);
    File->Serialize(Bytes.GetData(), Bytes.Num());
    if (File->IsError()) return Names;
    const auto Root = ParseUtf8(Bytes.GetData(), Bytes.Num());
    const TArray<TSharedPtr<FJsonValue>>* Materials = nullptr;
    if (Root && Root->TryGetArrayField(TEXT("materials"), Materials))
        for (const auto& Value : *Materials)
        {
            FString Name;
            if (Value && Value->Type == EJson::Object) Value->AsObject()->TryGetStringField(TEXT("name"), Name);
            Names.Add(Name.TrimStartAndEnd());
        }
    return Names;
}

FString FHomeformGlb::ThumbnailPath(const FString& Filename)
{
    // Pack versions are immutable. A file replacement in a development pack invalidates the cached PNG.
    const auto Stat = IFileManager::Get().GetStatData(*Filename);
    if (!Stat.bIsValid) return {};
    const FString Signature = FPaths::ConvertRelativePathToFull(Filename) + FString::Printf(TEXT("|%lld|%lld"), Stat.FileSize, Stat.ModificationTime.GetTicks());
    const FString Key = FMD5::HashBytes(reinterpret_cast<const uint8*>(*Signature), Signature.Len()*sizeof(TCHAR));
    return FPaths::ProjectSavedDir() / TEXT("CatalogThumbs/v1") / (Key + TEXT(".png"));
}

TArray<uint8> FHomeformGlb::Thumbnail(const FString& Filename, IImageWrapperModule& Images)
{
    constexpr int32 N = 256;
    FString Error;
    TArray<uint8> Bytes;
    FGlbFile File;
    TArray<FGlbPart> Parts;
    FBox Bounds(ForceInit);
    const FString Path = ThumbnailPath(Filename);
    if (Path.IsEmpty()) return {};
    TArray<uint8> Cached;
    auto PNG = Images.CreateImageWrapper(EImageFormat::PNG);
    TArray64<uint8> Raw;
    if (FFileHelper::LoadFileToArray(Cached, *Path, FILEREAD_Silent) && PNG->SetCompressed(Cached.GetData(), Cached.Num())
        && PNG->GetWidth() == N && PNG->GetHeight() == N && PNG->GetRaw(ERGBFormat::BGRA, 8, Raw))
        return TArray<uint8>(Raw.GetData(), N*N*4);
    if (!ReadGeometry(Filename, Bytes, File, Parts, Bounds, Error)) return {};
    const FVector Eye = FVector(.55,.48,1).GetSafeNormal();
    const FVector Right = FVector(Eye.Z,0,-Eye.X).GetSafeNormal();
    const FVector Up = Eye ^ Right;
    FBox Screen(ForceInit);
    for (auto& Part : Parts)
        for (auto& P : Part.Positions)
        {
            P = FVector(P | Right, -(P | Up), P | Eye);
            Screen += P;
        }
    const double Scale = N * .89 / FMath::Max3(Screen.GetSize().X, Screen.GetSize().Y, 1.e-6);
    TArray<float> Depth;
    Depth.Init(-FLT_MAX, N*N);
    TArray<uint8> Pixels;
    Pixels.SetNumUninitialized(N*N*4);
    FColor* Out = reinterpret_cast<FColor*>(Pixels.GetData());
    for (int32 K=0; K<N*N; ++K) Out[K] = FColor(244,242,237);
    const FVector Light = FVector(-.35,1,.6).GetSafeNormal();
    for (auto& Part : Parts)
    {
        for (auto& P : Part.Positions) P = (P - Screen.GetCenter()) * Scale + FVector(N/2,N/2,0);
        auto Pbr = FHomeformDocument::Child(File.Object(TEXT("materials"), Part.Material), TEXT("pbrMetallicRoughness"));
        FLinearColor Base = FLinearColor::White;
        const TArray<TSharedPtr<FJsonValue>>* Factor;
        if (Pbr && Pbr->TryGetArrayField(TEXT("baseColorFactor"),Factor) && Factor->Num()>=3)
            Base = FLinearColor((*Factor)[0]->AsNumber(), (*Factor)[1]->AsNumber(), (*Factor)[2]->AsNumber());
        TArray64<uint8> Map;
        int32 W=0,H=0;
        if (auto Info = FHomeformDocument::Child(Pbr,TEXT("baseColorTexture")))
        {
            auto Texture = File.Object(TEXT("textures"), FHomeformDocument::Number(Info,TEXT("index"),-1));
            TArray<uint8> Src;
            if (File.ImageBytes(FHomeformDocument::Number(Texture,TEXT("source"),-1),Src) && Src.Num())
            {
                const auto Format = Images.DetectImageFormat(Src.GetData(),Src.Num());
                if (Format == EImageFormat::PNG || Format == EImageFormat::JPEG)
                {
                    auto Img = Images.CreateImageWrapper(Format);
                    if (Img->SetCompressed(Src.GetData(),Src.Num()) && Img->GetWidth()<=4096 && Img->GetHeight()<=4096
                        && Img->GetRaw(ERGBFormat::BGRA,8,Map))
                    { W=Img->GetWidth(); H=Img->GetHeight(); }
                }
            }
        }
        for (int32 I=0; I+2<Part.Indices.Num(); I+=3)
        {
            const int32 A=Part.Indices[I], B=Part.Indices[I+1], C=Part.Indices[I+2];
            if (!Part.Positions.IsValidIndex(A)||!Part.Positions.IsValidIndex(B)||!Part.Positions.IsValidIndex(C)) continue;
            const FVector P=Part.Positions[A], Q=Part.Positions[B], R=Part.Positions[C], U=Q-P, V=R-P;
            const double Det=U.X*V.Y-U.Y*V.X;
            if (FMath::Abs(Det)<1.e-6) continue;
            const int32 X1=FMath::Min(N-1,FMath::CeilToInt(FMath::Max3(P.X,Q.X,R.X)));
            const int32 Y1=FMath::Min(N-1,FMath::CeilToInt(FMath::Max3(P.Y,Q.Y,R.Y)));
            for (int32 Y=FMath::Max(0,FMath::FloorToInt(FMath::Min3(P.Y,Q.Y,R.Y))); Y<=Y1; ++Y)
            for (int32 X=FMath::Max(0,FMath::FloorToInt(FMath::Min3(P.X,Q.X,R.X))); X<=X1; ++X)
            {
                const float J=((X-P.X)*V.Y-(Y-P.Y)*V.X)/Det, K=((Y-P.Y)*U.X-(X-P.X)*U.Y)/Det, L=1-J-K;
                if (FMath::Min3(J,K,L)<0) continue;
                const int32 Pixel=Y*N+X;
                const float Z=P.Z+U.Z*J+V.Z*K;
                if (Depth[Pixel]>=Z) continue;
                Depth[Pixel]=Z;
                FLinearColor Color=Base;
                if (W && H)
                {
                    const auto UV=Part.UVs[A]*L+Part.UVs[B]*J+Part.UVs[C]*K;
                    auto Wrap=[](float T,int32 Size){return FMath::Clamp(int32((T-FMath::FloorToFloat(T))*Size),0,Size-1);};
                    Color *= FLinearColor::FromSRGBColor(reinterpret_cast<const FColor*>(Map.GetData())[Wrap(UV.Y,H)*W+Wrap(UV.X,W)]);
                }
                const FVector Normal=Part.Normals[A]*L+Part.Normals[B]*J+Part.Normals[C]*K;
                Out[Pixel]=(Color*(.42f+.55f*float(FMath::Max(0.,Normal|Light)))).ToFColorSRGB();
                Out[Pixel].A=255;
            }
        }
    }
    PNG = Images.CreateImageWrapper(EImageFormat::PNG);
    IFileManager::Get().MakeDirectory(*FPaths::GetPath(Path), true);
    if (PNG->SetRaw(Pixels.GetData(),Pixels.Num(),N,N,ERGBFormat::BGRA,8))
        FFileHelper::SaveArrayToFile(PNG->GetCompressed(), *Path);
    return Pixels;
}

UStaticMesh* FHomeformGlb::Load(const FString& Filename, UObject* Outer, UMaterialInterface* Parent, const FVector& TargetSize, FString& Error)
{
    TArray<uint8> Bytes;
    FGlbFile File;
    TArray<FGlbPart> Parts;
    FBox Bounds(ForceInit);
    if (!ReadGeometry(Filename, Bytes, File, Parts, Bounds, Error)) return nullptr;
    const FVector Origin((Bounds.Min.X + Bounds.Max.X) / 2, Bounds.Min.Y, (Bounds.Min.Z + Bounds.Max.Z) / 2);
    // glTF is metres with Y up; the scene is centimetres with Z up.
    auto Convert = [](const FVector& V) { return FVector3f(static_cast<float>(V.X), static_cast<float>(V.Z), static_cast<float>(V.Y)); };
    const FVector Native = Bounds.GetSize().ComponentMax(FVector(1e-5));
    // Per-axis stretch in glTF axes (X width, Y height, Z depth) to the catalogue size.
    const FVector Stretch(TargetSize.X / Native.X, TargetSize.Z / Native.Y, TargetSize.Y / Native.Z);

    FMeshDescription Description;
    FStaticMeshAttributes Attributes(Description);
    Attributes.Register();
    auto Positions = Attributes.GetVertexPositions();
    auto Normals = Attributes.GetVertexInstanceNormals();
    auto Tangents = Attributes.GetVertexInstanceTangents();
    auto Signs = Attributes.GetVertexInstanceBinormalSigns();
    auto UVs = Attributes.GetVertexInstanceUVs();
    auto Colors = Attributes.GetVertexInstanceColors();
    auto SlotNames = Attributes.GetPolygonGroupMaterialSlotNames();
    TMap<int32, FPolygonGroupID> Groups;
    TArray<int32> MaterialOrder;
    int32 Triangles = 0;
    for (const FGlbPart& Part : Parts)
    {
        FPolygonGroupID Group;
        if (const FPolygonGroupID* Found = Groups.Find(Part.Material)) Group = *Found;
        else
        {
            Group = Description.CreatePolygonGroup();
            SlotNames[Group] = FName(*FString::Printf(TEXT("mat_%d"), Part.Material));
            Groups.Add(Part.Material, Group); MaterialOrder.Add(Part.Material);
        }
        // The directions a normal map is drawn in: along u and along v of the texture, from the triangles.
        TArray<FVector3f> AlongU, AlongV;
        AlongU.Init(FVector3f::ZeroVector, Part.Positions.Num()); AlongV.Init(FVector3f::ZeroVector, Part.Positions.Num());
        for (int32 Corner = 0; Corner + 2 < Part.Indices.Num(); Corner += 3)
        {
            const uint32 V[3] = { Part.Indices[Corner], Part.Indices[Corner + 1], Part.Indices[Corner + 2] };
            if (!Part.Positions.IsValidIndex(V[0]) || !Part.Positions.IsValidIndex(V[1]) || !Part.Positions.IsValidIndex(V[2])) continue;
            const FVector3f P = Convert((Part.Positions[V[1]] - Part.Positions[V[0]]) * Stretch), Q = Convert((Part.Positions[V[2]] - Part.Positions[V[0]]) * Stretch);
            const FVector2f A = Part.UVs[V[1]] - Part.UVs[V[0]], B = Part.UVs[V[2]] - Part.UVs[V[0]];
            const float Area = A.X * B.Y - A.Y * B.X;
            if (FMath::Abs(Area) < 1e-12f) continue;
            // Larger triangles count for more, whichever way round their texture lies.
            const FVector3f U = (P * B.Y - Q * A.Y) * FMath::Sign(Area), W = (Q * A.X - P * B.X) * FMath::Sign(Area);
            for (const uint32 Vertex : V) { AlongU[Vertex] += U; AlongV[Vertex] += W; }
        }
        TArray<FVertexInstanceID> Instances;
        Instances.Reserve(Part.Positions.Num());
        for (int32 Vertex = 0; Vertex < Part.Positions.Num(); ++Vertex)
        {
            const FVertexID Id = Description.CreateVertex();
            Positions[Id] = Convert((Part.Positions[Vertex] - Origin) * Stretch);
            const FVertexInstanceID Instance = Description.CreateVertexInstance(Id);
            const FVector3f Normal = Convert(Part.Normals[Vertex] / Stretch).GetSafeNormal(UE_SMALL_NUMBER, FVector3f::UpVector);
            Normals[Instance] = Normal;
            const FVector3f Any = FVector3f::CrossProduct(Normal, FMath::Abs(Normal.Z) < .9f ? FVector3f::UpVector : FVector3f::ForwardVector).GetSafeNormal();
            const FVector3f Tangent = (AlongU[Vertex] - Normal * (AlongU[Vertex] | Normal)).GetSafeNormal(UE_SMALL_NUMBER, Any);
            Tangents[Instance] = Tangent;
            // glTF normal maps point their green up the picture, which is against v.
            Signs[Instance] = (FVector3f::CrossProduct(Normal, Tangent) | AlongV[Vertex]) < 0 ? 1.f : -1.f;
            UVs.Set(Instance, 0, Part.UVs[Vertex]);
            Colors[Instance] = FVector4f(1, 1, 1, 1);
            Instances.Add(Instance);
        }
        for (int32 Corner = 0; Corner + 2 < Part.Indices.Num(); Corner += 3)
        {
            const uint32 A = Part.Indices[Corner], B = Part.Indices[Corner + (Part.bMirrored ? 2 : 1)], C = Part.Indices[Corner + (Part.bMirrored ? 1 : 2)];
            if (A == B || B == C || A == C || !Instances.IsValidIndex(A) || !Instances.IsValidIndex(B) || !Instances.IsValidIndex(C)) continue;
            const FVertexInstanceID Triangle[3] = { Instances[A], Instances[B], Instances[C] };
            Description.CreateTriangle(Group, Triangle);
            ++Triangles;
        }
    }
    if (Triangles == 0) { Error = TEXT("GLB 沒有三角面。"); return nullptr; }

    UStaticMesh* Mesh = NewObject<UStaticMesh>(Outer);
    Mesh->bAllowCPUAccess = true;
    TMap<TPair<int32, EMapUse>, UTexture2D*> Textures;
    // The picture a texture slot of the file names, decoded once for each use.
    auto Picture = [&](const TSharedPtr<FJsonObject>& Owner, const TCHAR* Field, EMapUse Use) -> UTexture2D*
    {
        const TSharedPtr<FJsonObject>* Info = nullptr;
        if (!Owner || !Owner->TryGetObjectField(Field, Info)) return nullptr;
        const auto Texture = File.Object(TEXT("textures"), static_cast<int32>(FHomeformDocument::Number(*Info, TEXT("index"), -1)));
        const TPair<int32, EMapUse> Key(static_cast<int32>(FHomeformDocument::Number(Texture, TEXT("source"), -1)), Use);
        if (!Textures.Contains(Key))
        {
            TArray<uint8> Encoded;
            Textures.Add(Key, File.ImageBytes(Key.Key, Encoded) ? DecodeTexture(Encoded, Mesh, Use, true) : nullptr);
        }
        return Textures[Key];
    };
    auto* Glass = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Homeform/Materials/M_PackGlass.M_PackGlass"));
    for (const int32 MaterialIndex : MaterialOrder)
    {
        UMaterialInterface* Material = Parent;
        const auto Source = File.Object(TEXT("materials"), MaterialIndex);
        const bool bClear = Glass && FHomeformDocument::String(Source, TEXT("alphaMode")) == TEXT("BLEND");
        if (auto* Instance = Parent ? UMaterialInstanceDynamic::Create(bClear ? Glass : Parent, Mesh) : nullptr)
        {
            const TSharedPtr<FJsonObject>* Pbr = nullptr;
            const TSharedPtr<FJsonObject> Surface = Source && Source->TryGetObjectField(TEXT("pbrMetallicRoughness"), Pbr) ? *Pbr : nullptr;
            FLinearColor Tint = FLinearColor::White;
            const TArray<TSharedPtr<FJsonValue>>* Factor = nullptr;
            if (Surface && Surface->TryGetArrayField(TEXT("baseColorFactor"), Factor) && Factor->Num() >= 3)
                Tint = FLinearColor((*Factor)[0]->AsNumber(), (*Factor)[1]->AsNumber(), (*Factor)[2]->AsNumber());
            if (bClear) Instance->SetScalarParameterValue(TEXT("Opacity"), Factor && Factor->Num() >= 4 ? (*Factor)[3]->AsNumber() : 1);
            Instance->SetVectorParameterValue(TEXT("Tint"), Tint);
            Instance->SetScalarParameterValue(TEXT("Roughness"), FHomeformDocument::Number(Surface, TEXT("roughnessFactor"), 1));
            Instance->SetScalarParameterValue(TEXT("Metallic"), FHomeformDocument::Number(Surface, TEXT("metallicFactor"), 1));
            if (Source && Source->TryGetArrayField(TEXT("emissiveFactor"), Factor) && Factor->Num() >= 3)
            {
                const float Strength = FHomeformDocument::Number(FHomeformDocument::Child(FHomeformDocument::Child(Source, TEXT("extensions")), TEXT("KHR_materials_emissive_strength")), TEXT("emissiveStrength"), 1);
                Instance->SetVectorParameterValue(TEXT("Emissive"), FLinearColor((*Factor)[0]->AsNumber() * Strength, (*Factor)[1]->AsNumber() * Strength, (*Factor)[2]->AsNumber() * Strength));
            }
            if (auto* Map = Picture(Surface, TEXT("baseColorTexture"), EMapUse::Color)) Instance->SetTextureParameterValue(TEXT("BaseTexture"), Map);
            if (auto* Map = Picture(Surface, TEXT("metallicRoughnessTexture"), EMapUse::Linear)) Instance->SetTextureParameterValue(TEXT("SurfaceMap"), Map);
            if (auto* Map = Picture(Source, TEXT("normalTexture"), EMapUse::Normal)) Instance->SetTextureParameterValue(TEXT("NormalMap"), Map);
            Material = Instance;
        }
        auto& Slot = Mesh->GetStaticMaterials().Add_GetRef(FStaticMaterial(Material, FName(*FString::Printf(TEXT("mat_%d"), MaterialIndex))));
        // Only the editor works this out by itself; a packaged build asks for it when it streams textures.
        Slot.UVChannelData = FMeshUVChannelInfo(1.f);
    }
    UStaticMesh::FBuildMeshDescriptionsParams Params;
    Params.bBuildSimpleCollision = true;
    Params.bFastBuild = true;
    Params.bAllowCpuAccess = true;
    Params.bMarkPackageDirty = false;
    Params.bCommitMeshDescription = false;
    TArray<const FMeshDescription*> Descriptions;
    Descriptions.Add(&Description);
    if (!Mesh->BuildFromMeshDescriptions(Descriptions, Params)) { Error = TEXT("無法建立模型網格。"); return nullptr; }
    return Mesh;
}

UTexture* FHomeformPackStore::SurfaceMap(const FString& Path, bool bColor)
{
    if (Path.StartsWith(TEXT("/Game/"))) return LoadObject<UTexture>(nullptr, *Path);
    static TMap<FString, TWeakObjectPtr<UTexture2D>> Cache;
    const FString Key = (bColor ? TEXT("color:") : TEXT("linear:")) + Path;
    if (auto* Existing = Cache.FindRef(Key).Get()) return Existing;
    TArray<uint8> Bytes;
    if (!FFileHelper::LoadFileToArray(Bytes, *Path)) return nullptr;
    UTexture2D* Map = DecodeTexture(Bytes, GetTransientPackage(), bColor ? EMapUse::Color : EMapUse::Linear, false);
    Cache.Add(Key, Map);
    return Map;
}

#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "HomeformWorld.h"
#include "Engine/DirectionalLight.h"
#include "Engine/World.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Components/StaticMeshComponent.h"
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHomeformLandscapeTest, "Homeform.Environments.Landscapes", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FHomeformLandscapeTest::RunTest(const FString&)
{
    FString Zip;
    if (!FParse::Value(FCommandLine::Get(), TEXT("SceneryZip="), Zip)) return true;
    FHomeformPackStore Store;
    Store.Root = FPaths::ProjectSavedDir() / TEXT("Tests") / FGuid::NewGuid().ToString();
    FString Error;
    FHomeformPack Pack;
    if (!Store.Install(Zip, Pack, Error)) { AddError(Error); return false; }
    TestEqual(TEXT("City and Maldives"), Pack.EnvironmentCount, 2);
    auto* Island = Cast<UTexture2D>(Store.SurfaceMap(Pack.Directory / TEXT("maldives.jpg"), true));
    if (TestNotNull(TEXT("Maldives JPEG"), Island))
        TestTrue(TEXT("8K panorama"), Island->GetSizeX() == 8192 && Island->GetSizeY() == 4096);
    auto* Texture = Cast<UTexture2D>(Store.SurfaceMap(Pack.Directory / TEXT("hotel_rooftop_balcony.jpg"), true));
    if (TestNotNull(TEXT("City JPEG"), Texture))
        TestTrue(TEXT("Native 8K"), Texture->GetSizeX() == 8192 && Texture->GetSizeY() == 4096);
    UWorld* Scene = UWorld::CreateWorld(EWorldType::Game, false);
    auto* Sun = Scene->SpawnActor<ADirectionalLight>();
    Sun->Tags.Add(TEXT("Day"));
    Sun->GetRootComponent()->SetMobility(EComponentMobility::Movable);
    const FRotator Original = Sun->GetActorRotation();
    auto* W = Scene->SpawnActor<AHomeformWorld>();
    W->Packs.Root = Store.Root;
    W->Document.LoadJson(TEXT(R"({"Room":{"UseDefaultShell":true,"Width":5.8,"Depth":4.4},"Items":[],"Panorama":"homeform-landscapes@1.0.0/hotel_rooftop_balcony.jpg"})"));
    TestEqual(TEXT("Legacy selection"), FHomeformDocument::String(W->Document.Root,TEXT("Panorama")), FString(TEXT("homeform-landscapes/hotel_rooftop_balcony")));
    const FString OldDir = Store.EnvironmentRoot() / TEXT("homeform-landscapes@0.9.0");
    IFileManager::Get().MakeDirectory(*OldDir, true);
    TestTrue(TEXT("Create older catalogue"), FFileHelper::SaveStringToFile(
        TEXT(R"({"environments":[{"file":"hotel_rooftop_balcony.jpg"},{"file":"cliffside.jpg"},{"file":"noordhoek_sunset.jpg"}]})"),
        *(OldDir / TEXT("catalog.json"))));
    W->RefreshPacks();
    TestEqual(TEXT("Retired landscapes stay hidden"), W->Panoramas.Num(), 2);
    for (const auto& Photo : W->Panoramas) TestEqual(TEXT("Newest version"), Photo.Version, Pack.Version);
    W->BuildWorkspace();
    W->SetWorkspace(true, 1, true, true, true);
    TestFalse(TEXT("Plan hides panorama"), W->PanoramaSphere->IsVisible());
    W->SetWorkspace(true, 1, true, false, true);
    TestTrue(TEXT("Orbit ground and grid"), !W->Workspace->IsHidden() && W->GridLines[0]->IsVisible());
    if (TestNotNull(TEXT("Panorama material"), W->PanoramaMaterial.Get()))
    {
        TestEqual(TEXT("Sky only"), W->PanoramaMaterial->K2_GetScalarParameterValue(TEXT("SkyOnly")), 1.f);
        W->SetWorkspace(true, 1, false, false, true);
        TestTrue(TEXT("Walk support ends at exterior walls"), W->WorkspaceGround->GetRelativeScale3D().Equals(FVector(5.8,4.4,.1), .01));
        TestEqual(TEXT("Full distance view"), W->PanoramaMaterial->K2_GetScalarParameterValue(TEXT("SkyOnly")), 0.f);
        TestTrue(TEXT("Walk"), W->PanoramaSphere->IsVisible() && !W->Backdrop->IsVisible() && !W->GridLines[0]->IsVisible());
        W->Document.Root->SetNumberField(TEXT("PanoramaYaw"), 30);
        W->ApplyPanorama();
        TestTrue(TEXT("Sun follows photo"), Sun->GetActorRotation().Equals(FRotator(-42,124,0), .01));
        W->SetWorkspace(true, 1, false, false, false);
        TestTrue(TEXT("Night fallback"), !W->PanoramaSphere->IsVisible() && W->Backdrop->IsVisible());
        W->SetWorkspace(false, 1, false, false, true);
        TestTrue(TEXT("Lights only"), W->Workspace->IsHidden() && !W->PanoramaSphere->IsVisible());
        TestTrue(TEXT("Default sun restored"), Sun->GetActorRotation().Equals(Original));
    }
    Scene->DestroyWorld(false);
    TestNotNull(TEXT("Sky material"), LoadObject<UObject>(nullptr,TEXT("/Game/Homeform/Materials/M_Panorama.M_Panorama")));
    IFileManager::Get().DeleteDirectory(*Store.Root, false, true);
    return true;
}
#endif
