#include "HomeformUpdates.h"
#include "HomeformPacks.h"
#include "HomeformDocument.h"
#include "GeneralProjectSettings.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Misc/CommandLine.h"
#include "Misc/Guid.h"
#include "HAL/FileManager.h"
#include "HAL/PlatformProcess.h"
#include "HAL/PlatformMisc.h"
#include "Serialization/JsonSerializer.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonWriter.h"

const TCHAR* FHomeformUpdates::Repository = TEXT("TurtleGods/HomeDesignUnreal");

namespace
{
using D = FHomeformDocument;

bool IsHex64(const FString& Text)
{
    if (Text.Len() != 64) return false;
    for (const TCHAR Letter : Text) if (!FChar::IsHexDigit(Letter)) return false;
    return true;
}

bool IsReleaseVersion(const FString& Text)
{
    TArray<FString> Parts;
    Text.ParseIntoArray(Parts, TEXT("."), false);
    if (Parts.Num() != 3) return false;
    for (const FString& Part : Parts)
    {
        if (Part.IsEmpty() || Part.Len() > 9) return false;
        for (const TCHAR Letter : Part) if (!FChar::IsDigit(Letter)) return false;
    }
    return true;
}

// Tag "v1.2.3" is the application; "models-lounge-v1.2.3" is the object pack homeform-lounge.
bool ReadTag(const FString& Tag, FString& Kind, FString& Id, FString& Version)
{
    if (Tag.StartsWith(TEXT("v"), ESearchCase::CaseSensitive)) { Kind = TEXT("app"); Id = TEXT("app"); Version = Tag.RightChop(1); return IsReleaseVersion(Version); }
    const bool bMaterials = Tag.StartsWith(TEXT("materials-"), ESearchCase::CaseSensitive);
    if (!bMaterials && !Tag.StartsWith(TEXT("models-"), ESearchCase::CaseSensitive)) return false;
    const int32 Start = bMaterials ? 10 : 7;
    const int32 Mark = Tag.Find(TEXT("-v"), ESearchCase::CaseSensitive, ESearchDir::FromEnd);
    if (Mark <= Start) return false;
    const FString Slug = Tag.Mid(Start, Mark - Start);
    for (const TCHAR Letter : Slug) if (!((Letter >= 'a' && Letter <= 'z') || (Letter >= '0' && Letter <= '9') || Letter == '-')) return false;
    Kind = bMaterials ? TEXT("materials") : TEXT("models"); Id = TEXT("homeform-") + Slug; Version = Tag.RightChop(Mark + 2);
    return IsReleaseVersion(Version);
}

const uint32 ShaK[64] = {
    0x428a2f98, 0x71374491, 0xb5c0fbcf, 0xe9b5dba5, 0x3956c25b, 0x59f111f1, 0x923f82a4, 0xab1c5ed5, 0xd807aa98, 0x12835b01, 0x243185be, 0x550c7dc3, 0x72be5d74, 0x80deb1fe, 0x9bdc06a7, 0xc19bf174,
    0xe49b69c1, 0xefbe4786, 0x0fc19dc6, 0x240ca1cc, 0x2de92c6f, 0x4a7484aa, 0x5cb0a9dc, 0x76f988da, 0x983e5152, 0xa831c66d, 0xb00327c8, 0xbf597fc7, 0xc6e00bf3, 0xd5a79147, 0x06ca6351, 0x14292967,
    0x27b70a85, 0x2e1b2138, 0x4d2c6dfc, 0x53380d13, 0x650a7354, 0x766a0abb, 0x81c2c92e, 0x92722c85, 0xa2bfe8a1, 0xa81a664b, 0xc24b8b70, 0xc76c51a3, 0xd192e819, 0xd6990624, 0xf40e3585, 0x106aa070,
    0x19a4c116, 0x1e376c08, 0x2748774c, 0x34b0bcb5, 0x391c0cb3, 0x4ed8aa4a, 0x5b9cca4f, 0x682e6ff3, 0x748f82ee, 0x78a5636f, 0x84c87814, 0x8cc70208, 0x90befffa, 0xa4506ceb, 0xbef9a3f7, 0xc67178f2 };

struct FSha256
{
    uint32 State[8] = { 0x6a09e667, 0xbb67ae85, 0x3c6ef372, 0xa54ff53a, 0x510e527f, 0x9b05688c, 0x1f83d9ab, 0x5be0cd19 };
    uint8 Block[64];
    int32 Used = 0;
    uint64 Total = 0;
    static uint32 Rotate(uint32 Value, int32 Bits) { return (Value >> Bits) | (Value << (32 - Bits)); }
    void Compress()
    {
        uint32 W[64];
        for (int32 Index = 0; Index < 16; ++Index) W[Index] = (uint32(Block[Index * 4]) << 24) | (uint32(Block[Index * 4 + 1]) << 16) | (uint32(Block[Index * 4 + 2]) << 8) | Block[Index * 4 + 3];
        for (int32 Index = 16; Index < 64; ++Index)
            W[Index] = W[Index - 16] + (Rotate(W[Index - 15], 7) ^ Rotate(W[Index - 15], 18) ^ (W[Index - 15] >> 3)) + W[Index - 7] + (Rotate(W[Index - 2], 17) ^ Rotate(W[Index - 2], 19) ^ (W[Index - 2] >> 10));
        uint32 A = State[0], B = State[1], C = State[2], E0 = State[3], E = State[4], F = State[5], G = State[6], H = State[7];
        for (int32 Index = 0; Index < 64; ++Index)
        {
            const uint32 T1 = H + (Rotate(E, 6) ^ Rotate(E, 11) ^ Rotate(E, 25)) + ((E & F) ^ (~E & G)) + ShaK[Index] + W[Index];
            const uint32 T2 = (Rotate(A, 2) ^ Rotate(A, 13) ^ Rotate(A, 22)) + ((A & B) ^ (A & C) ^ (B & C));
            H = G; G = F; F = E; E = E0 + T1; E0 = C; C = B; B = A; A = T1 + T2;
        }
        State[0] += A; State[1] += B; State[2] += C; State[3] += E0; State[4] += E; State[5] += F; State[6] += G; State[7] += H;
    }
    void Add(const uint8* Data, int64 Size)
    {
        Total += Size;
        for (int64 Index = 0; Index < Size; ++Index) { Block[Used++] = Data[Index]; if (Used == 64) { Compress(); Used = 0; } }
    }
    FString Finish()
    {
        const uint64 Bits = Total * 8;
        const uint8 One = 0x80, Zero = 0;
        Add(&One, 1);
        while (Used != 56) Add(&Zero, 1);
        for (int32 Shift = 56; Shift >= 0; Shift -= 8) { const uint8 Byte = uint8(Bits >> Shift); Add(&Byte, 1); }
        FString Hex;
        for (const uint32 Word : State) Hex += FString::Printf(TEXT("%08x"), Word);
        return Hex;
    }
};
}

FString FHomeformUpdates::CurrentVersion() { return GetDefault<UGeneralProjectSettings>()->ProjectVersion; }

FString FHomeformUpdates::Platform()
{
#if PLATFORM_MAC
    return TEXT("macOS");
#else
    return TEXT("Windows");
#endif
}

FString FHomeformUpdates::UserRoot()
{
#if WITH_EDITOR
    FString Root = FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir());
#elif PLATFORM_MAC
    // Beside the .app, never inside it: an update replaces the whole bundle.
    FString Root = FPaths::ConvertRelativePathToFull(FPaths::GetPath(FPlatformProcess::ExecutablePath()));
    while (Root.Contains(TEXT(".app/"), ESearchCase::IgnoreCase)) Root = FPaths::GetPath(Root);
    Root = Root.EndsWith(TEXT(".app"), ESearchCase::IgnoreCase) ? FPaths::GetPath(Root) : FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir());
#else
    FString Root = FPaths::ConvertRelativePathToFull(FPaths::RootDir());
#endif
    FPaths::NormalizeDirectoryName(Root);
    return Root;
}

FString FHomeformUpdates::Cache() { return UserRoot() / TEXT(".homeform-update"); }

FString FHomeformUpdates::Sha256(const uint8* Data, int64 Size) { FSha256 Hash; Hash.Add(Data, Size); return Hash.Finish(); }

FString FHomeformUpdates::Sha256(const FString& Filename)
{
    TUniquePtr<FArchive> Reader(IFileManager::Get().CreateFileReader(*Filename));
    if (!Reader) return FString();
    FSha256 Hash;
    TArray<uint8> Buffer;
    Buffer.SetNumUninitialized(1 << 20);
    for (int64 Left = Reader->TotalSize(); Left > 0;)
    {
        const int64 Count = FMath::Min<int64>(Left, Buffer.Num());
        Reader->Serialize(Buffer.GetData(), Count);
        if (Reader->IsError()) return FString();
        Hash.Add(Buffer.GetData(), Count);
        Left -= Count;
    }
    return Hash.Finish();
}

bool FHomeformUpdates::ValidUrl(const FString& Url)
{
    const FString Prefix = FString::Printf(TEXT("https://github.com/%s/releases/download/"), Repository);
    if (!Url.StartsWith(Prefix, ESearchCase::CaseSensitive)) return false;
    for (const TCHAR Letter : Url) if (Letter <= ' ' || Letter == '@' || Letter == '\\' || Letter == '?' || Letter == '#') return false;
    return !Url.RightChop(Prefix.Len()).Contains(TEXT(".."));
}

bool FHomeformUpdates::ParseChecksum(const FString& Content, const FString& AssetName, FString& OutHex)
{
    // "<64 hex>" alone, or followed by the file it belongs to, as sha256sum writes it.
    const FString Line = Content.TrimStartAndEnd();
    if (Line.Contains(TEXT("\n")) || Line.Len() < 64) return false;
    OutHex = Line.Left(64).ToLower();
    if (!IsHex64(OutHex)) return false;
    if (Line.Len() == 64) return true;
    FString Name = Line.RightChop(64).TrimStart();
    Name.RemoveFromStart(TEXT("*"));
    return FChar::IsWhitespace(Line[64]) && Name == AssetName;
}

bool FHomeformUpdates::Select(const FString& ReleasesJson, const FString& InPlatform, const TMap<FString, FString>& Installed, const FString& Current, TArray<FHomeUpdate>& Out)
{
    TArray<TSharedPtr<FJsonValue>> Releases;
    if (!FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(ReleasesJson), Releases)) return false;
    Select(Releases, InPlatform, Installed, Current, Out);
    return true;
}

void FHomeformUpdates::Select(const TArray<TSharedPtr<FJsonValue>>& Releases, const FString& InPlatform, const TMap<FString, FString>& Installed, const FString& Current, TArray<FHomeUpdate>& Out)
{
    Out.Reset();
    auto ObjectOf = [](const TSharedPtr<FJsonValue>& Value) { return Value.IsValid() && Value->Type == EJson::Object ? Value->AsObject() : TSharedPtr<FJsonObject>(); };
    for (const auto& Value : Releases)
    {
        const auto Release = ObjectOf(Value);
        if (!Release || D::Boolean(Release, TEXT("draft")) || D::Boolean(Release, TEXT("prerelease"))) continue;
        FHomeUpdate Update;
        if (!ReadTag(D::String(Release, TEXT("tag_name")), Update.Kind, Update.Id, Update.Version)) continue;
        const FString* Have = Update.Kind == TEXT("app") ? &Current : Installed.Find(Update.Kind + TEXT(":") + Update.Id);
        if (Have && FHomeformPackStore::CompareVersions(Update.Version, *Have) <= 0) continue;
        Update.bInstalled = Have != nullptr;
        const TArray<TSharedPtr<FJsonValue>>* Assets = nullptr;
        if (!Release->TryGetArrayField(TEXT("assets"), Assets)) continue;
        // A release must offer exactly one installable ZIP, or it is left alone.
        TSharedPtr<FJsonObject> Zip;
        int32 Zips = 0;
        for (const auto& AssetValue : *Assets)
        {
            const auto Asset = ObjectOf(AssetValue);
            const FString Name = D::String(Asset, TEXT("name"));
            if (!Name.EndsWith(TEXT(".zip"), ESearchCase::IgnoreCase) || (Update.Kind == TEXT("app") && Name != FString::Printf(TEXT("Homeform-%s.zip"), *InPlatform))) continue;
            Zip = Asset; ++Zips;
        }
        if (Zips != 1) continue;
        Update.AssetName = D::String(Zip, TEXT("name")); Update.Url = D::String(Zip, TEXT("browser_download_url"));
        Update.Size = static_cast<int64>(D::Number(Zip, TEXT("size")));
        const FString Digest = D::String(Zip, TEXT("digest"));
        if (Digest.StartsWith(TEXT("sha256:")) && IsHex64(Digest.RightChop(7))) Update.Digest = Digest.RightChop(7).ToLower();
        for (const auto& AssetValue : *Assets)
        {
            const auto Asset = ObjectOf(AssetValue);
            if (D::String(Asset, TEXT("name")) != Update.AssetName + TEXT(".sha256")) continue;
            Update.ChecksumUrl = D::String(Asset, TEXT("browser_download_url")); Update.ChecksumSize = static_cast<int64>(D::Number(Asset, TEXT("size")));
        }
        if (Update.Digest.IsEmpty() && Update.ChecksumUrl.IsEmpty()) continue;
        Update.Name = D::String(Release, TEXT("name"));
        if (Update.Name.IsEmpty()) Update.Name = D::String(Release, TEXT("tag_name"));
        Update.Notes = D::String(Release, TEXT("body"));
        FHomeUpdate* Same = Out.FindByPredicate([&Update](const FHomeUpdate& Other) { return Other.Kind == Update.Kind && Other.Id == Update.Id; });
        if (!Same) Out.Add(Update);
        else if (FHomeformPackStore::CompareVersions(Update.Version, Same->Version) > 0) *Same = Update;
    }
    // The application first, then newer versions of what is installed, then things the user does not have yet.
    Out.Sort([](const FHomeUpdate& A, const FHomeUpdate& B)
    {
        const bool AppA = A.Kind == TEXT("app"), AppB = B.Kind == TEXT("app");
        if (AppA != AppB) return AppA;
        if (A.bInstalled != B.bInstalled) return A.bInstalled;
        return A.Kind != B.Kind ? A.Kind < B.Kind : A.Name < B.Name;
    });
}

// ---- Replacing the application ----
namespace
{
#if PLATFORM_MAC
// macOS: the whole .app is swapped. Written from the Windows flow and the original application's script; not yet run on a Mac.
const TCHAR* MacScript = TEXT(R"SH(app_pid=$1; zip=$2; target=$3; ready=$4; started=$5; failed=$6; result=$7; project=$8; log=$9
exec >"$log" 2>&1
cd /
stage="$(dirname "$target")/.homeform-update-$$"
backup="${target}.homeform-backup-$(date +%s)-$$"
moved=0; installed=0; child=''
binary="$target/Contents/MacOS/$(basename "$target" .app)"
launch() {
    if [ -n "$project" ]; then
        /usr/bin/nohup "$binary" "-HomeformUpdateReady=$ready" "-HomeformProject=$project" &
    else
        /usr/bin/nohup "$binary" "-HomeformUpdateReady=$ready" &
    fi
    child=$!
}
rollback() {
    trap - EXIT
    if [ ! -f "$started" ]; then rm -rf "$stage"; printf '更新檔無法解開或內容不完整。\n' > "$failed"; exit 1; fi
    if [ "$installed" = 1 ]; then
        if [ -n "$child" ]; then kill "$child" 2>/dev/null || true; wait "$child" 2>/dev/null || true; fi
        rm -rf "$target" || { printf '更新還原失敗，備份：%s\n' "$backup" > "$result"; exit 1; }
    fi
    if [ "$moved" = 1 ]; then
        mv "$backup" "$target" || { printf '更新還原失敗，備份：%s\n' "$backup" > "$result"; exit 1; }
    fi
    rm -rf "$stage"
    printf '更新失敗，已保留或還原舊版；詳情見更新器記錄。\n' > "$result"
    if [ "$moved" = 1 ]; then launch; fi
}
set -e
trap rollback EXIT
mkdir "$stage"
/usr/bin/ditto -x -k "$zip" "$stage"
bundle="$stage/$(basename "$target")"
[ "$(ls -A "$stage" | wc -l | tr -d ' ')" = 1 ] && [ -f "$bundle/Contents/Info.plist" ] && [ ! -L "$bundle" ]
printf started > "$started"
attempt=0
while kill -0 "$app_pid" 2>/dev/null; do
    attempt=$((attempt + 1)); [ "$attempt" -le 90 ] || exit 1
    sleep 1
done
rm -rf "${target}".homeform-backup-*
mv "$target" "$backup"; moved=1
mv "$bundle" "$target"; installed=1
chmod -R +x "$target/Contents/MacOS"
launch
attempt=0
while [ ! -f "$ready" ]; do
    kill -0 "$child" 2>/dev/null || exit 1
    attempt=$((attempt + 1)); [ "$attempt" -le 240 ] || exit 1
    sleep 1
done
printf '更新完成；舊版已保留於應用程式旁的 .homeform-backup 套件。\n' > "$result"
rm -rf "$stage" "$zip"
trap - EXIT
)SH");
#else
// Windows: only the application's own entries are swapped; projects, installed packs and settings beside them stay.
// Kept in two pieces: one string literal may not be longer than the compiler allows.
const TCHAR* WindowsScriptUnpack = TEXT(R"PS(param([string]$Plan)
$ErrorActionPreference = 'Stop'
# Started from inside the application's Binaries folder: standing there would keep that folder from being replaced.
Set-Location -LiteralPath ([System.IO.Path]::GetTempPath())
[System.Environment]::CurrentDirectory = [System.IO.Path]::GetTempPath()
$p = Get-Content -LiteralPath $Plan -Raw -Encoding UTF8 | ConvertFrom-Json
$log = Join-Path ([System.IO.Path]::GetDirectoryName($Plan)) 'updater.log'
$stage = Join-Path $p.Target ('.homeform-update-' + [guid]::NewGuid().ToString('N'))
$backup = Join-Path $p.Target ('.homeform-backup-' + [guid]::NewGuid().ToString('N'))
$entries = @('HomeformB09.exe', 'Engine', 'HomeformB09\Binaries', 'HomeformB09\Content', 'HomeformB09\Plugins')
$moved = @(); $installed = @(); $child = $null
function Launch-App {
    $executable = $p.Executable
    if (-not (Test-Path -LiteralPath $executable)) { $executable = Join-Path $p.Target 'HomeformB09.exe' }
    $arguments = @(('-HomeformUpdateReady="' + $p.Ready + '"'))
    if ($p.Project) { $arguments += ('-HomeformProject="' + $p.Project + '"') }
    Start-Process -FilePath $executable -ArgumentList $arguments -WorkingDirectory $p.Target -WindowStyle Normal -PassThru
}
try {
    Set-Content -LiteralPath $log -Value 'Unpacking the update.' -Encoding UTF8
    Add-Type -AssemblyName System.IO.Compression.FileSystem
    $zip = [System.IO.Compression.ZipFile]::OpenRead($p.Zip)
    try {
        if ($zip.Entries.Count -gt 60000) { throw '更新檔包含過多檔案。' }
        $total = 0; $seen = @{}
        foreach ($entry in $zip.Entries) {
            $name = $entry.FullName.Replace('\', '/')
            $trimmed = $name.TrimEnd('/')
            $parts = $trimmed.Split('/')
            foreach ($part in $parts) {
                if (-not $part -or $part -eq '.' -or $part -eq '..' -or $part.EndsWith('.') -or $part.EndsWith(' ') -or $part -match '[\x00-\x1f:<>"|?*]') { throw '更新檔包含不安全的路徑。' }
            }
            if ($seen.ContainsKey($trimmed.ToLowerInvariant())) { throw '更新檔包含重複的路徑。' }
            $seen[$trimmed.ToLowerInvariant()] = $true
            if ((($entry.ExternalAttributes -shr 16) -band 0xF000) -eq 0xA000) { throw '更新檔包含連結。' }
            $allowed = $false
            foreach ($item in $entries) {
                $prefix = $item.Replace('\', '/')
                if ($trimmed -eq $prefix -or $trimmed.StartsWith($prefix + '/') -or $prefix.StartsWith($trimmed + '/')) { $allowed = $true }
            }
            if (-not $allowed) { throw ('更新檔包含非主程式的檔案：' + $trimmed) }
            $total += $entry.Length
            if ($total -gt 8GB) { throw '更新解壓縮後超出大小限制。' }
            $path = Join-Path $stage ($parts -join '\')
            if ($name.EndsWith('/')) { New-Item -ItemType Directory -Force -Path $path | Out-Null; continue }
            New-Item -ItemType Directory -Force -Path ([System.IO.Path]::GetDirectoryName($path)) | Out-Null
            [System.IO.Compression.ZipFileExtensions]::ExtractToFile($entry, $path, $false)
        }
    } finally { $zip.Dispose() }
    if (-not (Test-Path -LiteralPath (Join-Path $stage 'HomeformB09.exe')) -or -not (Test-Path -LiteralPath (Join-Path $stage 'HomeformB09\Content\Paks')) `
        -or -not (Get-ChildItem -LiteralPath (Join-Path $stage 'HomeformB09\Binaries\Win64') -Filter 'HomeformB09*.exe' -ErrorAction SilentlyContinue)) { throw '更新檔缺少主程式或內容。' }
    foreach ($name in $entries) {
        $existing = Join-Path $p.Target $name
        if ((Test-Path -LiteralPath $existing) -and ((Get-Item -LiteralPath $existing -Force).Attributes -band [System.IO.FileAttributes]::ReparsePoint)) { throw '主程式安裝路徑含有連結，請手動更新。' }
    }
)PS");
const TCHAR* WindowsScriptSwap = TEXT(R"PS(    Set-Content -LiteralPath $p.Started -Value 'started'
    $parentProcess = Get-Process -Id $p.ProcessId -ErrorAction SilentlyContinue
    if ($parentProcess -and -not $parentProcess.WaitForExit(90000)) { throw 'Application did not exit; no files were changed.' }
    Start-Sleep -Milliseconds 500
    Get-ChildItem -LiteralPath $p.Target -Directory -Force -Filter '.homeform-backup-*' | Remove-Item -Recurse -Force -ErrorAction SilentlyContinue
    # What an earlier attempt that was rolled back could not clear away.
    Get-ChildItem -LiteralPath $p.Target -Directory -Force -Filter '.homeform-update-*' | Where-Object { $_.FullName -ne $stage } | Remove-Item -Recurse -Force -ErrorAction SilentlyContinue
    New-Item -ItemType Directory -Path $backup | Out-Null
    foreach ($name in $entries) {
        $source = Join-Path $stage $name; $destination = Join-Path $p.Target $name; $kept = Join-Path $backup $name
        if (Test-Path -LiteralPath $destination) {
            New-Item -ItemType Directory -Force -Path ([System.IO.Path]::GetDirectoryName($kept)) | Out-Null
            Move-Item -LiteralPath $destination -Destination $kept
            $moved += $name
        }
        if (Test-Path -LiteralPath $source) {
            New-Item -ItemType Directory -Force -Path ([System.IO.Path]::GetDirectoryName($destination)) | Out-Null
            Move-Item -LiteralPath $source -Destination $destination
            $installed += $name
        }
    }
    $child = Launch-App
    $deadline = [DateTime]::UtcNow.AddSeconds(240)
    while (-not (Test-Path -LiteralPath $p.Ready)) {
        if ($child.HasExited -or [DateTime]::UtcNow -gt $deadline) { throw 'Updated application failed its startup check.' }
        Start-Sleep -Milliseconds 200
    }
    Set-Content -LiteralPath $p.Result -Value ('更新完成；舊版備份：' + $backup) -Encoding UTF8
    Add-Content -LiteralPath $log -Value ('Startup acknowledged. Backup: ' + $backup) -Encoding UTF8
    Remove-Item -LiteralPath $stage -Recurse -Force -ErrorAction SilentlyContinue
    Remove-Item -LiteralPath $p.Zip -Force -ErrorAction SilentlyContinue
} catch {
    $failure = $_.Exception.Message
    Add-Content -LiteralPath $log -Value $failure -Encoding UTF8
    if (-not (Test-Path -LiteralPath $p.Started)) {
        # Nothing was changed and the application is still open: tell it why.
        Remove-Item -LiteralPath $stage -Recurse -Force -ErrorAction SilentlyContinue
        Set-Content -LiteralPath $p.Failed -Value $failure -Encoding UTF8
        exit 1
    }
    try {
        if ($child -and -not $child.HasExited) { $child.Kill(); $child.WaitForExit() }
        Start-Sleep -Seconds 2
        foreach ($name in $installed) { Move-Item -LiteralPath (Join-Path $p.Target $name) -Destination (Join-Path $stage $name) }
        foreach ($name in $moved) { Move-Item -LiteralPath (Join-Path $backup $name) -Destination (Join-Path $p.Target $name) }
        Remove-Item -LiteralPath $stage -Recurse -Force -ErrorAction SilentlyContinue
        Remove-Item -LiteralPath $backup -Recurse -Force -ErrorAction SilentlyContinue
        Set-Content -LiteralPath $p.Result -Value ('更新失敗，已保留或還原舊版：' + $failure) -Encoding UTF8
        if ($moved.Count -gt 0) { $null = Launch-App }
    } catch {
        Set-Content -LiteralPath $p.Result -Value ('更新還原失敗，備份位於 ' + $backup + '：' + $_.Exception.Message) -Encoding UTF8
        Start-Process -FilePath notepad.exe -ArgumentList ('"' + $p.Result + '"')
    }
    exit 1
}
)PS");
#endif
}

bool FHomeformUpdates::StartApplicationUpdate(const FString& Zip, const FString& Project, FString& Error)
{
#if WITH_EDITOR
    Error = TEXT("開發版本不能自我更新，請在打包後的程式裡更新。");
    return false;
#else
    const FString Job = Cache() / FGuid::NewGuid().ToString(EGuidFormats::Digits);
    if (!IFileManager::Get().MakeDirectory(*Job, true)) { Error = TEXT("無法寫入安裝資料夾，請確認寫入權限。"); return false; }
    auto Native = [](FString Path) { FPaths::MakePlatformFilename(Path); return Path; };
    const FString Ready = Native(Job / TEXT("ready")), Started = Native(Job / TEXT("started")), Failed = Native(Job / TEXT("failed")), Result = Native(Cache() / TEXT("last-result.txt"));
    FProcHandle Process;
#if PLATFORM_MAC
    FString Bundle = FPaths::ConvertRelativePathToFull(FPaths::GetPath(FPlatformProcess::ExecutablePath()));
    while (!Bundle.IsEmpty() && !Bundle.EndsWith(TEXT(".app"), ESearchCase::IgnoreCase)) Bundle = FPaths::GetPath(Bundle);
    if (Bundle.IsEmpty()) { Error = TEXT("找不到 macOS 應用程式套件。"); return false; }
    if (Bundle.Contains(TEXT("/AppTranslocation/"))) { Error = TEXT("請先將應用程式移至 Applications 後再更新。"); return false; }
    const FString Script = Job / TEXT("update.sh");
    FFileHelper::SaveStringToFile(MacScript, *Script, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
    const FString Arguments = FString::Printf(TEXT("\"%s\" %d \"%s\" \"%s\" \"%s\" \"%s\" \"%s\" \"%s\" \"%s\" \"%s\""), *Script, FPlatformProcess::GetCurrentProcessId(), *Zip, *Bundle, *Ready, *Started, *Failed, *Result, *Project, *(Job / TEXT("updater.log")));
    Process = FPlatformProcess::CreateProc(TEXT("/bin/sh"), *Arguments, true, true, true, nullptr, 0, nullptr, nullptr);
#else
    const FString Script = Native(Job / TEXT("update.ps1")), Plan = Native(Job / TEXT("plan.json"));
    const auto Data = MakeShared<FJsonObject>();
    Data->SetNumberField(TEXT("ProcessId"), FPlatformProcess::GetCurrentProcessId());
    Data->SetStringField(TEXT("Zip"), Native(Zip)); Data->SetStringField(TEXT("Target"), Native(UserRoot()));
    Data->SetStringField(TEXT("Executable"), Native(FPaths::ConvertRelativePathToFull(FPlatformProcess::ExecutablePath())));
    Data->SetStringField(TEXT("Ready"), Ready); Data->SetStringField(TEXT("Started"), Started); Data->SetStringField(TEXT("Failed"), Failed);
    Data->SetStringField(TEXT("Result"), Result); Data->SetStringField(TEXT("Project"), Project.IsEmpty() ? FString() : Native(Project));
    FString Json;
    FJsonSerializer::Serialize(Data, TJsonWriterFactory<>::Create(&Json));
    if (!FFileHelper::SaveStringToFile(FString(WindowsScriptUnpack) + WindowsScriptSwap, *Script, FFileHelper::EEncodingOptions::ForceUTF8) || !FFileHelper::SaveStringToFile(Json, *Plan, FFileHelper::EEncodingOptions::ForceUTF8))
    { Error = TEXT("無法寫入安裝資料夾，請確認寫入權限。"); return false; }
    const FString Shell = Native(FPlatformMisc::GetEnvironmentVariable(TEXT("SystemRoot")) / TEXT("System32/WindowsPowerShell/v1.0/powershell.exe"));
    const FString Arguments = FString::Printf(TEXT("-NoProfile -NonInteractive -ExecutionPolicy Bypass -File \"%s\" \"%s\""), *Script, *Plan);
    Process = FPlatformProcess::CreateProc(*Shell, *Arguments, true, true, true, nullptr, 0, nullptr, nullptr);
#endif
    if (!Process.IsValid()) { Error = TEXT("無法啟動更新器。"); return false; }
    // The updater unpacks and checks the files first; it only takes over once that worked.
    for (int32 Attempt = 0; Attempt < 6000; ++Attempt)
    {
        if (FPaths::FileExists(Started)) return true;
        FString Why;
        if (FFileHelper::LoadFileToString(Why, *Failed)) { Error = TEXT("更新沒有套用：") + Why.TrimStartAndEnd(); return false; }
        if (!FPlatformProcess::IsProcRunning(Process)) { Error = TEXT("更新器啟動失敗，請確認安裝資料夾的寫入權限。"); return false; }
        FPlatformProcess::Sleep(.05f);
    }
    FPlatformProcess::TerminateProc(Process);
    Error = TEXT("更新器沒有回應，應用程式將保持開啟。");
    return false;
#endif
}

void FHomeformUpdates::AcknowledgeStartup()
{
    FString Ready;
    if (!FParse::Value(FCommandLine::Get(), TEXT("HomeformUpdateReady="), Ready)) return;
    Ready = FPaths::ConvertRelativePathToFull(Ready);
    FPaths::NormalizeFilename(Ready);
    FString Folder = Cache();
    FPaths::NormalizeFilename(Folder);
    // Only ever writes the marker the updater is waiting for, inside the update folder.
    if (Ready.StartsWith(Folder + TEXT("/"), ESearchCase::IgnoreCase) && !Ready.Contains(TEXT("..")) && FPaths::GetCleanFilename(Ready) == TEXT("ready"))
        FFileHelper::SaveStringToFile(TEXT("ready"), *Ready);
}

#if PLATFORM_MAC
FString FHomeformUpdates::MacChooseFile(bool bSave, const FString& Prompt, const FString& SuggestedName)
{
    auto Quote = [](const FString& Text) { return Text.Replace(TEXT("\\"), TEXT("\\\\")).Replace(TEXT("\""), TEXT("\\\"")).Replace(TEXT("'"), TEXT("")); };
    const FString Script = bSave
        ? FString::Printf(TEXT("POSIX path of (choose file name with prompt \"%s\" default name \"%s\")"), *Quote(Prompt), *Quote(SuggestedName))
        : FString::Printf(TEXT("POSIX path of (choose file with prompt \"%s\")"), *Quote(Prompt));
    FString Chosen, Errors;
    int32 Code = 1;
    FPlatformProcess::ExecProcess(TEXT("/usr/bin/osascript"), *FString::Printf(TEXT("-e '%s'"), *Script), &Code, &Chosen, &Errors);
    return Code == 0 ? Chosen.TrimStartAndEnd() : FString();
}
#endif

FString FHomeformUpdates::TakeLastResult()
{
    const FString File = Cache() / TEXT("last-result.txt");
    FString Text;
    if (!FFileHelper::LoadFileToString(Text, *File)) return FString();
    IFileManager::Get().Delete(*File);
    return Text.TrimStartAndEnd();
}
