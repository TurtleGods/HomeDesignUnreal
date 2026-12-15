// The update window on AB09Walker: asking GitHub what is new, downloading and
// checking one item, then installing a pack or handing the application to the updater.
#include "B09GameMode.h"
#include "HomeformWorld.h"
#include "HomeformUpdates.h"
#include "HttpModule.h"
#include "Interfaces/IHttpRequest.h"
#include "Interfaces/IHttpResponse.h"
#include "Async/Async.h"
#include "Misc/FileHelper.h"
#include "Misc/CommandLine.h"
#include "HAL/FileManager.h"
#include "Serialization/JsonSerializer.h"
#include "Serialization/JsonReader.h"
#include "Kismet/KismetSystemLibrary.h"
#include "UnrealClient.h"
#include "Engine/StaticMesh.h"

namespace
{
const int64 AppLimit = 4096LL * 1024 * 1024, PackLimit = 512LL * 1024 * 1024;
}

void AB09Walker::OpenUpdates() { bUpdatesOpen = true; if (Updates.IsEmpty() && !bUpdateBusy) CheckUpdates(); }
void AB09Walker::CloseUpdates() { if (!bUpdateBusy) bUpdatesOpen = false; }

void AB09Walker::CancelUpdate()
{
    if (!bUpdateBusy) return;
    ++UpdateSerial;
    if (UpdateRequest) UpdateRequest->CancelRequest();
    UpdateRequest.Reset();
    bUpdateBusy = false; UpdateProgress = -1;
    UpdateStatus = TEXT("已取消。");
}

void AB09Walker::FailUpdate(const FString& Why)
{
    UpdateRequest.Reset();
    bUpdateBusy = false; UpdateProgress = -1;
    UpdateStatus = Why;
}

void AB09Walker::CheckUpdates()
{
    if (bUpdateBusy || !World) return;
    Updates.Reset(); UpdatePages.Reset();
    bUpdateBusy = true; UpdateProgress = -1;
    UpdateStatus = TEXT("正在檢查更新…");
#if !UE_BUILD_SHIPPING
    // A saved copy of the release list, for trying the window without the network.
    FString Feed, Json;
    if (FParse::Value(FCommandLine::Get(), TEXT("HomeformUpdateFeed="), Feed))
    {
        if (!FFileHelper::LoadFileToString(Json, *Feed) || !FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Json), UpdatePages)) { FailUpdate(TEXT("無法讀取版本清單。")); return; }
        ListUpdates();
        return;
    }
#endif
    RequestUpdatePage(1);
}

void AB09Walker::RequestUpdatePage(int32 Page)
{
    if (Page > 20) { FailUpdate(TEXT("發行版本過多，無法完成版本檢查。")); return; }
    const int32 Serial = ++UpdateSerial;
    const auto Request = FHttpModule::Get().CreateRequest();
    Request->SetURL(FString::Printf(TEXT("https://api.github.com/repos/%s/releases?per_page=100&page=%d"), FHomeformUpdates::Repository, Page));
    Request->SetVerb(TEXT("GET"));
    Request->SetHeader(TEXT("User-Agent"), TEXT("Homeform-Updater/1.0"));
    Request->SetHeader(TEXT("Accept"), TEXT("application/vnd.github+json"));
    Request->SetHeader(TEXT("X-GitHub-Api-Version"), TEXT("2022-11-28"));
    Request->SetTimeout(45);
    Request->OnProcessRequestComplete().BindWeakLambda(this, [this, Page, Serial](FHttpRequestPtr, FHttpResponsePtr Response, bool bConnected)
    {
        if (Serial != UpdateSerial) return;
        if (!bConnected || !Response) { FailUpdate(TEXT("無法連線到 GitHub，請確認網路後再試。")); return; }
        const int32 Code = Response->GetResponseCode();
        if (Code == 403 || Code == 429) { FailUpdate(TEXT("GitHub 暫時限制請求次數，請稍後再檢查。")); return; }
        TArray<TSharedPtr<FJsonValue>> Items;
        if (Code != 200 || !FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Response->GetContentAsString()), Items)) { FailUpdate(FString::Printf(TEXT("GitHub 回傳無效的版本清單（%d）。"), Code)); return; }
        UpdatePages.Append(Items);
        if (Items.Num() >= 100) RequestUpdatePage(Page + 1); else ListUpdates();
    });
    UpdateRequest = Request;
    Request->ProcessRequest();
}

void AB09Walker::ListUpdates()
{
    TMap<FString, FString> Have = World->MaterialVersions;
    for (const FHomeformPack& Pack : World->Packs.Latest()) Have.Add(TEXT("models:") + Pack.Id, Pack.Version);
    FHomeformUpdates::Select(UpdatePages, FHomeformUpdates::Platform(), Have, FHomeformUpdates::CurrentVersion(), Updates);
    UpdatePages.Reset(); UpdateRequest.Reset();
    bUpdateBusy = false;
    UpdateStatus = Updates.IsEmpty() ? FString(TEXT("主程式與已安裝的套件都是最新版本。")) : FString::Printf(TEXT("有 %d 項可以更新或安裝。"), Updates.Num());
}

void AB09Walker::InstallUpdate(int32 Index)
{
    if (bUpdateBusy || !Updates.IsValidIndex(Index)) return;
    const FHomeUpdate Update = Updates[Index];
    if (!FHomeformUpdates::ValidUrl(Update.Url) || (Update.Digest.IsEmpty() && !FHomeformUpdates::ValidUrl(Update.ChecksumUrl))) { UpdateStatus = TEXT("下載網址不是這個專案的 GitHub Release 附件。"); return; }
    if (Update.Size <= 0 || Update.Size > (Update.Kind == TEXT("app") ? AppLimit : PackLimit)) { UpdateStatus = TEXT("更新附件大小超出限制。"); return; }
    bUpdateBusy = true; UpdateProgress = -1;
    UpdateStatus = FString::Printf(TEXT("正在下載「%s」…"), *Update.Name);
    if (!Update.Digest.IsEmpty()) { DownloadUpdate(Update, Update.Digest); return; }
    if (Update.ChecksumSize > 4096) { FailUpdate(TEXT("校驗檔過大。")); return; }
    const int32 Serial = ++UpdateSerial;
    const auto Request = FHttpModule::Get().CreateRequest();
    Request->SetURL(Update.ChecksumUrl); Request->SetVerb(TEXT("GET"));
    Request->SetHeader(TEXT("User-Agent"), TEXT("Homeform-Updater/1.0"));
    Request->SetTimeout(45);
    Request->OnProcessRequestComplete().BindWeakLambda(this, [this, Update, Serial](FHttpRequestPtr, FHttpResponsePtr Response, bool bConnected)
    {
        if (Serial != UpdateSerial) return;
        FString Expected;
        if (!bConnected || !Response || Response->GetResponseCode() != 200 || Response->GetContent().Num() > 4096
            || !FHomeformUpdates::ParseChecksum(Response->GetContentAsString(), Update.AssetName, Expected)) { FailUpdate(TEXT("SHA-256 校驗檔無法取得，或格式與檔名不符。")); return; }
        DownloadUpdate(Update, Expected);
    });
    UpdateRequest = Request;
    Request->ProcessRequest();
}

void AB09Walker::DownloadUpdate(const FHomeUpdate& Update, const FString& Expected)
{
    const FString File = FHomeformUpdates::Cache() / (FGuid::NewGuid().ToString(EGuidFormats::Digits) + TEXT(".zip"));
    IFileManager::Get().MakeDirectory(*FPaths::GetPath(File), true);
    const TSharedPtr<FArchive> Writer = MakeShareable(IFileManager::Get().CreateFileWriter(*File));
    if (!Writer) { FailUpdate(TEXT("無法寫入下載位置：") + FHomeformUpdates::Cache()); return; }
    const int32 Serial = ++UpdateSerial;
    const auto Request = FHttpModule::Get().CreateRequest();
    Request->SetURL(Update.Url); Request->SetVerb(TEXT("GET"));
    Request->SetHeader(TEXT("User-Agent"), TEXT("Homeform-Updater/1.0"));
    Request->SetTimeout(15 * 60);
    Request->SetResponseBodyReceiveStream(Writer.ToSharedRef());
    Request->OnRequestProgress64().BindWeakLambda(this, [this, Update, Serial](FHttpRequestPtr Running, uint64, uint64 Received)
    {
        if (Serial != UpdateSerial) return;
        UpdateProgress = FMath::Clamp(static_cast<float>(static_cast<double>(Received) / Update.Size), 0.f, 1.f);
        // More than was promised is never kept.
        if (static_cast<int64>(Received) > Update.Size && Running) Running->CancelRequest();
    });
    Request->OnProcessRequestComplete().BindLambda([Weak = TWeakObjectPtr<AB09Walker>(this), Update, Expected, File, Writer, Serial](FHttpRequestPtr, FHttpResponsePtr Response, bool bConnected)
    {
        Writer->Close();
        auto* Walker = Weak.Get();
        const bool bCurrent = Walker && Serial == Walker->UpdateSerial;
        if (!bCurrent || !bConnected || !Response || Response->GetResponseCode() != 200 || IFileManager::Get().FileSize(*File) != Update.Size)
        {
            IFileManager::Get().Delete(*File);
            if (bCurrent) Walker->FailUpdate(TEXT("下載失敗或大小不符，請再試一次。"));
            return;
        }
        Walker->UpdateStatus = TEXT("正在驗證下載的檔案…");
        Async(EAsyncExecution::ThreadPool, [Weak, Update, Expected, File, Serial]()
        {
            const bool bMatches = FHomeformUpdates::Sha256(File).Equals(Expected, ESearchCase::IgnoreCase);
            AsyncTask(ENamedThreads::GameThread, [Weak, Update, File, Serial, bMatches]()
            {
                auto* Target = Weak.Get();
                if (!Target || Serial != Target->UpdateSerial || !bMatches)
                {
                    IFileManager::Get().Delete(*File);
                    if (Target && Serial == Target->UpdateSerial) Target->FailUpdate(TEXT("更新檔的 SHA-256 驗證失敗，沒有安裝。"));
                    return;
                }
                Target->ApplyUpdate(Update, File);
            });
        });
    });
    UpdateRequest = Request;
    Request->ProcessRequest();
}

void AB09Walker::ApplyUpdate(const FHomeUpdate& Update, const FString& File)
{
    UpdateRequest.Reset();
    bUpdateBusy = false; UpdateProgress = -1;
    if (Update.Kind == TEXT("models") || Update.Kind == TEXT("materials"))
    {
        FHomeformPack Pack; FString Error;
        const bool bInstalled = World->Packs.Install(File, Pack, Error, false, Update.Kind + TEXT(":") + Update.Id + TEXT("@") + Update.Version);
        IFileManager::Get().Delete(*File);
        if (!bInstalled) { UpdateStatus = TEXT("套件沒有安裝：") + Error; return; }
        World->RefreshPacks();
        Changed();
        Updates.RemoveAll([&Update](const FHomeUpdate& Other) { return Other.Kind == Update.Kind && Other.Id == Update.Id; });
        UpdateStatus = TEXT("已安裝 ") + Pack.Summary();
        return;
    }
    // The application: keep the user's work first, then let the updater take over and close.
    if (World->Document.IsDirty() && !SaveProjectNow()) { IFileManager::Get().Delete(*File); UpdateStatus = TEXT("目前的專案無法儲存，已取消更新。"); return; }
    FString Error;
    if (!FHomeformUpdates::StartApplicationUpdate(File, FPaths::FileExists(World->SavePath) ? World->SavePath : FString(), Error)) { IFileManager::Get().Delete(*File); UpdateStatus = Error; return; }
    UpdateStatus = TEXT("更新器已接手，程式即將關閉並重新啟動。");
    bQuitConfirmed = true;
    UKismetSystemLibrary::QuitGame(this, Cast<APlayerController>(GetController()), EQuitPreference::Quit, false);
}

// ---- Packaged check: -HomeformPackagedSmoke ----

void AB09Walker::TickPackagedSmoke(float DeltaSeconds)
{
    PackagedClock += DeltaSeconds;
    if (PackagedStep == 0 && PackagedClock > 12)
    {
        PackagedStep = 1;
        int32 Failures = 0;
        auto Check = [&Failures](bool bPassed, const TCHAR* What)
        { if (!bPassed) { ++Failures; UE_LOG(LogTemp, Error, TEXT("HOMEFORM_PACKAGED_FAILED %s"), What); } };
        const bool bOpen = World && World->Document.Root;
        Check(bOpen && World->Document.Items().Num() > 0, TEXT("the sample project opens"));
        Check(bOpen && World->BakedTotal() > 0 && World->BakedBound() == World->BakedTotal(), TEXT("the pre-built rooms are bound"));
        Check(bOpen && World->Surfaces.Num() >= 2, TEXT("bundled finishes are listed"));
        Check(LoadObject<UStaticMesh>(nullptr, TEXT("/Game/Homeform/People/Standing/SM_Suit170_Standing.SM_Suit170_Standing")) != nullptr, TEXT("the person figure is in the package"));
        const TArray<FHomeformPack> Bundled = bOpen ? World->BundledPacks() : TArray<FHomeformPack>();
        Check(Bundled.Num() > 0, TEXT("bundled packs are offered"));
        if (Bundled.Num() > 0)
        {
            InspectPack(Bundled[0].Directory); InstallPendingPack();
            const FHomeformCatalogEntry* First = World->Installed.IsEmpty() ? nullptr : &World->Installed[0];
            Check(First && !First->MeshPath.IsEmpty() && LoadObject<UStaticMesh>(nullptr, *First->MeshPath), TEXT("a bundled pack installs with its prepared meshes"));
        }
        FString Zip;
        if (bOpen && FParse::Value(FCommandLine::Get(), TEXT("HomeformPackZip="), Zip))
        {
            InspectPack(Zip);
            const FString Id = bPendingPack ? PendingPack.Id : FString();
            InstallPendingPack();
            const FHomeformCatalogEntry* Added = World->Installed.FindByPredicate([&Id](const FHomeformCatalogEntry& Entry) { return Entry.Pack == Id; });
            const UStaticMesh* Prepared = Added && !Added->MeshPath.IsEmpty() ? LoadObject<UStaticMesh>(nullptr, *Added->MeshPath) : nullptr;
            Check(Prepared != nullptr, TEXT("a pack ZIP brings its own prepared meshes"));
            UE_LOG(LogTemp, Display, TEXT("HOMEFORM_PACKAGED_PACK %s prepared=%s note=%s"), *Id, Added ? *Added->MeshPath : TEXT("none"), *Notice);
            if (Added) { PlaceModel(Added->Id); ConfirmPlacementAt(FVector(-160, 300, 0)); }
        }
        TArray<FHomeUpdate> Found;
        const FString Feed = FString::Printf(TEXT("[{\"tag_name\":\"v99.0.0\",\"name\":\"Test\",\"assets\":[{\"name\":\"Homeform-%s.zip\",\"size\":10,\"digest\":\"sha256:%s\",\"browser_download_url\":\"https://github.com/%s/releases/download/v99.0.0/Homeform-%s.zip\"}]}]"),
            *FHomeformUpdates::Platform(), *FString::ChrN(64, 'a'), FHomeformUpdates::Repository, *FHomeformUpdates::Platform());
        Check(FHomeformUpdates::Select(Feed, FHomeformUpdates::Platform(), {}, FHomeformUpdates::CurrentVersion(), Found) && Found.Num() == 1, TEXT("a newer release is recognised"));
        UE_LOG(LogTemp, Display, TEXT("HOMEFORM_PACKAGED_READY version=%s root=%s packs=%s bundled=%d installed=%d failures=%d"), *FHomeformUpdates::CurrentVersion(), *FHomeformUpdates::UserRoot(),
            bOpen ? *World->Packs.Root : TEXT(""), Bundled.Num(), bOpen ? World->Installed.Num() : 0, Failures);
        ShowOrbit();
    }
    else if (PackagedStep == 1 && PackagedClock > 15)
    {
        // A few seconds later, so the catalogue that installing just rebuilt has been laid out.
        PackagedStep = 2;
        FScreenshotRequest::RequestScreenshot(FPaths::ProjectSavedDir() / TEXT("Screenshots/packaged.png"), true, false);
    }
    else if (PackagedStep == 2 && PackagedClock > 20)
    {
        PackagedStep = 3;
#if !UE_BUILD_SHIPPING
        // Try the updater on this very installation with a ZIP on disk.
        FString Zip, Error;
        if (FParse::Value(FCommandLine::Get(), TEXT("HomeformUpdateZip="), Zip))
        {
            const bool bHanded = FHomeformUpdates::StartApplicationUpdate(Zip, FString(), Error);
            UE_LOG(LogTemp, Display, TEXT("HOMEFORM_PACKAGED_UPDATE started=%d %s"), bHanded, *Error);
        }
#endif
        UE_LOG(LogTemp, Display, TEXT("HOMEFORM_PACKAGED_COMPLETE"));
        if (GLog) GLog->Flush();
        FPlatformMisc::RequestExit(false);
    }
}
